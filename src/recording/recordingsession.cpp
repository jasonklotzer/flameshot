// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "recordingsession.h"

#include "core/flameshot.h"
#include "history/recordcapture.h"
#include "recording/recordinggeometry.h"
#include "recording/recordingtoolbar.h"
#include "recording/screencastclient.h"
#include "tools/toolfactory.h"
#include "utils/abstractlogger.h"
#include "utils/confighandler.h"
#include "utils/desktopinfo.h"
#include "utils/filenamehandler.h"
#include "utils/pathinfo.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QPainter>
#include <QScopedPointer>
#include <QScreen>
#include <QSystemTrayIcon>

namespace {
const auto SERVICE = QStringLiteral("org.flameshot.Recording");
const auto OBJECT_PATH = QStringLiteral("/");
const auto EXTENSION = QStringLiteral("mp4");
// In physical pixels. GNOME Shell fails to record anything smaller.
constexpr int MIN_REGION_SIZE = 16;
constexpr int BORDER_WIDTH = 3;
// Time for the compositor to remove the capture widget from the screen
constexpr int START_DELAY_MS = 400;
constexpr int POSTER_DELAY_MS = 200;
constexpr int POSTER_SIZE = 512;

// Frame around the recorded region, just outside of it
class RecordingBorder : public QWidget
{
public:
    explicit RecordingBorder(const QRect& region)
      : QWidget(nullptr,
                Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                  Qt::X11BypassWindowManagerHint |
                  Qt::WindowTransparentForInput)
    {
        // Mutter adds a shadow to opaque windows, which would be recorded
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_QuitOnClose, false);
        setWindowTitle(QStringLiteral("Flameshot recording border"));
        const QMargins margins(
          BORDER_WIDTH, BORDER_WIDTH, BORDER_WIDTH, BORDER_WIDTH);
        setGeometry(region + margins);
        setMask(QRegion(rect()) - QRegion(rect() - margins));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter(this).fillRect(rect(), QColor(0xc0, 0x1c, 0x28));
    }
};

QString outputPath(const QString& directory)
{
    // Picks a name that does not exist yet. GNOME Shell adds the extension.
    QString path = FileNameHandler().properScreenshotPath(directory, EXTENSION);
    path.chop(EXTENSION.size() + 1);
    // GNOME Shell overwrites files, and uses WebM if H.264 does not work
    const QString base = path;
    for (int i = 1; QFileInfo::exists(path + QStringLiteral(".webm")) ||
                    QFileInfo::exists(path + QStringLiteral(".mp4"));
         ++i) {
        path = QStringLiteral("%1_%2").arg(base).arg(i);
    }
    return path;
}
}

QPointer<RecordingSession> RecordingSession::m_instance;

bool RecordingSession::isSupported()
{
    // Wayland does not let applications place the windows for the annotations
    static const bool supported =
      !DesktopInfo().waylandDetected() && ScreencastClient::isAvailable();
    return supported;
}

bool RecordingSession::start(const RecordingRequest& request)
{
    const QRect region =
      RecordingGeometry::toPhysical(request.screen->geometry().topLeft(),
                                    request.screen->devicePixelRatio(),
                                    request.selection);
    if (qMin(region.width(), region.height()) < MIN_REGION_SIZE) {
        AbstractLogger::error()
          << tr("The selection is too small to record a video of it");
        return false;
    }
    auto bus = QDBusConnection::sessionBus();
    if (m_instance || !bus.registerService(SERVICE)) {
        AbstractLogger::error() << tr("The screen is already being recorded");
        return false;
    }
    m_instance = new RecordingSession(request);
    bus.registerObject(
      OBJECT_PATH, m_instance, QDBusConnection::ExportScriptableSlots);
    return true;
}

bool RecordingSession::stopRunning()
{
    if (m_instance) {
        m_instance->stop();
        return true;
    }
    auto bus = QDBusConnection::sessionBus();
    if (bus.interface() == nullptr ||
        !bus.interface()->isServiceRegistered(SERVICE)) {
        return false;
    }
    bus.call(QDBusMessage::createMethodCall(
      SERVICE, OBJECT_PATH, SERVICE, QStringLiteral("stop")));
    return true;
}

RecordingSession::RecordingSession(const RecordingRequest& request)
  : m_request(request)
  , m_region(request.selection.translated(request.screen->geometry().topLeft()))
  , m_client(new ScreencastClient(this))
  , m_overlay(new RecordingOverlay(m_region,
                                   request.selection.topLeft(),
                                   request.annotations,
                                   request.covers,
                                   request.color))
  , m_toolbar(new RecordingToolbar(m_overlay))
  , m_border(new RecordingBorder(m_region))
  , m_source(CaptureSources::current())
{
    connect(
      m_client, &ScreencastClient::started, this, &RecordingSession::onStarted);
    connect(
      m_client, &ScreencastClient::stopped, this, &RecordingSession::onStopped);
    connect(
      m_client, &ScreencastClient::failed, this, &RecordingSession::onFailed);
    connect(m_toolbar,
            &RecordingToolbar::stopRequested,
            this,
            &RecordingSession::stop);
    connect(m_toolbar,
            &RecordingToolbar::restartRequested,
            this,
            &RecordingSession::restart);
    m_elapsedTimer.setInterval(500);
    connect(&m_elapsedTimer,
            &QTimer::timeout,
            this,
            &RecordingSession::updateElapsed);

    initTrayIcon();
    m_border->show();
    m_overlay->show();
    m_toolbar->setRecording(false);
    m_toolbar->showNextTo(m_region, request.screen->availableGeometry());
    QTimer::singleShot(START_DELAY_MS, this, &RecordingSession::startRecorder);
}

RecordingSession::~RecordingSession()
{
    delete m_trayMenu;
    delete m_border;
    delete m_toolbar;
    delete m_overlay;
}

void RecordingSession::initTrayIcon()
{
    // The menu is the only way to pick tools with the mouse if the toolbar
    // does not fit next to the recorded region
    m_trayMenu = new QMenu();
    m_trayMenu->addAction(
      tr("&Stop and save recording"), this, &RecordingSession::stop);
    m_trayMenu->addAction(
      tr("&Restart recording"), this, [this]() { restart(); });
    m_trayMenu->addSeparator();
    ToolFactory factory;
    for (auto type : RecordingOverlay::toolTypes()) {
        const QScopedPointer<CaptureTool> tool(factory.CreateTool(type));
        auto* action = m_trayMenu->addAction(
          tool->name(), m_overlay, [overlay = m_overlay, type]() {
              overlay->toggleTool(type);
          });
        action->setCheckable(true);
        connect(m_overlay,
                &RecordingOverlay::stateChanged,
                action,
                [overlay = m_overlay, action, type]() {
                    action->setChecked(overlay->activeType() == type);
                });
    }
    m_trayMenu->addSeparator();
    m_trayMenu->addAction(tr("&Undo"), m_overlay, &RecordingOverlay::undo);
    m_trayMenu->addAction(tr("R&edo"), m_overlay, &RecordingOverlay::redo);
    m_trayMenu->addAction(
      tr("Remove &all annotations"), m_overlay, &RecordingOverlay::clear);

    m_trayIcon = new QSystemTrayIcon(
      QIcon(PathInfo::whiteIconPath() + "recording.svg"), this);
    m_trayIcon->setToolTip(tr("Flameshot is recording the screen"));
    m_trayIcon->setContextMenu(m_trayMenu);
    connect(m_trayIcon,
            &QSystemTrayIcon::activated,
            this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger) {
                    stop();
                }
            });
    m_trayIcon->show();
}

void RecordingSession::startRecorder()
{
    m_state = State::Starting;
    const QString directory = ConfigHandler().videoSavePath();
    if (!QDir().mkpath(directory) || !QFileInfo(directory).isWritable()) {
        onFailed(tr("%1 is not writable").arg(directory));
        return;
    }
    m_client->start(
      RecordingGeometry::toPhysical(m_request.screen->geometry().topLeft(),
                                    m_request.screen->devicePixelRatio(),
                                    m_request.selection),
      outputPath(directory));
}

void RecordingSession::onStarted(const QString& path)
{
    m_path = path;
    m_state = State::Recording;
    m_elapsed.start();
    m_elapsedTimer.start();
    updateElapsed();
    m_toolbar->setRecording(true);
    QTimer::singleShot(POSTER_DELAY_MS, this, &RecordingSession::grabPoster);

    const auto next = m_afterStart;
    m_afterStart = AfterStart::Record;
    if (next != AfterStart::Record) {
        stopRecorder(next == AfterStart::Restart);
    }
}

void RecordingSession::stop()
{
    if (m_state == State::Recording) {
        stopRecorder(false);
    } else if (m_state == State::Starting) {
        m_afterStart = AfterStart::Save;
    } else {
        // Do not start again if a restart is in progress
        m_restartAfterStop = false;
    }
}

void RecordingSession::restart()
{
    if (m_state == State::Recording) {
        stopRecorder(true);
    }
}

void RecordingSession::stopRecorder(bool restart)
{
    m_state = State::Stopping;
    m_durationMs = m_elapsed.elapsed();
    m_restartAfterStop = restart;
    m_elapsedTimer.stop();
    m_toolbar->setRecording(false);
    m_client->stop();
}

void RecordingSession::onStopped()
{
    if (m_restartAfterStop) {
        m_restartAfterStop = false;
        QFile::remove(m_path);
        m_path.clear();
        m_overlay->reset();
        m_toolbar->setElapsed(QStringLiteral("0:00"));
        startRecorder();
        return;
    }
    const QSize size =
      RecordingGeometry::toPhysical(m_request.screen->geometry().topLeft(),
                                    m_request.screen->devicePixelRatio(),
                                    m_request.selection)
        .size();
    // GNOME Shell rounds down to even numbers
    recordCapture(m_path,
                  size - QSize(size.width() % 2, size.height() % 2),
                  m_source,
                  m_durationMs,
                  m_poster);
    AbstractLogger::info().attachNotificationPath(m_path)
      << tr("Recording saved as ") + m_path;
    finish();
}

void RecordingSession::onFailed(const QString& reason)
{
    QString message = tr("Unable to record the screen: ") + reason;
    if (!m_path.isEmpty() && QFileInfo::exists(m_path)) {
        message += QStringLiteral("\n") +
                   tr("The recording may be incomplete: ") + m_path;
    }
    AbstractLogger::error() << message;
    finish();
}

void RecordingSession::grabPoster()
{
    const QRect& region = m_request.selection;
    const QPixmap poster = m_request.screen->grabWindow(
      0, region.x(), region.y(), region.width(), region.height());
    if (!poster.isNull()) {
        m_poster = poster.scaled(
          QSize(POSTER_SIZE, POSTER_SIZE).boundedTo(poster.size()),
          Qt::KeepAspectRatio,
          Qt::SmoothTransformation);
        m_poster.setDevicePixelRatio(1);
    }
}

void RecordingSession::updateElapsed()
{
    const qint64 seconds = m_elapsed.elapsed() / 1000;
    m_toolbar->setElapsed(QStringLiteral("%1:%2")
                            .arg(seconds / 60)
                            .arg(seconds % 60, 2, 10, QLatin1Char('0')));
}

void RecordingSession::finish()
{
    // Nothing that still arrives from the recorder matters from here on
    m_client->disconnect(this);
    m_elapsedTimer.stop();
    m_overlay->hide();
    m_toolbar->hide();
    m_border->hide();
    m_trayIcon->hide();
    auto bus = QDBusConnection::sessionBus();
    bus.unregisterObject(OBJECT_PATH);
    bus.unregisterService(SERVICE);
    m_instance.clear();
    deleteLater();
    emit Flameshot::instance() -> recordingFinished();
}
