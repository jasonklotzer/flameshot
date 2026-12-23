// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include <QPoint>
#include <QRect>
#include <QSize>

namespace RecordingGeometry {

struct ToolbarPlacement
{
    bool visible = false;
    bool vertical = false;
    QPoint position;
};

// Convert a selection in screen-local logical pixels to the physical desktop
// pixels used by the compositor. On X11 the screen origin is already physical.
QRect toPhysical(const QPoint& screenOrigin, qreal scale, const QRect& local);

// Find a spot for the toolbar that is on screen but outside the recorded
// region, so that it never shows up in the video. The result is not visible if
// there is no such spot.
ToolbarPlacement placeToolbar(const QRect& region,
                              const QRect& available,
                              const QSize& horizontalSize,
                              const QSize& verticalSize,
                              int margin);

}
