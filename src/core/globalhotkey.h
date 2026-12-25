// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#pragma once

#include <QAbstractNativeEventFilter>
#include <QKeySequence>
#include <QObject>

class QHotkey;

// A shortcut that works while other applications have the focus
class GlobalHotkey
  : public QObject
  , public QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    explicit GlobalHotkey(QObject* parent = nullptr);
    ~GlobalHotkey() override;

    // Wayland does not let applications listen for shortcuts
    static bool isSupported();

    // False for keys that are needed for typing and moving around, they would
    // stop working in all applications
    static bool isAllowed(const QKeySequence& shortcut);

    // Replaces the previous shortcut, an empty one only removes it. Returns
    // false if another application uses it or if the key is not supported.
    bool setShortcut(const QKeySequence& shortcut);

    bool nativeEventFilter(const QByteArray& eventType,
                           void* message,
                           qintptr* result) override;

signals:
    void activated();

private:
    void release();
    void onKeyboardChanged();

    QHotkey* m_hotkey = nullptr; // on macOS and Windows
    // On X11
    uint8_t m_keycode = 0;
    uint16_t m_modifiers = 0;
    uint8_t m_keyboardEvent = 0; // event type of the keyboard extension
    bool m_changePending = false;
    QKeySequence m_shortcut;
};
