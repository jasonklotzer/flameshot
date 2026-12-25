// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include "history/capturesource.h"
#include "recording/recordingoverlay.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QMenu;
class QScreen;
class QSystemTrayIcon;
class RecordingToolbar;
class ScreencastClient;

struct RecordingRequest
{
    QScreen* screen = nullptr;
    QRect selection; // in logical pixels, relative to the screen
    QList<Annotation> annotations;
    QList<QRect> covers; // areas to hide, relative to the screen
    QColor color;
};

// A recording from the moment the region is selected until the file is saved.
// It lives in the process that showed the capture widget. Other processes can
// stop it with D-Bus.
class RecordingSession : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.flameshot.Recording")

public:
    static bool isSupported();
    static bool start(const RecordingRequest& request);
    // Stop the recording of this or another process. Returns false if there is
    // nothing to stop.
    static bool stopRunning();

public slots:
    Q_SCRIPTABLE void stop();
    void restart();

private:
    enum class State
    {
        Starting,
        Recording,
        Stopping,
    };
    enum class AfterStart
    {
        Record,
        Save,
        Restart,
    };

    explicit RecordingSession(const RecordingRequest& request);
    ~RecordingSession() override;

    void initTrayIcon();
    void startRecorder();
    void onStarted(const QString& path);
    void onStopped();
    void onFailed(const QString& reason);
    void stopRecorder(bool restart);
    void updateElapsed();
    void grabPoster();
    void finish();

    static QPointer<RecordingSession> m_instance;

    RecordingRequest m_request;
    QRect m_region; // in logical pixels of the desktop
    ScreencastClient* m_client;
    RecordingOverlay* m_overlay;
    RecordingToolbar* m_toolbar;
    QWidget* m_border;
    QSystemTrayIcon* m_trayIcon = nullptr;
    QMenu* m_trayMenu = nullptr;
    QElapsedTimer m_elapsed;
    QTimer m_elapsedTimer;
    QString m_path;
    QPixmap m_poster; // shown for the video in the history
    qint64 m_durationMs = -1;
    CaptureSource m_source;
    State m_state = State::Starting;
    AfterStart m_afterStart = AfterStart::Record;
    bool m_restartAfterStop = false;
};
