// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "capturesource.h"

#ifdef ENABLE_RECORDING // xcb is available
#include "utils/desktopinfo.h"

#include <QGuiApplication>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <xcb/xcb.h>
#endif

namespace {
QList<SourceWindow> g_windows; // topmost first
CaptureSource g_current;

#ifdef ENABLE_RECORDING
constexpr uint32_t ALL_WORKSPACES = 0xFFFFFFFF;
constexpr uint32_t MAX_PROPERTY_LENGTH = 65536; // in 32 bit units

template<typename T>
using Reply = std::unique_ptr<T, decltype(&std::free)>;

class X11Windows
{
public:
    explicit X11Windows(xcb_connection_t* connection)
      : m_connection(connection)
      , m_root(xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root)
    {}

    QList<SourceWindow> topmostFirst() const
    {
        const auto active = numbers(m_root, "_NET_ACTIVE_WINDOW").value(0);
        const auto workspace = numbers(m_root, "_NET_CURRENT_DESKTOP");
        const auto hidden = atom("_NET_WM_STATE_HIDDEN");
        const auto desktop = atom("_NET_WM_WINDOW_TYPE_DESKTOP");
        const auto dock = atom("_NET_WM_WINDOW_TYPE_DOCK");

        auto windows = numbers(m_root, "_NET_CLIENT_LIST_STACKING");
        std::reverse(windows.begin(), windows.end());
        QList<SourceWindow> result;
        for (const auto window : windows) {
            const auto type = numbers(window, "_NET_WM_WINDOW_TYPE");
            const auto on = numbers(window, "_NET_WM_DESKTOP");
            const bool otherWorkspace = !on.isEmpty() && !workspace.isEmpty() &&
                                        on[0] != ALL_WORKSPACES &&
                                        on[0] != workspace[0];
            if (otherWorkspace || type.contains(desktop) ||
                type.contains(dock) ||
                numbers(window, "_NET_WM_STATE").contains(hidden)) {
                continue;
            }
            SourceWindow source;
            source.app = appName(window);
            if (source.app.compare("flameshot", Qt::CaseInsensitive) == 0) {
                continue;
            }
            source.geometry = geometry(window);
            source.title = QString::fromUtf8(property(window, "_NET_WM_NAME"));
            if (source.title.isEmpty()) {
                source.title =
                  QString::fromLocal8Bit(property(window, "WM_NAME"));
            }
            source.active = window == active;
            result << source;
        }
        return result;
    }

private:
    xcb_atom_t atom(const QByteArray& name) const
    {
        const Reply<xcb_intern_atom_reply_t> reply(
          xcb_intern_atom_reply(
            m_connection,
            xcb_intern_atom(m_connection, true, name.size(), name.constData()),
            nullptr),
          &std::free);
        return reply ? reply->atom : XCB_ATOM_NONE;
    }

    QByteArray property(xcb_window_t window, const QByteArray& name) const
    {
        const auto property = atom(name);
        if (property == XCB_ATOM_NONE) {
            return {};
        }
        const Reply<xcb_get_property_reply_t> reply(
          xcb_get_property_reply(m_connection,
                                 xcb_get_property(m_connection,
                                                  false,
                                                  window,
                                                  property,
                                                  XCB_GET_PROPERTY_TYPE_ANY,
                                                  0,
                                                  MAX_PROPERTY_LENGTH),
                                 nullptr),
          &std::free);
        if (!reply) {
            return {}; // the window may be gone
        }
        return { static_cast<const char*>(xcb_get_property_value(reply.get())),
                 xcb_get_property_value_length(reply.get()) };
    }

    QList<uint32_t> numbers(xcb_window_t window, const QByteArray& name) const
    {
        const QByteArray data = property(window, name);
        QList<uint32_t> result(data.size() / sizeof(uint32_t));
        std::copy_n(data.constData(),
                    result.size() * sizeof(uint32_t),
                    reinterpret_cast<char*>(result.data()));
        return result;
    }

    QString appName(xcb_window_t window) const
    {
        // Two strings: the instance and the class
        const auto parts = property(window, "WM_CLASS").split('\0');
        return QString::fromLocal8Bit(
          parts.value(1).isEmpty() ? parts.value(0) : parts.value(1));
    }

    QRect geometry(xcb_window_t window) const
    {
        const Reply<xcb_get_geometry_reply_t> size(
          xcb_get_geometry_reply(
            m_connection, xcb_get_geometry(m_connection, window), nullptr),
          &std::free);
        const Reply<xcb_translate_coordinates_reply_t> position(
          xcb_translate_coordinates_reply(
            m_connection,
            xcb_translate_coordinates(m_connection, window, m_root, 0, 0),
            nullptr),
          &std::free);
        if (!size || !position) {
            return {};
        }
        const QRect rect(
          position->dst_x, position->dst_y, size->width, size->height);
        // GTK draws the shadow inside of its windows
        const auto shadow = numbers(window, "_GTK_FRAME_EXTENTS");
        return shadow.size() == 4 ? rect.adjusted(int(shadow[0]),
                                                  int(shadow[2]),
                                                  -int(shadow[1]),
                                                  -int(shadow[3]))
                                  : rect;
    }

    xcb_connection_t* m_connection;
    xcb_window_t m_root;
};
#endif

QList<SourceWindow> visibleWindows()
{
#ifdef ENABLE_RECORDING
    // XWayland only knows some of the windows
    auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (x11 != nullptr && !DesktopInfo().waylandDetected()) {
        return X11Windows(x11->connection()).topmostFirst();
    }
#endif
    return {};
}
}

void CaptureSources::snapshot()
{
    g_current = {};
    g_windows = visibleWindows();
}

void CaptureSources::select(const QRect& physical)
{
    if (!physical.isEmpty()) {
        g_current = pick(g_windows, physical);
        return;
    }
    g_current = {};
    for (const auto& window : g_windows) {
        if (window.active) {
            g_current = { window.app, window.title };
        }
    }
}

CaptureSource CaptureSources::current()
{
    return g_current;
}
