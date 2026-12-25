// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "globalhotkey.h"

#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
#include "qhotkey.h"
#elif defined(ENABLE_RECORDING) // xcb is available
#include "utils/desktopinfo.h"

#include <QDebug>
#include <QGuiApplication>
#include <QHash>
#include <QTimer>
#include <cstdlib>
#include <memory>
#include <xcb/xcb.h>
#define X11_HOTKEY
#endif

#ifdef X11_HOTKEY
namespace {
constexpr uint16_t USED_MODIFIERS =
  XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1 | XCB_MOD_MASK_4;
constexpr int KEYBOARD_DELAY_MS = 100;
// The shortcut works with Caps Lock and Num Lock as well
constexpr uint16_t LOCKS[] = { 0,
                               XCB_MOD_MASK_LOCK,
                               XCB_MOD_MASK_2,
                               XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2 };

template<typename T>
using Reply = std::unique_ptr<T, decltype(&std::free)>;

xcb_connection_t* x11Connection()
{
    auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 != nullptr ? x11->connection() : nullptr;
}

xcb_window_t rootWindow(xcb_connection_t* connection)
{
    return xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root;
}

// Returns 0 if the key is not supported. The values are from keysymdef.h.
xcb_keysym_t toKeysym(Qt::Key key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return key - Qt::Key_A + 'a';
    }
    if (key >= Qt::Key_Space && key <= Qt::Key_ydiaeresis) {
        return key; // Latin-1
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35) {
        return key - Qt::Key_F1 + 0xffbe;
    }
    static const QHash<int, xcb_keysym_t> others{
        { Qt::Key_Backspace, 0xff08 }, { Qt::Key_Tab, 0xff09 },
        { Qt::Key_Return, 0xff0d },    { Qt::Key_Enter, 0xff8d },
        { Qt::Key_Pause, 0xff13 },     { Qt::Key_ScrollLock, 0xff14 },
        { Qt::Key_Home, 0xff50 },      { Qt::Key_Left, 0xff51 },
        { Qt::Key_Up, 0xff52 },        { Qt::Key_Right, 0xff53 },
        { Qt::Key_Down, 0xff54 },      { Qt::Key_PageUp, 0xff55 },
        { Qt::Key_PageDown, 0xff56 },  { Qt::Key_End, 0xff57 },
        { Qt::Key_Print, 0xff61 },     { Qt::Key_SysReq, 0xff61 },
        { Qt::Key_Insert, 0xff63 },    { Qt::Key_Menu, 0xff67 },
        { Qt::Key_Delete, 0xffff },
    };
    return others.value(key, 0);
}

uint16_t toModifiers(Qt::KeyboardModifiers modifiers)
{
    uint16_t result = 0;
    if (modifiers & Qt::ShiftModifier) {
        result |= XCB_MOD_MASK_SHIFT;
    }
    if (modifiers & Qt::ControlModifier) {
        result |= XCB_MOD_MASK_CONTROL;
    }
    if (modifiers & Qt::AltModifier) {
        result |= XCB_MOD_MASK_1;
    }
    if (modifiers & Qt::MetaModifier) {
        result |= XCB_MOD_MASK_4;
    }
    return result;
}

// Returns 0 if no key of the keyboard has this symbol
xcb_keycode_t toKeycode(xcb_connection_t* connection, xcb_keysym_t keysym)
{
    const auto* setup = xcb_get_setup(connection);
    const int count = setup->max_keycode - setup->min_keycode + 1;
    const Reply<xcb_get_keyboard_mapping_reply_t> mapping(
      xcb_get_keyboard_mapping_reply(
        connection,
        xcb_get_keyboard_mapping(connection, setup->min_keycode, count),
        nullptr),
      &std::free);
    if (!mapping) {
        return 0;
    }
    const auto* keysyms = xcb_get_keyboard_mapping_keysyms(mapping.get());
    const int columns = mapping->keysyms_per_keycode;
    // Prefer the key that needs no Shift for the symbol
    for (int column = 0; column < columns; ++column) {
        for (int i = 0; i < count; ++i) {
            if (keysyms[i * columns + column] == keysym) {
                return setup->min_keycode + i;
            }
        }
    }
    return 0;
}
}
#endif

GlobalHotkey::GlobalHotkey(QObject* parent)
  : QObject(parent)
{}

GlobalHotkey::~GlobalHotkey()
{
    release();
}

bool GlobalHotkey::isSupported()
{
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    return true;
#elif defined(X11_HOTKEY)
    return x11Connection() != nullptr && !DesktopInfo().waylandDetected();
#else
    return false;
#endif
}

bool GlobalHotkey::isAllowed(const QKeySequence& shortcut)
{
    const auto key = shortcut[0].key();
    const bool rarelyNeeded = (key >= Qt::Key_F1 && key <= Qt::Key_F35) ||
                              key == Qt::Key_Print || key == Qt::Key_SysReq ||
                              key == Qt::Key_Pause ||
                              key == Qt::Key_ScrollLock || key == Qt::Key_Menu;
    return rarelyNeeded ||
           (shortcut[0].keyboardModifiers() &
            (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
}

bool GlobalHotkey::setShortcut(const QKeySequence& shortcut)
{
    release();
    if (shortcut.isEmpty()) {
        return true;
    }
    if (!isAllowed(shortcut)) {
        return false;
    }
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    m_hotkey = new QHotkey(shortcut, true, this);
    connect(m_hotkey, &QHotkey::activated, this, &GlobalHotkey::activated);
    return m_hotkey->isRegistered();
#elif defined(X11_HOTKEY)
    if (!isSupported()) {
        return false;
    }
    auto* connection = x11Connection();
    const auto keysym = toKeysym(shortcut[0].key());
    const auto keycode = keysym != 0 ? toKeycode(connection, keysym) : 0;
    if (keycode == 0) {
        return false;
    }
    m_shortcut = shortcut;
    m_keycode = keycode;
    if (m_keyboardEvent == 0) {
        const QByteArray name("XKEYBOARD");
        const Reply<xcb_query_extension_reply_t> extension(
          xcb_query_extension_reply(
            connection,
            xcb_query_extension(connection, name.size(), name.constData()),
            nullptr),
          &std::free);
        m_keyboardEvent = extension ? extension->first_event : 0;
    }
    m_modifiers = toModifiers(shortcut[0].keyboardModifiers());
    for (const auto lock : LOCKS) {
        const Reply<xcb_generic_error_t> error(
          xcb_request_check(connection,
                            xcb_grab_key_checked(connection,
                                                 true,
                                                 rootWindow(connection),
                                                 m_modifiers | lock,
                                                 m_keycode,
                                                 XCB_GRAB_MODE_ASYNC,
                                                 XCB_GRAB_MODE_ASYNC)),
          &std::free);
        if (error) {
            release();
            return false;
        }
    }
    qApp->installNativeEventFilter(this);
    return true;
#else
    return false;
#endif
}

void GlobalHotkey::release()
{
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    delete m_hotkey;
    m_hotkey = nullptr;
#elif defined(X11_HOTKEY)
    if (m_keycode == 0 || qGuiApp == nullptr) {
        return;
    }
    qApp->removeNativeEventFilter(this);
    if (auto* connection = x11Connection()) {
        for (const auto lock : LOCKS) {
            xcb_ungrab_key(connection,
                           m_keycode,
                           rootWindow(connection),
                           m_modifiers | lock);
        }
        xcb_flush(connection);
    }
    m_keycode = 0;
#endif
}

// The symbol of the shortcut may be on another key now
void GlobalHotkey::onKeyboardChanged()
{
    m_changePending = false;
#ifdef X11_HOTKEY
    auto* connection = x11Connection();
    if (m_keycode == 0 || connection == nullptr) {
        return;
    }
    const auto keycode = toKeycode(connection, toKeysym(m_shortcut[0].key()));
    // Keep the old key if the new layout does not have the symbol
    if (keycode != 0 && keycode != m_keycode) {
        if (!setShortcut(QKeySequence(m_shortcut))) {
            qWarning() << "Unable to use the shortcut" << m_shortcut
                       << "with the new keyboard layout";
        }
    }
#endif
}

bool GlobalHotkey::nativeEventFilter(const QByteArray& eventType,
                                     void* message,
                                     qintptr* result)
{
    Q_UNUSED(result)
#ifdef X11_HOTKEY
    if (eventType != "xcb_generic_event_t") {
        return false;
    }
    const auto* event = static_cast<xcb_generic_event_t*>(message);
    const uint8_t type = event->response_type & ~0x80;
    // Qt asks for these. The kind is in the second byte: 0 is a new keyboard,
    // 1 is a new meaning of the keys.
    if (type == XCB_MAPPING_NOTIFY ||
        (m_keyboardEvent != 0 && type == m_keyboardEvent && event->pad0 <= 1)) {
        if (!m_changePending) {
            // There are several events for each change
            m_changePending = true;
            QTimer::singleShot(
              KEYBOARD_DELAY_MS, this, &GlobalHotkey::onKeyboardChanged);
        }
    } else if (type == XCB_KEY_PRESS) {
        const auto* key = reinterpret_cast<const xcb_key_press_event_t*>(event);
        if (key->event == key->root && key->detail == m_keycode &&
            (key->state & USED_MODIFIERS) == m_modifiers) {
            // Let Qt see the event first. It needs the time of it to give the
            // focus to a window.
            QMetaObject::invokeMethod(
              this, &GlobalHotkey::activated, Qt::QueuedConnection);
        }
    }
#else
    Q_UNUSED(eventType)
    Q_UNUSED(message)
#endif
    return false;
}
