// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "historydelegate.h"

#include "history/historymodel.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>

namespace {
constexpr QSize THUMBNAIL(128, 80);
constexpr int MARGIN = 8;
constexpr int LINE_SPACING = 3;

void drawPlayButton(QPainter* painter, const QRect& frame)
{
    const QPointF center = QRectF(frame).center();
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 150));
    painter->drawEllipse(center, 15, 15);
    painter->setBrush(Qt::white);
    painter->drawPolygon(QPolygonF({ center + QPointF(-5, -8),
                                     center + QPointF(-5, 8),
                                     center + QPointF(9, 0) }));
}

void drawDuration(QPainter* painter, const QRect& frame, const QString& text)
{
    if (text.isEmpty()) {
        return;
    }
    QRect badge =
      painter->fontMetrics().boundingRect(text).adjusted(-4, -1, 4, 1);
    badge.moveBottomRight(frame.bottomRight() - QPoint(3, 3));
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 180));
    painter->drawRoundedRect(badge, 3, 3);
    painter->setPen(Qt::white);
    painter->drawText(badge, Qt::AlignCenter, text);
}
}

QSize HistoryDelegate::sizeHint(const QStyleOptionViewItem& option,
                                const QModelIndex& index) const
{
    Q_UNUSED(index)
    const int text = 3 * option.fontMetrics.height() + 2 * LINE_SPACING;
    return { THUMBNAIL.width() * 3,
             qMax(THUMBNAIL.height(), text) + 2 * MARGIN };
}

void HistoryDelegate::paint(QPainter* painter,
                            const QStyleOptionViewItem& option,
                            const QModelIndex& index) const
{
    const QStyle* style =
      option.widget != nullptr ? option.widget->style() : QApplication::style();
    style->drawPrimitive(
      QStyle::PE_PanelItemViewItem, &option, painter, option.widget);

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing |
                            QPainter::SmoothPixmapTransform);
    const bool rtl = option.direction == Qt::RightToLeft;
    const QRect content =
      option.rect.adjusted(MARGIN, MARGIN, -MARGIN, -MARGIN);
    const QRect frame = QStyle::alignedRect(
      option.direction, Qt::AlignLeft | Qt::AlignVCenter, THUMBNAIL, content);

    // Thumbnail
    QColor background = option.palette.color(QPalette::Text);
    background.setAlpha(25);
    painter->fillRect(frame, background);
    const auto image = index.data(Qt::DecorationRole).value<QImage>();
    if (!image.isNull()) {
        const QSize limit = THUMBNAIL.boundedTo(image.size());
        const QSize size = image.size().scaled(limit, Qt::KeepAspectRatio);
        QRect target({ 0, 0 }, size);
        target.moveCenter(frame.center());
        painter->drawImage(target, image);
    }
    if (index.data(HistoryModel::IsVideoRole).toBool()) {
        drawPlayButton(painter, frame);
        drawDuration(
          painter, frame, index.data(HistoryModel::DurationRole).toString());
    }

    // Text
    const auto group = !(option.state & QStyle::State_Active)
                         ? QPalette::Inactive
                         : QPalette::Active;
    const bool selected = option.state & QStyle::State_Selected;
    QColor color = option.palette.color(
      group, selected ? QPalette::HighlightedText : QPalette::Text);
    QRect text = content;
    if (rtl) {
        text.setRight(frame.left() - 1.5 * MARGIN);
    } else {
        text.setLeft(frame.right() + 1.5 * MARGIN);
    }
    const int lineHeight = option.fontMetrics.height();
    QStringList lines{ index.data(HistoryModel::SourceRole).toString(),
                       index.data(HistoryModel::DetailsRole).toString() };
    lines.removeAll(QString());
    const int height =
      (1 + lines.size()) * lineHeight + lines.size() * LINE_SPACING;
    QRect line(
      text.left(), text.center().y() - height / 2, text.width(), lineHeight);
    const auto drawLine = [&](const QString& string, Qt::TextElideMode mode) {
        painter->drawText(
          line,
          Qt::AlignVCenter | Qt::TextSingleLine |
            Qt::TextIncludeTrailingSpaces |
            (rtl ? Qt::AlignRight : Qt::AlignLeft),
          painter->fontMetrics().elidedText(string, mode, line.width()));
        line.translate(0, lineHeight + LINE_SPACING);
    };
    QFont font = option.font;
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(color);
    drawLine(index.data(Qt::DisplayRole).toString(), Qt::ElideMiddle);
    painter->setFont(option.font);
    color.setAlphaF(0.8);
    painter->setPen(color);
    for (const auto& string : std::as_const(lines)) {
        drawLine(string, Qt::ElideRight);
    }
    painter->restore();
}
