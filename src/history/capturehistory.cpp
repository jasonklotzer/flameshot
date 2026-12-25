// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "capturehistory.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

namespace {
constexpr int LOCK_TIMEOUT_MS = 5000;
constexpr auto PRIVATE_FILE = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
constexpr auto PRIVATE_FOLDER = PRIVATE_FILE | QFileDevice::ExeOwner;

const QStringList& videoSuffixes()
{
    static const QStringList suffixes{ "mp4", "webm", "mkv" };
    return suffixes;
}

const QStringList& imageSuffixes()
{
    static const QStringList suffixes{ "png",  "jpg",  "jpeg", "bmp",
                                       "webp", "gif",  "tif",  "tiff",
                                       "avif", "heic", "heif", "jxl" };
    return suffixes;
}

QByteArray toLine(const CaptureRecord& record)
{
    QJsonObject json{ { "path", record.path },
                      { "time", record.when.toMSecsSinceEpoch() } };
    if (record.size.isValid()) {
        json["width"] = record.size.width();
        json["height"] = record.size.height();
    }
    if (record.durationMs >= 0) {
        json["duration"] = record.durationMs;
    }
    if (!record.app.isEmpty()) {
        json["app"] = record.app;
    }
    if (!record.title.isEmpty()) {
        json["title"] = record.title;
    }
    return QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
}

// The path is empty if the line is not valid
CaptureRecord fromLine(const QByteArray& line)
{
    const QJsonObject json = QJsonDocument::fromJson(line).object();
    CaptureRecord record;
    record.path = json["path"].toString();
    record.when = QDateTime::fromMSecsSinceEpoch(
      static_cast<qint64>(json["time"].toDouble()));
    if (json.contains("width") && json.contains("height")) {
        record.size = QSize(json["width"].toInt(), json["height"].toInt());
    }
    record.durationMs = static_cast<qint64>(json["duration"].toDouble(-1));
    record.app = json["app"].toString();
    record.title = json["title"].toString();
    return record;
}

// The log must not be used if this fails
class Lock
{
public:
    explicit Lock(const QString& directory)
      : m_file(directory + "/captures.lock")
    {
        if (QDir(directory).exists() || QDir().mkpath(directory)) {
            QFile::setPermissions(directory, PRIVATE_FOLDER);
            m_locked = m_file.tryLock(LOCK_TIMEOUT_MS);
        }
    }
    explicit operator bool() const { return m_locked; }

private:
    QLockFile m_file;
    bool m_locked = false;
};
}

bool CaptureRecord::isVideo() const
{
    return videoSuffixes().contains(QFileInfo(path).suffix().toLower());
}

bool CaptureRecord::matches(const QString& query, const QDate& today) const
{
    const auto words = query.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        return true;
    }
    const QDate date = when.date();
    const auto dateFormat = QStringLiteral("yyyy-MM-dd MMMM d dddd");
    QStringList text{ QFileInfo(path).fileName(),
                      app,
                      title,
                      QLocale::c().toString(date, dateFormat),
                      QLocale().toString(date, dateFormat),
                      isVideo() ? "video recording" : "image screenshot" };
    if (date == today) {
        text << "today";
    } else if (date == today.addDays(-1)) {
        text << "yesterday";
    }
    const QString all = text.join(QLatin1Char('\n'));
    return std::all_of(words.begin(), words.end(), [&all](const QString& word) {
        return all.contains(word, Qt::CaseInsensitive);
    });
}

CaptureHistory::CaptureHistory(const QString& directory,
                               const QStringList& importFolders)
  : m_directory(directory)
  , m_importFolders(importFolders)
{}

QString CaptureHistory::logPath() const
{
    return m_directory + "/captures.jsonl";
}

QString CaptureHistory::posterPath(const QString& path) const
{
    const auto hash =
      QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1);
    return m_directory + "/posters/" + hash.toHex() + ".png";
}

bool CaptureHistory::add(const CaptureRecord& record)
{
    const auto initial = initialRecords();
    const Lock lock(m_directory);
    if (!lock || !ensureLog(initial)) {
        return false;
    }
    QFile file(logPath());
    if (!file.open(QIODevice::ReadWrite)) {
        return false;
    }
    QByteArray line = toLine(record);
    // The last line has no end if writing it was interrupted
    if (file.size() > 0 && file.seek(file.size() - 1) && file.read(1) != "\n") {
        line.prepend('\n');
    }
    return file.seek(file.size()) && file.write(line) == line.size() &&
           file.flush();
}

QList<CaptureRecord> CaptureHistory::records(bool* okay) const
{
    const auto initial = initialRecords();
    const Lock lock(m_directory);
    const bool readable =
      lock && ensureLog(initial) && QFileInfo(logPath()).isReadable();
    if (okay != nullptr) {
        *okay = readable;
    }
    return readable ? read() : QList<CaptureRecord>();
}

bool CaptureHistory::remove(const QStringList& paths)
{
    const auto initial = initialRecords();
    const Lock lock(m_directory);
    // Writing after a failed read would lose everything
    if (!lock || !ensureLog(initial) || !QFileInfo(logPath()).isReadable()) {
        return false;
    }
    auto records = read();
    records.removeIf(
      [&paths](const CaptureRecord& r) { return paths.contains(r.path); });
    if (!write(records)) {
        return false;
    }
    for (const auto& path : paths) {
        QFile::remove(posterPath(path));
    }
    return true;
}

bool CaptureHistory::clear()
{
    const Lock lock(m_directory);
    if (!lock || !write({})) {
        return false;
    }
    QDir(m_directory + "/posters").removeRecursively();
    return true;
}

QList<CaptureRecord> CaptureHistory::initialRecords() const
{
    if (QFileInfo::exists(logPath())) {
        return {};
    }
    QStringList filters;
    for (const auto& suffix : imageSuffixes() + videoSuffixes()) {
        filters << "*." + suffix;
    }
    QList<CaptureRecord> records;
    QSet<QString> seen;
    for (const auto& folder : m_importFolders) {
        if (folder.isEmpty()) {
            continue;
        }
        for (const auto& info :
             QDir(folder).entryInfoList(filters, QDir::Files)) {
            CaptureRecord record;
            record.path = info.absoluteFilePath();
            record.when = info.lastModified();
            if (!seen.contains(record.path)) {
                seen.insert(record.path);
                records << record;
            }
        }
    }
    return records;
}

// Create the log if this is the first use. Requires the lock.
bool CaptureHistory::ensureLog(const QList<CaptureRecord>& initial) const
{
    return QFileInfo::exists(logPath()) || write(initial);
}

QList<CaptureRecord> CaptureHistory::read() const
{
    QFile file(logPath());
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QList<CaptureRecord> records;
    while (!file.atEnd()) {
        const auto record = fromLine(file.readLine());
        if (!record.path.isEmpty()) {
            records << record;
        }
    }
    // The last line about a file counts
    std::reverse(records.begin(), records.end());
    QSet<QString> seen;
    records.removeIf([&seen](const CaptureRecord& record) {
        if (seen.contains(record.path)) {
            return true;
        }
        seen.insert(record.path);
        return false;
    });
    std::stable_sort(
      records.begin(), records.end(), [](const auto& a, const auto& b) {
          return a.when > b.when;
      });
    return records;
}

bool CaptureHistory::write(const QList<CaptureRecord>& records) const
{
    QSaveFile file(logPath());
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.setPermissions(PRIVATE_FILE);
    // Oldest first, like the lines that are added later
    for (auto it = records.crbegin(); it != records.crend(); ++it) {
        file.write(toLine(*it));
    }
    return file.commit();
}
