// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "recordingtoolbar.h"

#include "recording/recordinggeometry.h"
#include "recording/recordingoverlay.h"
#include "tools/toolfactory.h"
#include "utils/colorutils.h"
#include "utils/confighandler.h"
#include "utils/pathinfo.h"

#include <QBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScopedPointer>
#include <QToolButton>

namespace {
constexpr int BUTTON_SIZE = 32;
constexpr int ICON_SIZE = BUTTON_SIZE - 10;
constexpr int COLOR_SIZE = 20;
constexpr int MAX_COLORS = 6;
constexpr int REGION_MARGIN = 12;
const QColor BACKGROUND(40, 40, 40);

QIcon colorIcon(const QColor& color)
{
    QPixmap pixmap(COLOR_SIZE, COLOR_SIZE);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::white);
    painter.setBrush(color);
    painter.drawEllipse(pixmap.rect().adjusted(3, 3, -3, -3));
    return QIcon(pixmap);
}

// The default look of a disabled white icon is hardly different
QIcon dimmedWhenDisabled(const QIcon& icon)
{
    QPixmap dimmed(ICON_SIZE, ICON_SIZE);
    dimmed.fill(Qt::transparent);
    QPainter painter(&dimmed);
    painter.setOpacity(0.3);
    painter.drawPixmap(0, 0, icon.pixmap(ICON_SIZE, ICON_SIZE));
    painter.end();
    QIcon result(icon);
    result.addPixmap(dimmed, QIcon::Disabled);
    return result;
}
}

RecordingToolbar::RecordingToolbar(RecordingOverlay* overlay)
  : QWidget(nullptr,
            Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
              Qt::X11BypassWindowManagerHint)
  , m_overlay(overlay)
  , m_layout(new QBoxLayout(QBoxLayout::LeftToRight, this))
{
    // Mutter adds a shadow to opaque windows, which would be recorded
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_QuitOnClose, false);
    setObjectName(QStringLiteral("RecordingToolbar"));
    setWindowTitle(QStringLiteral("Flameshot recording toolbar"));
    setStyleSheet(
      QStringLiteral("QToolButton { border: none; border-radius: 4px; }"
                     "QToolButton:hover { background: #606060; }"
                     "QToolButton:checked { background: %1; }"
                     "QLabel { color: white; }")
        .arg(ConfigHandler().uiColor().name()));
    m_layout->setContentsMargins(6, 4, 6, 4);
    m_layout->setSpacing(2);

    m_elapsed = new QLabel(QStringLiteral("0:00"), this);
    m_elapsed->setAlignment(Qt::AlignCenter);
    m_elapsed->setMinimumWidth(
      m_elapsed->fontMetrics().horizontalAdvance(QStringLiteral("00:00")));
    m_layout->addWidget(m_elapsed);

    ToolFactory factory;
    for (auto type : RecordingOverlay::toolTypes()) {
        const QScopedPointer<CaptureTool> tool(factory.CreateTool(type));
        QString tip = tool->description();
        const auto shortcut =
          ConfigHandler().shortcut(QVariant::fromValue(type).toString());
        if (!shortcut.isEmpty()) {
            tip += QStringLiteral(" (%1)").arg(shortcut);
        }
        auto* button = addButton(tool->icon(BACKGROUND, false), tip);
        button->setCheckable(true);
        m_tools[type] = button;
        connect(button, &QToolButton::clicked, overlay, [overlay, type]() {
            overlay->toggleTool(type);
        });
    }

    QList<QColor> colors = { ConfigHandler().drawColor() };
    for (const auto& color : ConfigHandler().userColors()) {
        // The list has an invalid color as placeholder for the color wheel
        if (color.isValid() && !colors.contains(color) &&
            colors.size() < MAX_COLORS) {
            colors.append(color);
        }
    }
    for (const auto& color : colors) {
        auto* button = addButton(colorIcon(color), color.name());
        button->setFixedSize(COLOR_SIZE + 4, COLOR_SIZE + 4);
        button->setIconSize(QSize(COLOR_SIZE, COLOR_SIZE));
        button->setCheckable(true);
        m_colors[button] = color;
        connect(button, &QToolButton::clicked, overlay, [overlay, color]() {
            overlay->setColor(color);
        });
    }

    const QString icons = PathInfo::whiteIconPath();
    m_undo = addButton(QIcon(icons + "undo-variant.svg"), tr("Undo"));
    connect(m_undo, &QToolButton::clicked, overlay, &RecordingOverlay::undo);
    m_redo = addButton(QIcon(icons + "redo-variant.svg"), tr("Redo"));
    connect(m_redo, &QToolButton::clicked, overlay, &RecordingOverlay::redo);
    auto* clear =
      addButton(QIcon(icons + "delete.svg"), tr("Remove all annotations"));
    connect(clear, &QToolButton::clicked, overlay, &RecordingOverlay::clear);
    m_restart = addButton(QIcon(icons + "restart.svg"),
                          tr("Throw this recording away and start again"));
    connect(m_restart,
            &QToolButton::clicked,
            this,
            &RecordingToolbar::restartRequested);
    m_stop = addButton(QIcon(icons + "stop.svg"), tr("Stop and save"));
    m_stop->setStyleSheet(
      QStringLiteral("QToolButton { background: #c01c28; }"));
    connect(
      m_stop, &QToolButton::clicked, this, &RecordingToolbar::stopRequested);

    connect(overlay,
            &RecordingOverlay::stateChanged,
            this,
            &RecordingToolbar::updateState);
    updateState();
}

QToolButton* RecordingToolbar::addButton(const QIcon& icon, const QString& tip)
{
    auto* button = new QToolButton(this);
    button->setIcon(dimmedWhenDisabled(icon));
    button->setToolTip(tip);
    button->setFixedSize(BUTTON_SIZE, BUTTON_SIZE);
    button->setIconSize(QSize(ICON_SIZE, ICON_SIZE));
    button->setFocusPolicy(Qt::NoFocus);
    m_layout->addWidget(button, 0, Qt::AlignCenter);
    return button;
}

void RecordingToolbar::updateState()
{
    for (auto it = m_tools.cbegin(); it != m_tools.cend(); ++it) {
        it.value()->setChecked(it.key() == m_overlay->activeType());
    }
    for (auto it = m_colors.cbegin(); it != m_colors.cend(); ++it) {
        it.key()->setChecked(it.value() == m_overlay->color());
    }
    m_undo->setEnabled(m_overlay->canUndo());
    m_redo->setEnabled(m_overlay->canRedo());
}

void RecordingToolbar::setVertical(bool vertical)
{
    m_layout->setDirection(vertical ? QBoxLayout::TopToBottom
                                    : QBoxLayout::LeftToRight);
    m_layout->activate();
}

void RecordingToolbar::showNextTo(const QRect& region, const QRect& available)
{
    ensurePolished();
    setVertical(true);
    const QSize vertical = sizeHint();
    setVertical(false);
    const QSize horizontal = sizeHint();
    const auto placement = RecordingGeometry::placeToolbar(
      region, available, horizontal, vertical, REGION_MARGIN);
    if (!placement.visible) {
        hide();
        return;
    }
    setVertical(placement.vertical);
    setGeometry(
      QRect(placement.position, placement.vertical ? vertical : horizontal));
    show();
}

void RecordingToolbar::setElapsed(const QString& text)
{
    m_elapsed->setText(text);
}

void RecordingToolbar::setRecording(bool recording)
{
    m_restart->setEnabled(recording);
    m_stop->setEnabled(recording);
}

void RecordingToolbar::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter(this).fillRect(rect(), BACKGROUND);
}
