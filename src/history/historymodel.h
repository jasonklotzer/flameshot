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

    // Reads the history in the background and emits reloaded()
    void reload();
    const CaptureRecord& record(int row) const;

    int rowCount(const QModelIndex& parent = {}) const override;
    // Asking for the decoration loads the thumbnail
    QVariant data(const QModelIndex& index, int role) const override;

signals:
    void aboutToReload();
    // The captures stay the same if the history could not be read
    void reloaded(bool okay);

private:
    struct Entry
    {
        CaptureRecord record;
        qint64 bytes;
    };

    void apply(const QList<Entry>& entries, bool okay);
    QString details(const Entry& entry) const;
    void onThumbnail(const QString& path,
                     const QImage& thumbnail,
                     const QSize& size);

    CaptureHistory m_history;
    QList<Entry> m_entries;
    ThumbnailLoader* m_loader;
    bool m_loading = false;
    bool m_reloadAgain = false;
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
