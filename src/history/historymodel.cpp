// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "historymodel.h"

#include "history/backgroundpool.h"

#include <QFileInfo>
#include <QLocale>
#include <QPointer>

namespace {
constexpr int CACHED_THUMBNAILS = 300;

QString durationText(qint64 ms)
{
    if (ms < 0) {
        return {};
    }
    const qint64 seconds = ms / 1000;
    const auto twoDigits = [](qint64 number) {
        return QStringLiteral("%1").arg(number, 2, 10, QLatin1Char('0'));
    };
    if (seconds < 3600) {
        return QString::number(seconds / 60) + ":" + twoDigits(seconds % 60);
    }
    return QString::number(seconds / 3600) + ":" +
           twoDigits(seconds / 60 % 60) + ":" + twoDigits(seconds % 60);
}
}

HistoryModel::HistoryModel(const CaptureHistory& history, QObject* parent)
  : QAbstractListModel(parent)
  , m_history(history)
  , m_loader(new ThumbnailLoader(this))
  , m_thumbnails(CACHED_THUMBNAILS)
{
    connect(
      m_loader, &ThumbnailLoader::loaded, this, &HistoryModel::onThumbnail);
}

void HistoryModel::reload()
{
    static auto* pool = createBackgroundPool(1);
    if (m_loading) {
        m_reloadAgain = true;
        return;
    }
    m_loading = true;
    pool->start([model = QPointer(this), history = m_history]() {
        bool okay = false;
        QList<Entry> entries;
        for (const auto& record : history.records(&okay)) {
            const QFileInfo info(record.path);
            if (info.isFile()) {
                entries.append({ record, info.size() });
            }
        }
        // The model may only be used in its own thread
        QMetaObject::invokeMethod(
          qApp,
          [model, entries, okay]() {
              if (model) {
                  model->apply(entries, okay);
              }
          },
          Qt::QueuedConnection);
    });
}

void HistoryModel::apply(const QList<Entry>& entries, bool okay)
{
    m_loading = false;
    if (m_reloadAgain) {
        m_reloadAgain = false;
        reload();
    }
    if (okay) {
        emit aboutToReload();
        beginResetModel();
        QHash<QString, QDateTime> times;
        for (const auto& entry : std::as_const(m_entries)) {
            times.insert(entry.record.path, entry.record.when);
        }
        m_entries = entries;
        for (const auto& entry : entries) {
            const QString& path = entry.record.path;
            if (times.value(path) != entry.record.when) {
                // The file was replaced
                m_thumbnails.remove(path);
                m_sizes.remove(path);
            }
        }
        endResetModel();
    }
    emit reloaded(okay);
}

const CaptureRecord& HistoryModel::record(int row) const
{
    return m_entries.at(row).record;
}

int HistoryModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant HistoryModel::data(const QModelIndex& index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Entry& entry = m_entries.at(index.row());
    const CaptureRecord& record = entry.record;
    switch (role) {
        case Qt::DisplayRole:
            return QFileInfo(record.path).fileName();
        case Qt::ToolTipRole:
        case PathRole:
            return record.path;
        case IsVideoRole:
            return record.isVideo();
        case SourceRole: {
            QStringList parts{ record.app, record.title.simplified() };
            parts.removeAll(QString());
            return parts.join(QStringLiteral(": "));
        }
        case DetailsRole:
            return details(entry);
        case DurationRole:
            return durationText(record.durationMs);
        case Qt::DecorationRole:
            if (const QImage* image = m_thumbnails.object(record.path)) {
                return *image;
            }
            m_loader->request(
              record.path, record.isVideo(), m_history.posterPath(record.path));
            return QImage();
        default:
            return {};
    }
}

QString HistoryModel::details(const Entry& entry) const
{
    const QLocale locale;
    const QDate date = entry.record.when.date();
    const QDate today = QDate::currentDate();
    QString day;
    if (date == today) {
        day = tr("Today");
    } else if (date == today.addDays(-1)) {
        day = tr("Yesterday");
    } else {
        //: Format of a date, see the documentation of QDate::toString
        day = locale.toString(date, tr("MMM d, yyyy"));
    }
    QStringList parts{ day + " " +
                       locale.toString(entry.record.when.time(),
                                       QLocale::ShortFormat) };
    const QSize size = entry.record.size.isValid()
                         ? entry.record.size
                         : m_sizes.value(entry.record.path);
    if (size.isValid()) {
        parts << QStringLiteral("%1×%2").arg(size.width()).arg(size.height());
    }
    parts << locale.formattedDataSize(
      entry.bytes, 1, QLocale::DataSizeTraditionalFormat);
    return parts.join(QStringLiteral(" · "));
}

void HistoryModel::onThumbnail(const QString& path,
                               const QImage& thumbnail,
                               const QSize& size)
{
    // An empty one as well, to not try again
    m_thumbnails.insert(path, new QImage(thumbnail));
    if (size.isValid()) {
        m_sizes.insert(path, size);
    }
    for (int row = 0; row < m_entries.size(); ++row) {
        if (m_entries.at(row).record.path == path) {
            emit dataChanged(index(row), index(row));
            break;
        }
    }
}

HistoryFilter::HistoryFilter(HistoryModel* model, QObject* parent)
  : QSortFilterProxyModel(parent)
  , m_model(model)
{
    // A thumbnail does not change which captures match
    setDynamicSortFilter(false);
    setSourceModel(model);
}

void HistoryFilter::setQuery(const QString& query)
{
    m_query = query;
    invalidateFilter();
}

void HistoryFilter::setType(Type type)
{
    m_type = type;
    invalidateFilter();
}

bool HistoryFilter::filterAcceptsRow(int row, const QModelIndex& parent) const
{
    Q_UNUSED(parent)
    const CaptureRecord& record = m_model->record(row);
    if (m_type != All && record.isVideo() != (m_type == Videos)) {
        return false;
    }
    return record.matches(m_query, QDate::currentDate());
}
