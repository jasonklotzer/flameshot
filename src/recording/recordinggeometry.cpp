// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "recordinggeometry.h"

#include <QtMath>

namespace RecordingGeometry {

QRect toPhysical(const QPoint& screenOrigin, qreal scale, const QRect& local)
{
    // Round the edges rather than the size, to not drift away from them
    const int left = qRound(local.x() * scale);
    const int top = qRound(local.y() * scale);
    const int right = qRound((local.x() + local.width()) * scale);
    const int bottom = qRound((local.y() + local.height()) * scale);
    return { screenOrigin.x() + left,
             screenOrigin.y() + top,
             right - left,
             bottom - top };
}

ToolbarPlacement placeToolbar(const QRect& region,
                              const QRect& available,
                              const QSize& horizontalSize,
                              const QSize& verticalSize,
                              int margin)
{
    auto centered = [](int start, int length, int size, int min, int max) {
        return qBound(min, start + (length - size) / 2, qMax(min, max - size));
    };
    const int regionRight = region.x() + region.width();
    const int regionBottom = region.y() + region.height();
    const int right = available.x() + available.width();
    const int bottom = available.y() + available.height();

    const int x = centered(
      region.x(), region.width(), horizontalSize.width(), available.x(), right);
    const int y = centered(region.y(),
                           region.height(),
                           verticalSize.height(),
                           available.y(),
                           bottom);

    const QRect candidates[] = {
        { QPoint(x, regionBottom + margin), horizontalSize },
        { QPoint(x, region.y() - margin - horizontalSize.height()),
          horizontalSize },
        { QPoint(regionRight + margin, y), verticalSize },
        { QPoint(region.x() - margin - verticalSize.width(), y), verticalSize },
    };
    for (int i = 0; i < 4; ++i) {
        if (available.contains(candidates[i])) {
            return { true, i >= 2, candidates[i].topLeft() };
        }
    }
    return {};
}

}
