// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include <QList>
#include <QRect>
#include <QString>

// A window on the screen, in physical pixels of the desktop
struct SourceWindow
{
    QRect geometry;
    QString app;
    QString title;
    bool active = false;
};

// What a capture shows. Empty if unknown.
struct CaptureSource
{
    QString app;
    QString title;
};

// Remembers which window the current capture shows. Only X11 tells.
namespace CaptureSources {
// The window with the largest visible part of the region
CaptureSource pick(const QList<SourceWindow>& topmostFirst,
                   const QRect& region);
// Look at the windows. Call it before Flameshot covers them.
void snapshot();
// Set the captured region, or use the active window if it is empty
void select(const QRect& physical);
CaptureSource current();
}
