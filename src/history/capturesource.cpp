// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "capturesource.h"

#include <QRegion>

CaptureSource CaptureSources::pick(const QList<SourceWindow>& topmostFirst,
                                   const QRect& region)
{
    CaptureSource best;
    qint64 bestArea = 0;
    QRegion uncovered(region);
    for (const auto& window : topmostFirst) {
        qint64 area = 0;
        for (const QRect& part : uncovered.intersected(window.geometry)) {
            area += qint64(part.width()) * part.height();
        }
        if (area > bestArea) {
            bestArea = area;
            best = { window.app, window.title };
        }
        uncovered -= window.geometry;
    }
    return best;
}
