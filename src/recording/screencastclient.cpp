// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "screencastclient.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

namespace {
const auto SERVICE = QStringLiteral("org.gnome.Shell.Screencast");
const auto PATH = QStringLiteral("/org/gnome/Shell/Screencast");
constexpr int FRAMERATE = 30;
constexpr int START_TIMEOUT_MS = 15000;
// Finishing the file of a long recording can take a while
constexpr int STOP_TIMEOUT_MS = 120000;

QDBusMessage call(const QString& method)
{
    return QDBusMessage::createMethodCall(SERVICE, PATH, SERVICE, method);
}
}

ScreencastClient::ScreencastClient(QObject* parent)
  : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(SERVICE,
                PATH,
                SERVICE,
                QStringLiteral("Error"),
                this,
                SLOT(onError(QString, QString)));
    auto* watcher = new QDBusServiceWatcher(
      SERVICE, bus, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this]() {
        // It also quits by itself after a while without anything to record
        if (m_recording) {
            m_recording = false;
            emit failed(tr("The GNOME screen recorder has quit"));
        }
    });
}

bool ScreencastClient::isAvailable()
{
    auto* bus = QDBusConnection::sessionBus().interface();
    return bus != nullptr &&
           (bus->isServiceRegistered(SERVICE) ||
            bus->activatableServiceNames().value().contains(SERVICE));
}

void ScreencastClient::start(const QRect& physicalRect,
                             const QString& pathWithoutExtension)
{
    // GNOME Shell replaces %d and %t in the path
    QString path = pathWithoutExtension;
    path.replace(QLatin1Char('%'), QLatin1String("%%"));
    auto message = call(QStringLiteral("ScreencastArea"));
    message << physicalRect.x() << physicalRect.y() << physicalRect.width()
            << physicalRect.height() << path
            << QVariantMap{ { QStringLiteral("draw-cursor"), true },
                            { QStringLiteral("framerate"), FRAMERATE } };
    auto* watcher = new QDBusPendingCallWatcher(
      QDBusConnection::sessionBus().asyncCall(message, START_TIMEOUT_MS), this);
    connect(watcher,
            &QDBusPendingCallWatcher::finished,
            this,
            [this](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                const QDBusPendingReply<bool, QString> reply = *w;
                if (reply.isError()) {
                    emit failed(reply.error().message());
                } else if (!reply.argumentAt<0>()) {
                    emit failed(tr("GNOME refused to record the screen"));
                } else {
                    m_recording = true;
                    emit started(reply.argumentAt<1>());
                }
            });
}

void ScreencastClient::stop()
{
    // From here on the reply tells if something went wrong
    m_recording = false;
    auto* watcher = new QDBusPendingCallWatcher(
      QDBusConnection::sessionBus().asyncCall(
        call(QStringLiteral("StopScreencast")), STOP_TIMEOUT_MS),
      this);
    connect(watcher,
            &QDBusPendingCallWatcher::finished,
            this,
            [this](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                const QDBusPendingReply<bool> reply = *w;
                if (reply.isError()) {
                    emit failed(reply.error().message());
                } else if (!reply.value()) {
                    emit failed(tr("GNOME could not finish the recording"));
                } else {
                    emit stopped();
                }
            });
}

void ScreencastClient::onError(const QString& name, const QString& message)
{
    Q_UNUSED(name)
    emit failed(message);
}
