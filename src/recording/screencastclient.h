// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include <QObject>
#include <QRect>
#include <QString>

// Client of the screen recorder that is built into GNOME Shell
class ScreencastClient : public QObject
{
    Q_OBJECT
public:
    explicit ScreencastClient(QObject* parent = nullptr);

    static bool isAvailable();

    // GNOME Shell appends the file extension to the given path
    void start(const QRect& physicalRect, const QString& pathWithoutExtension);
    void stop();

signals:
    void started(const QString& path);
    void stopped();
    void failed(const QString& reason);

private slots:
    void onError(const QString& name, const QString& message);

private:
    bool m_recording = false;
};
