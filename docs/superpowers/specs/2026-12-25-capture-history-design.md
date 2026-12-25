# Capture history: design

**Why:** find an earlier screenshot or recording again without digging through
folders. File names are mostly timestamps, so app and window names are kept too.

## Behavior

- A **Capture History** window lists screenshots and recordings, newest first.
  Each row has a thumbnail, file name, app and window title, date and time,
  dimensions, file size, and the duration of recordings.
- Search filters while typing. It matches file name, app, window title, date
  (`2026-12-23`, `dec 23`, `today`, `yesterday`) and type (`image`, `video`),
  ignoring case. Every word must match. A second filter picks
  All types / Images / Videos.
- Double-click or Enter opens the default app. Buttons: Open, Show in folder,
  Copy (the image itself; the file for a video). The menu has
  **Remove from history** (keeps the file) and **Move to trash** (asks first).
- Ways in:
  - **Capture History** in the tray menu.
  - `flameshot history`.
  - A global shortcut, **unset by default**, in Configuration → Shortcuts. It
    works on X11, macOS and Windows, takes effect without a restart, and needs
    Flameshot running in the background. Wayland does not let applications
    register one, so the row is hidden there; bind `flameshot history` in the
    desktop settings instead.
- History refers to saved files and never duplicates them. Captures that were
  only copied, pinned or uploaded, and not saved, are not listed.
- Files that no longer exist are not shown. Their entries are kept, so a drive
  that is mounted again brings them back.
- The first use adds the media files directly inside the current screenshot and
  video folders (no subfolders), dated by modification time, without app or
  window name or duration. This includes files other programs saved there.
- No limit on entries. Setting **Keep a history of captures** (General tab,
  `saveCaptureHistory`, default on). **Clear history** never deletes captures.
- All data stays local and readable by the user only.
- Latest Uploads is unchanged.

## Limits

- App and window names come from X11. They are empty on Wayland, macOS and
  Windows, and for older files.
- Recordings only exist on GNOME with X11.

## Approaches

1. **Own log of saved files, plus one import of the folders (picked).** Knows
   app, title and duration, covers files saved anywhere, small change.
2. Scan the folders each time. No storage, but no app or window names, and
   captures saved elsewhere are missed.
3. SQLite. Indexed search, but adds a Qt module and a package dependency for a
   list that is filtered in memory in milliseconds.

For the shortcut on X11: QHotkey would be fetched from the network at build time
and is not in the Debian build dependencies. xcb already is, so the key is
grabbed with xcb there. macOS and Windows keep using QHotkey.

The background process hosts the window, so there is only one and an image copied
from it stays on the clipboard after the window closes.
