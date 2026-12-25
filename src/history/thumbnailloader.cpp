// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "thumbnailloader.h"

#include "history/backgroundpool.h"

#include <QCryptographicHash>
#include <QImageReader>
#include <QPointer>
#include <QStandardPaths>
#include <QUrl>

namespace {
// Twice the size on the screen, for displays with a high resolution
constexpr QSize MAX_SIZE(256, 160);
// Each one may need the memory of a whole screenshot
constexpr int THREADS = 3;

QImage read(const QString& path, QSize* originalSize)
{
    QImageReader reader(path);
    // Trust the content rather than the extension
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.width() > MAX_SIZE.width() || size.height() > MAX_SIZE.height()) {
        reader.setScaledSize(
          size.scaled(MAX_SIZE, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
    }
    const QImage image = reader.read();
    if (originalSize != nullptr && !image.isNull()) {
        *originalSize = size;
    }
    return image;
}

// See https://specifications.freedesktop.org/thumbnail-spec/latest/
QImage readDesktopThumbnail(const QString& path)
{
    const auto hash =
      QCryptographicHash::hash(QUrl::fromLocalFile(path).toEncoded(),
                               QCryptographicHash::Md5)
        .toHex();
    const QString cache =
      QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    for (const char* size : { "large", "x-large", "normal" }) {
        const QImage image =
          read(QStringLiteral("%1/thumbnails/%2/%3.png").arg(cache, size, hash),
               nullptr);
        if (!image.isNull()) {
            return image;
        }
    }
    return {};
}
}

ThumbnailLoader::ThumbnailLoader(QObject* parent)
  : QObject(parent)
{}

void ThumbnailLoader::request(const QString& path,
                              bool video,
                              const QString& poster)
{
    static auto* pool = createBackgroundPool(THREADS);
    if (m_pending.contains(path)) {
        return;
    }
    m_pending.insert(path);
    pool->start(
      [loader = QPointer(this), path, video, poster]() {
          QSize size;
          QImage image = read(video ? poster : path, video ? nullptr : &size);
          if (video && image.isNull()) {
              image = readDesktopThumbnail(path);
          }
          // The loader may only be used in its own thread
          QMetaObject::invokeMethod(
            qApp,
            [loader, path, image, size]() {
                if (loader) {
                    loader->m_pending.remove(path);
                    emit loader->loaded(path, image, size);
                }
            },
            Qt::QueuedConnection);
      },
      ++m_priority);
}
