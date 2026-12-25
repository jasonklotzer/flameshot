// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "capturehistory.h"
#include "utils/confighandler.h"

#include <QStandardPaths>

CaptureHistory CaptureHistory::standard()
{
    ConfigHandler config;
    QStringList folders{ config.savePath() };
#ifdef ENABLE_RECORDING
    folders << config.videoSavePath();
#endif
    return { QStandardPaths::writableLocation(
               QStandardPaths::GenericDataLocation) +
               "/flameshot",
             folders };
}
