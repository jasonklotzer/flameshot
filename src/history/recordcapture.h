// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include "history/capturesource.h"

#include <QPixmap>
#include <QSize>
#include <QString>

// Add a saved file to the history, unless the user turned the history off.
// Problems are only logged, the capture itself succeeded.
void recordCapture(const QString& path,
                   const QSize& size,
                   const CaptureSource& source,
                   qint64 durationMs = -1,
                   const QPixmap& poster = {});
