// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include <QCoreApplication>
#include <QThreadPool>

// Threads that read files. They may hang on a drive that does not respond, so
// nothing waits for them, and a pool is never deleted.
inline QThreadPool* createBackgroundPool(int threads)
{
    constexpr int QUIT_TIMEOUT_MS = 500;
    auto* pool = new QThreadPool();
    pool->setMaxThreadCount(threads);
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, pool, [pool]() {
        pool->clear();
        pool->waitForDone(QUIT_TIMEOUT_MS);
    });
    return pool;
}
