// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include "tools/capturetool.h"

#include <QMap>
#include <QWidget>

class QBoxLayout;
class QLabel;
class QToolButton;
class RecordingOverlay;

class RecordingToolbar : public QWidget
{
    Q_OBJECT
public:
    explicit RecordingToolbar(RecordingOverlay* overlay);

    // Move next to the region, or stay hidden if there is no room for it
    void showNextTo(const QRect& region, const QRect& available);
    void setElapsed(const QString& text);
    void setRecording(bool recording);

signals:
    void stopRequested();
    void restartRequested();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QToolButton* addButton(const QIcon& icon, const QString& tip);
    void updateState();
    void setVertical(bool vertical);

    RecordingOverlay* m_overlay;
    QBoxLayout* m_layout;
    QLabel* m_elapsed;
    QMap<CaptureTool::Type, QToolButton*> m_tools;
    QMap<QToolButton*, QColor> m_colors;
    QToolButton* m_undo;
    QToolButton* m_redo;
    QToolButton* m_restart;
    QToolButton* m_stop;
};
