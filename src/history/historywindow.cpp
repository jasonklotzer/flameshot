// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "historywindow.h"

#include "core/flameshotdaemon.h"
#include "history/historydelegate.h"
#include "history/historymodel.h"
#include "utils/globalvalues.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>
#include <QStackedWidget>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
#include <QDir>
#include <QProcess>
#else
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

namespace {
constexpr int RELOAD_DELAY_MS = 150;
}

HistoryWindow::HistoryWindow(const CaptureHistory& history, QWidget* parent)
  : QWidget(parent)
  , m_history(history)
  , m_model(new HistoryModel(history, this))
  , m_filter(new HistoryFilter(m_model, this))
  , m_search(new QLineEdit(this))
  , m_list(new QListView(this))
  , m_stack(new QStackedWidget(this))
  , m_message(new QLabel(this))
  , m_status(new QLabel(this))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setWindowTitle(tr("Capture History"));
    resize(720, 600);

    m_search->setPlaceholderText(
      tr("Search by name, app, window title, date or type"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    auto* type = new QComboBox(this);
    type->addItem(tr("All types"), HistoryFilter::All);
    type->addItem(tr("Images"), HistoryFilter::Images);
    type->addItem(tr("Videos"), HistoryFilter::Videos);
    type->setAccessibleName(tr("Type of the captures"));

    m_list->setModel(m_filter);
    m_list->setItemDelegate(new HistoryDelegate(m_list));
    m_list->setUniformItemSizes(true);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setAlternatingRowColors(true);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setAccessibleName(tr("Captures"));
    m_list->installEventFilter(this);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_stack->addWidget(m_list);
    m_stack->addWidget(m_message);

    auto* menu = createMenu();
    auto* buttons = new QHBoxLayout();
    buttons->addWidget(m_status, 1);
    for (int i = 0; i < 3; ++i) {
        auto* button = new QToolButton(this);
        button->setDefaultAction(m_captureActions[i]);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        buttons->addWidget(button);
    }
    auto* more = new QToolButton(this);
    more->setText(tr("More"));
    more->setMenu(menu);
    more->setPopupMode(QToolButton::InstantPopup);
    buttons->addWidget(more);

    auto* top = new QHBoxLayout();
    top->addWidget(m_search, 1);
    top->addWidget(type);
    auto* layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(m_stack, 1);
    layout->addLayout(buttons);

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString& q) {
        m_filter->setQuery(q);
        selectRow(0);
    });
    connect(type, &QComboBox::currentIndexChanged, this, [this, type]() {
        m_filter->setType(
          static_cast<HistoryFilter::Type>(type->currentData().toInt()));
        selectRow(0);
    });
    connect(
      m_list, &QListView::doubleClicked, this, &HistoryWindow::openCapture);
    connect(m_list,
            &QListView::customContextMenuRequested,
            this,
            [this, menu](const QPoint& position) {
                if (m_list->indexAt(position).isValid()) {
                    menu->popup(m_list->viewport()->mapToGlobal(position));
                }
            });

    setTabOrder(m_search, type);
    setTabOrder(type, m_list);

    // Other processes add captures as well
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(RELOAD_DELAY_MS);
    connect(&m_reloadTimer, &QTimer::timeout, m_model, &HistoryModel::reload);
    connect(&m_watcher,
            &QFileSystemWatcher::fileChanged,
            &m_reloadTimer,
            qOverload<>(&QTimer::start));
    connect(m_model,
            &HistoryModel::aboutToReload,
            this,
            &HistoryWindow::rememberSelection);
    connect(m_model, &HistoryModel::reloaded, this, &HistoryWindow::onReloaded);
    updateState();
    m_model->reload();
    m_search->setFocus();
}

QMenu* HistoryWindow::createMenu()
{
    auto* menu = new QMenu(this);
    const auto add = [this, menu](const QString& text, auto slot) {
        auto* action = menu->addAction(text, this, slot);
        m_captureActions << action;
        return action;
    };
    // The first ones are buttons as well
    add(tr("Open"), &HistoryWindow::openCapture);
    add(tr("Show in folder"), &HistoryWindow::showInFolder);
    add(tr("Copy"), &HistoryWindow::copyCapture);
    menu->addSeparator();
    add(tr("Remove from history"), &HistoryWindow::removeFromHistory)
      ->setToolTip(tr("The file is kept"));
    add(tr("Move to trash..."), &HistoryWindow::moveToTrash);
    menu->addSeparator();
    menu->addAction(tr("Clear history..."), this, &HistoryWindow::clearHistory);
    menu->setToolTipsVisible(true);
    return menu;
}

bool HistoryWindow::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() != QEvent::KeyPress) {
        return QWidget::eventFilter(object, event);
    }
    auto* keyEvent = static_cast<QKeyEvent*>(event);
    switch (keyEvent->key()) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
            openCapture();
            return true;
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
            if (object == m_search) {
                // Browse the results without leaving the search
                QCoreApplication::sendEvent(m_list, event);
                return true;
            }
            break;
        case Qt::Key_Delete:
            if (object == m_list) {
                moveToTrash();
                return true;
            }
            break;
        default:
            if (object == m_list) {
                if (keyEvent->matches(QKeySequence::Copy)) {
                    copyCapture();
                    return true;
                }
                if (!keyEvent->text().isEmpty() &&
                    keyEvent->text().at(0).isPrint()) {
                    m_search->setFocus();
                    QCoreApplication::sendEvent(m_search, event);
                    return true;
                }
            }
    }
    return QWidget::eventFilter(object, event);
}

void HistoryWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

void HistoryWindow::rememberSelection()
{
    m_selectedPath = currentPath();
    m_selectedRow = m_list->currentIndex().row();
    m_scroll = m_list->verticalScrollBar()->value();
}

void HistoryWindow::onReloaded(bool okay)
{
    m_loaded = m_loaded || okay;
    // Files that are replaced are not watched anymore
    if (m_watcher.files().isEmpty()) {
        m_watcher.addPath(m_history.logPath());
    }
    if (!okay) {
        updateState();
        m_status->setText(tr("Unable to read the history"));
        return;
    }
    const auto same =
      m_filter->match(m_filter->index(0, 0),
                      HistoryModel::PathRole,
                      m_selectedPath,
                      1,
                      Qt::MatchExactly | Qt::MatchCaseSensitive);
    // Select the neighbor if the capture was removed
    selectRow(same.isEmpty() ? qMax(0, m_selectedRow) : same.first().row());
    m_list->verticalScrollBar()->setValue(m_scroll);
}

void HistoryWindow::selectRow(int row)
{
    const int count = m_filter->rowCount();
    m_list->setCurrentIndex(m_filter->index(qMin(row, count - 1), 0));
    updateState();
}

void HistoryWindow::updateState()
{
    const int count = m_filter->rowCount();
    if (!m_loaded) {
        m_message->setText(tr("Reading the history..."));
    } else if (m_model->rowCount() == 0) {
        m_message->setText(tr("There are no captures yet. Screenshots and "
                              "videos appear here once they are saved."));
    } else {
        m_message->setText(tr("No capture matches the search"));
    }
    m_stack->setCurrentWidget(count > 0 ? static_cast<QWidget*>(m_list)
                                        : m_message);
    m_status->setText(tr("Captures: %1").arg(count));
    for (auto* action : std::as_const(m_captureActions)) {
        action->setEnabled(count > 0);
    }
}

QString HistoryWindow::currentPath() const
{
    return m_list->currentIndex().data(HistoryModel::PathRole).toString();
}

void HistoryWindow::openCapture()
{
    const QString path = currentPath();
    if (path.isEmpty()) {
        return;
    }
    if (!QFileInfo::exists(path)) {
        m_model->reload();
        m_status->setText(tr("The file does not exist anymore"));
    } else if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        m_status->setText(tr("Unable to open the file"));
    }
}

void HistoryWindow::showInFolder()
{
    const QString path = currentPath();
    if (path.isEmpty()) {
        return;
    }
#if defined(Q_OS_MACOS)
    QProcess::startDetached("open", { "-R", path });
#elif defined(Q_OS_WIN)
    QProcess::startDetached("explorer.exe",
                            { "/select,", QDir::toNativeSeparators(path) });
#else
    auto message =
      QDBusMessage::createMethodCall("org.freedesktop.FileManager1",
                                     "/org/freedesktop/FileManager1",
                                     "org.freedesktop.FileManager1",
                                     "ShowItems");
    message << QStringList(
                 QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded))
            << QString();
    auto* watcher = new QDBusPendingCallWatcher(
      QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher,
            &QDBusPendingCallWatcher::finished,
            this,
            [path](QDBusPendingCallWatcher* call) {
                if (QDBusPendingReply<>(*call).isError()) {
                    QDesktopServices::openUrl(
                      QUrl::fromLocalFile(QFileInfo(path).path()));
                }
                call->deleteLater();
            });
#endif
}

void HistoryWindow::copyCapture()
{
    const QModelIndex index = m_list->currentIndex();
    if (index.isValid()) {
        const bool okay = FlameshotDaemon::copyFileToClipboard(
          currentPath(), index.data(HistoryModel::IsVideoRole).toBool());
        m_status->setText(okay ? tr("Copied to clipboard")
                               : tr("Unable to read the file"));
    }
}

void HistoryWindow::removeFromHistory()
{
    if (!m_history.remove({ currentPath() })) {
        m_status->setText(tr("Unable to change the history"));
        return;
    }
    m_model->reload();
}

void HistoryWindow::moveToTrash()
{
    const QString path = currentPath();
    if (path.isEmpty() ||
        QMessageBox::question(
          this,
          tr("Move to trash"),
          tr("Move %1 to the trash?").arg(QFileInfo(path).fileName())) !=
          QMessageBox::Yes) {
        return;
    }
    if (!QFile::moveToTrash(path)) {
        QMessageBox::warning(this,
                             tr("Move to trash"),
                             tr("Unable to move %1 to the trash").arg(path));
        return;
    }
    m_history.remove({ path });
    m_model->reload();
}

void HistoryWindow::clearHistory()
{
    if (QMessageBox::question(
          this,
          tr("Clear history"),
          tr("Remove all captures from the history? The files are kept.")) !=
        QMessageBox::Yes) {
        return;
    }
    if (!m_history.clear()) {
        m_status->setText(tr("Unable to change the history"));
        return;
    }
    m_model->reload();
}
