# Capture History Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A searchable, newest-first window of saved screenshots and recordings, opened from the tray, the command line or an optional global shortcut.

**Architecture:** Every successful save appends one JSON line to a log shared by all Flameshot processes. The daemon hosts a `QListView` window over a list model and a filter proxy. X11 supplies window names at capture time and the global key grab, both through xcb.

**Tech Stack:** C++20, Qt 6.2+ (Core, Gui, Widgets, DBus, Test), xcb, CMake.

**Spec:** `docs/superpowers/specs/2026-12-25-capture-history-design.md`

## Global Constraints

- Qt >= 6.2.4. No new package dependencies.
- Must build without xcb, and on macOS and Windows: guard with `ENABLE_RECORDING` (defined when xcb is found) or `Q_OS_*`.
- New files: SPDX header `GPL-3.0-or-later`, `2026 Flameshot Contributors`; format with the repository's `.clang-format`.
- All visible text through `tr()`.
- Shortcut key `CAPTURE_HISTORY`, unset by default. Do not touch `SCREENSHOT_HISTORY` (Latest Uploads).
- Setting `saveCaptureHistory`, Bool, default `true`.
- Tests and manual runs use a temporary `HOME`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME`, never the user's own files or running daemon.

## Review Focus

1. Truncated or corrupt log line (crash, full disk): skip that line, keep the rest. Task 1.
2. Two processes adding at once (`flameshot gui` and the daemon): no entry lost. Task 1.
3. The same path saved again: one entry, with the newest details. Task 1.
4. Window title with newlines, quotes, or non-Latin text: round-trips and is searchable. Task 1.
5. Shortcut already taken by the desktop: warn, keep running, try again when changed. Task 5.

---

### Task 1: History log

**Files:** Create `src/history/capturehistory.{h,cpp}`, `src/history/CMakeLists.txt`, `tests/history/{CMakeLists.txt,test_history.cpp}`. Modify `CMakeLists.txt` (option `BUILD_HISTORY_TESTS`), `src/CMakeLists.txt`.

**Interfaces — produces:**
```cpp
struct CaptureRecord {
    QString path; QDateTime when; QSize size;
    qint64 durationMs = -1; QString app; QString title;
    bool isVideo() const;                          // mp4, webm, mkv
    bool matches(const QString& query, const QDate& today) const;
};
class CaptureHistory {
public:
    CaptureHistory(const QString& directory, const QStringList& importFolders);
    static CaptureHistory standard();              // GenericDataLocation/flameshot + configured folders
    bool add(const CaptureRecord& record);
    QList<CaptureRecord> records() const;          // newest first, missing files included
    bool remove(const QStringList& paths);
    bool clear();
    QString posterPath(const QString& path) const; // <directory>/posters/<sha1>.png
};
```
Log: `<directory>/captures.jsonl`, mode 0600, directory 0700. All access holds a `QLockFile` (5 s timeout). `standard()` lives in its own file `src/history/standardhistory.cpp`, so tests do not need ConfigHandler.

- [ ] Write failing tests: `addAndReadNewestFirst`, `importsFoldersOnce` (nested and non-media files ignored; an add before the first read still imports; nothing comes back after `clear()`), `samePathKeepsNewest`, `skipsCorruptLines` (a good line, `{"path":`, a good line gives 2 records; also a last line without a newline followed by `add`), `unusualTitles` (`"a\n\"b\" 日本語"`), `concurrentAdds` (4 threads x 50 adds gives 200 records), `removeKeepsFile`, `clearKeepsFiles` (posters deleted, captures kept), `filePermissions`, `matches_data` (`dec 23`, `2026-12-23`, `today`, `yesterday`, `video`, `FIREFOX invoice` match; `firefox pizza` does not; an empty query matches).
- [ ] Run `cmake -S . -B build -G Ninja -DBUILD_HISTORY_TESTS=ON && ninja -C build test_history`; expect a failure to compile.
- [ ] Implement. `add` appends; `remove` and `clear` rewrite through `QSaveFile`. The import runs under the lock when the log file does not exist. Month names match in English and in the current locale.
- [ ] Run `ctest --test-dir build -R history --output-on-failure`; expect PASS.
- [ ] Commit `Add a log of saved captures`.

### Task 2: App and window names

**Files:** Create `src/history/capturesource.{h,cpp}`, `src/history/x11windows.cpp`. Modify `src/core/flameshot.cpp`, `src/widgets/capture/capturewidget.cpp`. Test: `tests/history/test_history.cpp`.

**Interfaces — produces:**
```cpp
struct SourceWindow { QRect geometry; QString app; QString title; }; // physical pixels
struct CaptureSource { QString app; QString title; };
namespace CaptureSources {
    CaptureSource pick(const QList<SourceWindow>& topmostFirst, const QRect& region);
    void snapshot();                    // before Flameshot shows a window
    void select(const QRect& physical); // null rect: use the active window
    CaptureSource current();
}
```
- [ ] Write failing tests for `pick`: largest *visible* part wins, so a window hidden behind another loses; no overlap gives an empty source; topmost wins a tie.
- [ ] Implement `pick` by subtracting windows already seen from a `QRegion`; tests PASS.
- [ ] Implement `snapshot` from `_NET_CLIENT_LIST_STACKING`, `_NET_ACTIVE_WINDOW`, `_NET_WM_NAME` (else `WM_NAME`), the class part of `WM_CLASS`, geometry in root coordinates. Skip minimized windows, other workspaces, desktop and dock types, and Flameshot's own. Empty without X11.
- [ ] Call `snapshot()` at the start of `gui`, `screen` and `full`; `select()` before export and before recording, with `RecordingGeometry::toPhysical`.
- [ ] Commit `Remember which window a capture shows`.

### Task 3: Record every save

**Files:** Modify `src/utils/screenshotsaver.{h,cpp}`, `src/core/flameshotdaemon.{h,cpp}`, `src/recording/recordingsession.{h,cpp}`, `src/utils/confighandler.{h,cpp}`, `src/config/generalconf.{h,cpp}`, `flameshot.example.ini`.

**Interfaces — consumes** Tasks 1 and 2. **Produces** `void recordCapture(const QString& path, const QSize& size, const CaptureSource& source, qint64 durationMs = -1)`, which does nothing when `saveCaptureHistory` is off and only logs a warning on failure, so a capture never fails because of history.

- [ ] Add the setting, its getter and setter, the General tab checkbox **Keep a history of captures**, and the example entry.
- [ ] Call it after a successful write in `saveToFilesystem` and `saveToFilesystemGUI`.
- [ ] Copied captures are saved by the daemon: append `app` and `title` to the end of the `attachScreenshotToClipboard` stream (D-Bus and KDSingleApplication) and read them only if present, as `readPin` does, so other versions still work. Use an empty source when a pin is saved.
- [ ] Recordings: call it in `onStopped` when not restarting, with the elapsed time. Shortly after `onStarted`, grab the region as the poster and save it to `posterPath` on success only.
- [ ] Verify under `xvfb-run` with a private D-Bus session: `flameshot full -p <dir>` and `flameshot full -c` with `saveAfterCopy=true` each add exactly one line; with the setting off, none.
- [ ] Commit `Add saved captures to the history`.

### Task 4: History window, tray and command

**Files:** Create `src/history/{historymodel,historydelegate,thumbnailloader,historywindow}.{h,cpp}`. Modify `src/widgets/trayicon.cpp`, `src/main.cpp`, `src/core/{flameshotdaemon,flameshotdbusadapter}.{h,cpp}`, `data/dbus/org.flameshot.Flameshot.xml`, `data/shell-completion/*`, `data/man/man1/flameshot.1`, `docs/history.md`, `README.md`. Test: `tests/history/test_historymodel.cpp`.

**Interfaces — consumes** Task 1. **Produces** `static void FlameshotDaemon::showHistory()`; D-Bus method `showHistory()`; `HistoryModel::reload()`, `HistoryFilter::setQuery(QString)`, `HistoryFilter::setType(Type)`.

- [ ] Write failing model tests: missing files are left out; order is newest first; query and type combine; filtering 10,000 records takes under 200 ms.
- [ ] Implement model and filter; tests PASS.
- [ ] Thumbnails: load off the main thread, only for visible rows, scaled on read, cached in memory with a limit. Dimensions missing from the record are read here. Videos use `posterPath`, then the freedesktop thumbnail cache, then a film icon.
- [ ] Build the window from the spec: focus starts in search, Down moves into the list, Enter opens, Esc closes. Separate messages for an empty history and for no match. It reloads when the log changes and keeps the selection.
- [ ] Actions: Open with `QDesktopServices`; Show in folder with `org.freedesktop.FileManager1.ShowItems`, else open the folder; Copy sets the clipboard in the daemon directly, *not* through `saveToClipboard`, which would save another file; trash with `QFile::moveToTrash`, removing the entry only on success.
- [ ] The daemon keeps one window, raises it if open, and counts it in `m_widgets` so that an idle daemon does not quit. `flameshot history` calls `showHistory` over D-Bus, or KDSingleApplication on macOS and Windows.
- [ ] Verify under Xvfb: screenshots of the full, filtered and empty window in light and dark palettes; Copy adds no file or log line.
- [ ] Commit `Add a window with the history of captures`.

### Task 5: Optional global shortcut

**Files:** Create `src/core/globalhotkey.{h,cpp}`. Modify `src/core/flameshotdaemon.{h,cpp}`, `src/utils/confighandler.cpp`, `src/config/shortcutswidget.cpp`, `docs/history.md`.

**Interfaces — consumes** `FlameshotDaemon::showHistory()`. **Produces**
```cpp
class GlobalHotkey : public QObject { // signal: activated()
public:
    static bool isSupported();        // false on Wayland and without xcb
    bool setShortcut(const QKeySequence& keys); // empty: release; false: taken or unsupported key
};
```
- [ ] Add `SHORTCUT("CAPTURE_HISTORY", )` and the row **Capture history (global)**, shown when `isSupported()`.
- [ ] X11: `xcb_grab_key` on the root window through Qt's connection, for every combination of Caps Lock and Num Lock; `QAbstractNativeEventFilter` for key presses; grab again on `XCB_MAPPING_NOTIFY`. Support letters, digits, F1-F35, Print, navigation keys and punctuation. macOS and Windows: wrap `QHotkey`.
- [ ] The daemon applies it at start and on `ConfigHandler::fileChanged`, only if the value changed. On failure, notify once: `The shortcut %1 for the capture history is already in use`.
- [ ] Verify under Xvfb with `xdotool key`: unset does nothing; set opens the window, also with Num Lock on; changing it works without a restart and frees the old key; a key grabbed by another client gives the warning and the daemon keeps running.
- [ ] Commit `Open the capture history with a global shortcut`.

### Task 6: Whole-feature check

- [ ] Build with default options, with `-DENABLE_IMGUR=ON`, and without xcb (hide the header with `-DCMAKE_IGNORE_PATH=/usr/include`, confirming "xcb not found" in the output); run the history and recording tests.
- [ ] Walk through every line of the spec in the running app and list anything that could not be checked here, such as macOS, Windows, and a real GNOME recording.
