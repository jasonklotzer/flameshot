// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "recordingoverlay.h"

#include "tools/toolfactory.h"
#include "utils/confighandler.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QShortcut>
#include <QTimer>
#include <QWheelEvent>
#include <QWindow>
#include <memory>
#include <xcb/xcb.h>

namespace {
xcb_connection_t* xcbConnection()
{
    auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 != nullptr ? x11->connection() : nullptr;
}

xcb_window_t focusedWindow(xcb_connection_t* connection)
{
    const std::unique_ptr<xcb_get_input_focus_reply_t, decltype(&free)> reply(
      xcb_get_input_focus_reply(
        connection, xcb_get_input_focus(connection), nullptr),
      &free);
    return reply ? reply->focus : XCB_NONE;
}

// GNOME Shell remembers what is below the pointer. If it looked just before the
// overlay let the input through, it keeps dropping the clicks on its top bar,
// with the menu of the tray icon, as clicks on the overlay. A window that
// appears and disappears outside of the screen makes it look again.
void refreshShellPointer()
{
    auto* connection = xcbConnection();
    if (connection == nullptr) {
        return;
    }
    const auto window = xcb_generate_id(connection);
    const auto* screen =
      xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
    const quint32 overrideRedirect = 1;
    xcb_create_window(connection,
                      XCB_COPY_FROM_PARENT,
                      window,
                      screen->root,
                      -10,
                      -10,
                      1,
                      1,
                      0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      XCB_COPY_FROM_PARENT,
                      XCB_CW_OVERRIDE_REDIRECT,
                      &overrideRedirect);
    xcb_map_window(connection, window);
    xcb_flush(connection);
    // Long enough for GNOME Shell to draw a frame with the new input region
    QTimer::singleShot(200, qApp, [window]() {
        if (auto* connection = xcbConnection()) {
            xcb_destroy_window(connection, window);
            xcb_flush(connection);
        }
    });
}
}

RecordingOverlay::RecordingOverlay(const QRect& geometry,
                                   const QPoint& origin,
                                   const QList<Annotation>& annotations,
                                   const QList<QRect>& covers,
                                   const QColor& color)
  : QWidget(nullptr,
            Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
              Qt::X11BypassWindowManagerHint | Qt::WindowTransparentForInput)
  , m_origin(origin)
  , m_covers(covers)
  , m_history(annotations)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_QuitOnClose, false);
    setObjectName(QStringLiteral("RecordingOverlay"));
    setWindowTitle(QStringLiteral("Flameshot recording overlay"));
    setGeometry(geometry);

    m_context.color = color;
    m_context.selection = QRect(origin, geometry.size());
    m_context.toolSize = 1;
    m_context.fullscreen = false;
    initShortcuts();
    annotationsChanged();
}

RecordingOverlay::~RecordingOverlay()
{
    delete m_editor;
}

const QList<CaptureTool::Type>& RecordingOverlay::toolTypes()
{
    // Pixelate and invert are missing because they need a still image
    static const QList<CaptureTool::Type> types = {
        CaptureTool::TYPE_PENCIL,     CaptureTool::TYPE_DRAWER,
        CaptureTool::TYPE_ARROW,      CaptureTool::TYPE_SELECTION,
        CaptureTool::TYPE_RECTANGLE,  CaptureTool::TYPE_CIRCLE,
        CaptureTool::TYPE_MARKER,     CaptureTool::TYPE_TEXT,
        CaptureTool::TYPE_CIRCLECOUNT
    };
    return types;
}

CaptureTool::Type RecordingOverlay::activeType() const
{
    return m_tool != nullptr ? m_tool->type() : CaptureTool::NONE;
}

void RecordingOverlay::initShortcuts()
{
    auto add = [this](const QKeySequence& key, auto slot) {
        if (!key.isEmpty()) {
            connect(
              new QShortcut(key, this), &QShortcut::activated, this, slot);
        }
    };
    ConfigHandler config;
    for (auto type : toolTypes()) {
        add(QKeySequence(config.shortcut(QVariant::fromValue(type).toString())),
            [this, type]() { toggleTool(type); });
    }
    add(QKeySequence(config.shortcut(QStringLiteral("TYPE_UNDO"))),
        &RecordingOverlay::undo);
    add(QKeySequence(config.shortcut(QStringLiteral("TYPE_REDO"))),
        &RecordingOverlay::redo);
    add(QKeySequence(Qt::Key_Escape), &RecordingOverlay::deactivateTool);
}

void RecordingOverlay::toggleTool(CaptureTool::Type type)
{
    const bool deactivate = activeType() == type;
    finishDrawing();
    delete m_tool;
    m_tool = nullptr;
    if (!deactivate) {
        m_tool = ToolFactory().CreateTool(type, this);
        m_context.toolSize = ConfigHandler().toolSize(type);
    }
    setInputEnabled(m_tool != nullptr);
    emit stateChanged();
}

void RecordingOverlay::deactivateTool()
{
    if (m_tool != nullptr) {
        toggleTool(m_tool->type());
    }
}

void RecordingOverlay::setInputEnabled(bool enabled)
{
    // Setting the flag of the window instead of the widget keeps it mapped
    if (windowHandle() != nullptr) {
        windowHandle()->setFlag(Qt::WindowTransparentForInput, !enabled);
    }
    if (enabled) {
        setCursor(Qt::CrossCursor);
        takeKeyboard();
        // GNOME Shell gives the keyboard to the last application when the menu
        // of the tray icon closes, which is after the tool was picked in it
        for (int delay : { 150, 400, 800 }) {
            QTimer::singleShot(delay, this, [this]() {
                if (m_tool != nullptr) {
                    takeKeyboard();
                }
            });
        }
    } else {
        unsetCursor();
        giveKeyboardBack();
        refreshShellPointer();
    }
}

void RecordingOverlay::takeKeyboard()
{
    if (auto* connection = xcbConnection()) {
        const auto focused = focusedWindow(connection);
        if (focused == winId()) {
            return;
        }
        m_previousFocus = focused;
    }
    activateWindow();
}

void RecordingOverlay::giveKeyboardBack()
{
    // The window manager does not do it, as it does not manage this window
    auto* connection = xcbConnection();
    if (connection == nullptr || m_previousFocus == 0 ||
        focusedWindow(connection) != winId()) {
        return;
    }
    xcb_set_input_focus(connection,
                        XCB_INPUT_FOCUS_POINTER_ROOT,
                        m_previousFocus,
                        XCB_CURRENT_TIME);
    xcb_flush(connection);
    m_previousFocus = 0;
}

void RecordingOverlay::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    setInputEnabled(m_tool != nullptr);
}

void RecordingOverlay::setColor(const QColor& color)
{
    m_context.color = color;
    if (m_drawing) {
        m_drawing->onColorChanged(color);
        update();
    }
    emit stateChanged();
}

void RecordingOverlay::changeSize(int delta)
{
    if (m_tool == nullptr) {
        return;
    }
    m_context.toolSize = qBound(1, m_context.toolSize + delta, 100);
    ConfigHandler().setToolSize(m_tool->type(), m_context.toolSize);
    if (m_drawing) {
        m_drawing->onSizeChanged(m_context.toolSize);
        update();
    }
}

void RecordingOverlay::undo()
{
    if (m_drawing) {
        // Drop what is being drawn, it is not part of the history yet
        delete m_editor;
        m_drawing.reset();
    } else {
        m_history.undo();
    }
    annotationsChanged();
}

void RecordingOverlay::redo()
{
    finishDrawing();
    m_history.redo();
    annotationsChanged();
}

void RecordingOverlay::clear()
{
    finishDrawing();
    m_history.clear();
    annotationsChanged();
}

void RecordingOverlay::reset()
{
    deactivateTool();
    m_history.reset();
    annotationsChanged();
}

void RecordingOverlay::annotationsChanged()
{
    int largest = 0;
    for (const auto& annotation : m_history.items()) {
        if (annotation->type() == CaptureTool::TYPE_CIRCLECOUNT) {
            largest = qMax(largest, annotation->count());
        }
    }
    m_context.circleCount = largest + 1;
    update();
    emit stateChanged();
}

void RecordingOverlay::finishDrawing()
{
    if (!m_drawing) {
        return;
    }
    delete m_editor;
    const Annotation annotation = m_drawing;
    m_drawing.reset();
    if (annotation->isValid()) {
        m_history.add(annotation);
    }
    annotationsChanged();
}

void RecordingOverlay::handleRequest(CaptureTool::Request request)
{
    if (request == CaptureTool::REQ_ADD_CHILD_WIDGET && m_drawing) {
        delete m_editor;
        m_editor = m_drawing->widget();
        m_editor->setParent(this);
        m_editor->move(m_context.mousePos - m_origin);
        m_editor->show();
        activateWindow();
        m_editor->setFocus();
    } else if (request == CaptureTool::REQ_COMMIT_CURRENT_TOOL) {
        finishDrawing();
    }
}

void RecordingOverlay::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || m_tool == nullptr) {
        return;
    }
    takeKeyboard();
    if (m_drawing) {
        // A click outside of the text editor only finishes the text
        finishDrawing();
        return;
    }
    m_context.mousePos = event->pos() + m_origin;
    m_drawing = Annotation(m_tool->copy(nullptr), &QObject::deleteLater);
    connect(m_drawing.data(),
            &CaptureTool::requestAction,
            this,
            &RecordingOverlay::handleRequest);
    m_drawing->drawStart(m_context);
    update();
}

void RecordingOverlay::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_drawing || m_editor || !(event->buttons() & Qt::LeftButton)) {
        return;
    }
    m_context.mousePos = event->pos() + m_origin;
    if (event->modifiers() & Qt::ControlModifier) {
        m_drawing->drawMoveWithAdjustment(m_context.mousePos);
    } else {
        m_drawing->drawMove(m_context.mousePos);
    }
    update();
}

void RecordingOverlay::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !m_drawing) {
        return;
    }
    m_drawing->drawEnd(m_context.mousePos);
    // Text is finished later, when its editor is closed
    if (!m_editor) {
        finishDrawing();
    }
}

void RecordingOverlay::wheelEvent(QWheelEvent* event)
{
    if (event->angleDelta().y() != 0) {
        changeSize(event->angleDelta().y() > 0 ? 1 : -1);
    }
}

void RecordingOverlay::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(-m_origin);
    for (const auto& cover : m_covers) {
        painter.fillRect(cover, Qt::black);
    }
    auto draw = [&painter](const Annotation& annotation) {
        painter.save();
        annotation->process(painter, QPixmap());
        painter.restore();
    };
    for (const auto& annotation : m_history.items()) {
        draw(annotation);
    }
    // The text editor shows the text itself
    if (m_drawing && !m_editor) {
        draw(m_drawing);
    }
}
