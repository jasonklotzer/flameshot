// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "recordcapture.h"

#include "history/capturehistory.h"
#include "utils/confighandler.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>

void recordCapture(const QString& path,
                   const QSize& size,
                   const CaptureSource& source,
                   qint64 durationMs,
                   const QPixmap& poster)
{
    if (!ConfigHandler().saveCaptureHistory()) {
        return;
    }
    CaptureRecord record;
    record.path = QFileInfo(path).absoluteFilePath();
    record.when = QDateTime::currentDateTime();
    record.size = size;
    record.durationMs = durationMs;
    record.app = source.app;
    record.title = source.title;

    auto history = CaptureHistory::standard();
    if (!poster.isNull()) {
        const QString posterPath = history.posterPath(record.path);
        QDir().mkpath(QFileInfo(posterPath).path());
        poster.save(posterPath);
    }
    if (!history.add(record)) {
        qWarning() << "Unable to add the capture to the history in"
                   << history.logPath();
    }
}
