#pragma once
// Window size and place across restarts: the GTK glue over window_state.hpp. Included by browser_ui.cpp only.

#include "app_alive.hpp"
#include "config.hpp"
#include "gtk_webkit_abi.hpp"
#include "window_state.hpp"

#include <string>

namespace horeyeus {

// Window geometry that survives a restart (window_state.hpp holds the logic; this is the GTK glue). One window per
// process, so the state lives in a file-local struct. Positions are only restored on X11: Wayland clients cannot place
// their own window, so there only the size and the maximized state come back.
struct WinGeom {
    window_state::WindowState normal{0, 0, 1360, 860, false};  // last size and place while neither maximized nor fullscreen
    bool fullscreen = false;
    guint timer = 0;
    GtkWidget* window = nullptr;
};
inline WinGeom& win_geom() {
    static WinGeom g;
    return g;
}
// The display type the toolkit uses. The class says it for sure; the display's name is only the socket name, which can be anything.
inline std::string gdk_display_type() {
    GdkDisplay* d = gdk_display_get_default();
    const char* n = d ? g_type_name_from_instance(d) : nullptr;
    const std::string type = n ? n : "";
    return type == "GdkWaylandDisplay" ? "Wayland" : type == "GdkX11Display" ? "X11" : "";
}
inline bool win_is_wayland() { return gdk_display_type() == "Wayland"; }
inline window_state::Rect win_monitor_area(int px, int py) {
    window_state::Rect r;
    GdkScreen* sc = gdk_screen_get_default();
    if (!sc) return r;
    GtkAllocation a{0, 0, 0, 0};
    gdk_screen_get_monitor_workarea(sc, gdk_screen_get_monitor_at_point(sc, px, py), &a);
    r.x = a.x; r.y = a.y; r.w = a.width; r.h = a.height;
    return r;
}
// Reads the saved state, fits it to the monitor and applies it to the not yet shown window.
inline void win_restore(GtkWidget* window) {
    WinGeom& g = win_geom();
    g.window = window;
    const auto saved = window_state::load(UserConfig::data_root_dir());
    if (!saved) return;
    const bool wayland = win_is_wayland();
    const window_state::Rect mon = win_monitor_area(wayland ? 0 : saved->x + saved->w / 2, wayland ? 0 : saved->y + saved->h / 2);
    window_state::WindowState st = window_state::clamp_to_monitor(*saved, mon);
    g.normal = st;
    g.normal.maximized = false;
    gtk_window_set_default_size(reinterpret_cast<GtkWindow*>(window), st.w, st.h);
    if (!wayland) gtk_window_move(reinterpret_cast<GtkWindow*>(window), st.x, st.y);
    if (saved->maximized) gtk_window_maximize(reinterpret_cast<GtkWindow*>(window));
}
// Writes the current geometry (the last normal size while maximized, so un-maximizing gives a sensible window).
inline void win_save_now() {
    WinGeom& g = win_geom();
    if (!g.window) return;
    GtkWindow* w = reinterpret_cast<GtkWindow*>(g.window);
    const bool maximized = gtk_window_is_maximized(w) != 0;
    if (!maximized && !g.fullscreen) {
        int width = 0, height = 0, x = g.normal.x, y = g.normal.y;
        gtk_window_get_size(w, &width, &height);
        if (!win_is_wayland()) gtk_window_get_position(w, &x, &y);
        if (window_state::valid_size(width, height)) g.normal = {x, y, width, height, false};
    }
    window_state::WindowState out = g.normal;
    out.maximized = maximized;
    window_state::save(UserConfig::data_root_dir(), out);
}
// Debounce: every size/place/state change restarts a short timer, the file is written once things settle.
inline void win_schedule_save() {
    WinGeom& g = win_geom();
    if (g.timer) g_source_remove(g.timer);
    g.timer = g_timeout_add(800, +[](gpointer) -> gboolean {
        win_geom().timer = 0;
        if (app_alive_flag() && app_alive_flag()->load()) win_save_now();
        return 0;
    }, nullptr);
}

}  // namespace horeyeus
