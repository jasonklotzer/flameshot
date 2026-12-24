# Recording a video

Flameshot can record a video of the selection. The drawing tools keep working while it records, and what you draw becomes part of the video.

GNOME Shell does the recording, so this needs a GNOME session on X11. The button is not shown on Wayland and on other desktops.

## Usage

1. Open the capture mode (`flameshot gui`) and select an area.
2. Click **Record Video** or press <kbd>V</kbd>. If the button is missing, turn it on in **Configuration → Interface**. The key works either way.
3. A red border marks the recorded area. The border and the toolbar next to it are not in the video, the mouse pointer is.
4. Click **Stop and save**, or run `flameshot gui` again, for example with your usual screenshot shortcut. The MP4 file is saved in `~/Videos/Screencasts`, and a notification shows its name. You can choose another folder in **Configuration → General → Video Save Path**.

## Drawing

- Clicks and keys go to your applications while no tool is active. Pick a tool to draw, and pick it again or press <kbd>Esc</kbd> to get back to the applications.
- While a tool is active, the shortcuts of the other tools, undo and redo work as in the capture mode, and the mouse wheel changes the thickness.
- Undo removes a drawing from that moment on. The seconds before keep it. **Restart** throws the recording away and begins again, with only the drawings made before the recording started.
- Drawings made before the recording started stay on the video. Pixelated areas become solid black, inverted areas are left out.

## Recording the whole screen

There is no room for the toolbar if the selection leaves no space around it. Use the menu of the red tray icon instead. While a tool is active, your drawing covers the tray icon too, so press <kbd>Esc</kbd> before you open the menu again. The menu has no colors, so choose the color before you start.

## Limits

- No sound, and no pause.
- A finished video cannot be edited.
- GNOME rounds the width and the height down to an even number, and the selection must be at least 16 × 16 pixels.
- If H.264 does not work on your system, GNOME saves a WebM file instead.
