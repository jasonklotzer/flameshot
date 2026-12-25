# Capture history

Flameshot remembers the screenshots and videos you save, so you can find and open them later. The latest ones come first.

## Opening it

- Click **Capture History** in the menu of the tray icon.
- Run `flameshot history`.
- Press a shortcut. There is none until you set one, see below.

## Finding a capture

Type in the search field. It looks at the file name, the application and the title of the window in the capture, the date and the type. All words have to match, for example:

- `firefox invoice`
- `dec 23` or `2026-12-23`
- `yesterday video`

Use the arrow keys to select a capture and press <kbd>Enter</kbd> to open it. A double-click opens it as well. The buttons show the file in its folder or copy it to the clipboard.

**Remove from history** and **Clear history** keep your files. **Move to trash** does not, so it asks first.

## Setting a shortcut

On X11, macOS and Windows, set **Capture history (global)** in **Configuration → Shortcuts**. It works while Flameshot runs in the background. It needs <kbd>Ctrl</kbd>, <kbd>Alt</kbd> or <kbd>Meta</kbd>, or a key like <kbd>F9</kbd> or <kbd>Print</kbd>, because it is taken from all other applications.

Wayland does not let applications listen for shortcuts. Add a shortcut that runs `flameshot history` to the settings of your desktop instead.

## What is in it

- Only captures that are saved to a file. If you copy screenshots and want them in the history, turn on **Save image after copy**.
- When the history is used for the first time, it adds the images and videos that are already in your folders for screenshots and videos. Files of other programs in these folders are added too.
- Files that you moved or deleted are not shown.
- The application and the title of the window are only known for new captures on X11.

The history stays on your computer, in `~/.local/share/flameshot/captures.jsonl` on Linux. Turn it off with **Configuration → General → Keep a history of captures**. That keeps the existing entries, use **Clear history** to remove them.
