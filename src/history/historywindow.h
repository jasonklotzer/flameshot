// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include "history/capturehistory.h"

#include <QFileSystemWatcher>
#include <QTimer>
#include <QWidget>

class HistoryFilter;
class HistoryModel;
class QLabel;
class QLineEdit;
class QListView;
class QMenu;
class QStackedWidget;

// Lists, finds and opens the captures of the user
class HistoryWindow : public QWidget
{
    Q_OBJECT
public:
    explicit HistoryWindow(const CaptureHistory& history,
                           QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* object, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QMenu* createMenu();
    void rememberSelection();
    void onReloaded(bool okay);
    void updateState();
    void selectRow(int row);
    QString currentPath() const;

    void openCapture();
    void showInFolder();
    void copyCapture();
    void removeFromHistory();
    void moveToTrash();
    void clearHistory();

    CaptureHistory m_history;
    HistoryModel* m_model;
    HistoryFilter* m_filter;
    QLineEdit* m_search;
    QListView* m_list;
    QStackedWidget* m_stack;
    QLabel* m_message; // shown instead of an empty list
    QLabel* m_status;
    QList<QAction*> m_captureActions; // need a selected capture
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
    bool m_loaded = false;
    QString m_selectedPath; // while the captures are read again
    int m_selectedRow = 0;
    int m_scroll = 0;
};
