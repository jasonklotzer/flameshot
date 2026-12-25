// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include <QDateTime>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>

// A screenshot or recording that was saved to a file
struct CaptureRecord
{
    QString path;
    QDateTime when;
    QSize size;             // invalid if unknown
    qint64 durationMs = -1; // -1 if unknown
    QString app;
    QString title;

    bool isVideo() const;
    // Every word of the query must be part of the name of the file, the app,
    // the title, the date or the type.
    bool matches(const QString& query, const QDate& today) const;
};

// The log of all captures. It is shared by all processes of Flameshot.
class CaptureHistory
{
public:
    // The media files in importFolders are added when the log is created
    CaptureHistory(const QString& directory, const QStringList& importFolders);
    // The history of the user
    static CaptureHistory standard();

    bool add(const CaptureRecord& record);
    // Newest first. The files may not exist anymore.
    QList<CaptureRecord> records(bool* okay = nullptr) const;
    // Neither of these touches the captures themselves
    bool remove(const QStringList& paths);
    bool clear();

    QString logPath() const;
    // Image to show for a video. It may not exist.
    QString posterPath(const QString& path) const;

private:
    // The records to start with if there is no log yet. This may take long, so
    // it must not be called with the lock.
    QList<CaptureRecord> initialRecords() const;
    bool ensureLog(const QList<CaptureRecord>& initial) const;
    QList<CaptureRecord> read() const;
    bool write(const QList<CaptureRecord>& records) const;

    QString m_directory;
    QStringList m_importFolders;
};
