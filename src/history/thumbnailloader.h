// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include <QImage>
#include <QObject>
#include <QSet>
#include <QSize>
#include <QThreadPool>

// Reads small versions of images in the background
class ThumbnailLoader : public QObject
{
    Q_OBJECT
public:
    explicit ThumbnailLoader(QObject* parent = nullptr);
    ~ThumbnailLoader() override;

    // The latest request is handled first. A video uses the poster, or the
    // thumbnail that the desktop made of it.
    void request(const QString& path, bool video, const QString& poster);

signals:
    // The thumbnail is null if there is none. The size is the one of the image
    // itself, it is invalid for videos.
    void loaded(const QString& path,
                const QImage& thumbnail,
                const QSize& size);

private:
    QThreadPool m_pool;
    QSet<QString> m_pending;
    int m_priority = 0;
};
