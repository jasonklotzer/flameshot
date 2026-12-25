// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include "history/capturehistory.h"
#include "history/thumbnailloader.h"

#include <QAbstractListModel>
#include <QCache>
#include <QImage>
#include <QSortFilterProxyModel>

// The captures that still exist, newest first
class HistoryModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Role
    {
        PathRole = Qt::UserRole,
        IsVideoRole,
        SourceRole,   // the app and the title of the window
        DetailsRole,  // date, dimensions and size of the file
        DurationRole, // of a video, empty if unknown
    };

    explicit HistoryModel(const CaptureHistory& history,
                          QObject* parent = nullptr);

    void reload();
    const CaptureRecord& record(int row) const;

    int rowCount(const QModelIndex& parent = {}) const override;
    // Asking for the decoration loads the thumbnail
    QVariant data(const QModelIndex& index, int role) const override;

private:
    struct Entry
    {
        CaptureRecord record;
        qint64 bytes;
    };

    QString details(const Entry& entry) const;
    void onThumbnail(const QString& path,
                     const QImage& thumbnail,
                     const QSize& size);

    CaptureHistory m_history;
    QList<Entry> m_entries;
    ThumbnailLoader* m_loader;
    mutable QCache<QString, QImage> m_thumbnails;
    QHash<QString, QSize> m_sizes; // of images without one in the history
};

class HistoryFilter : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    enum Type
    {
        All,
        Images,
        Videos,
    };

    explicit HistoryFilter(HistoryModel* model, QObject* parent = nullptr);

    void setQuery(const QString& query);
    void setType(Type type);

protected:
    bool filterAcceptsRow(int row, const QModelIndex& parent) const override;

private:
    HistoryModel* m_model;
    QString m_query;
    Type m_type = All;
};
