#pragma once
// The held right-button press of a mouse gesture. Included by browser_ui.cpp only.

#include "browser_ui.hpp"
#include "gtk_webkit_abi.hpp"
#include "ui_fix.hpp"

#include <functional>

namespace horeyeus {

struct GestureState {
    BrowserApp* app = nullptr;
    BrowserTab* tab = nullptr;
    WebKitWebView* view = nullptr;
    ui_fix::GestureTracker tracker;
    GdkEvent* saved = nullptr;  // copy of the held right-button press
    bool bypass = false;        // one-shot: the replay of the saved press goes through our own handler
    std::function<bool()> view_ok;  // app alive, tab still there and still showing this view (set where BrowserApp is private-accessible)
    guint timer = 0;
    ~GestureState() {
        if (timer) g_source_remove(timer);
        if (saved) gdk_event_free(saved);
    }
};
inline void gesture_stop_timer(GestureState* g) { if (g->timer) { g_source_remove(g->timer); g->timer = 0; } }
// Forget the held press without replaying it (the tab or the app is going away, or the grab was taken from us).
inline void gesture_drop(GestureState* g) {
    gesture_stop_timer(g);
    if (g->saved) { gdk_event_free(g->saved); g->saved = nullptr; }
    g->tracker.reset();
}
// Let the held press through to the page, so its normal context menu opens.
inline void gesture_replay(GestureState* g) {
    gesture_stop_timer(g);
    GdkEvent* ev = g->saved;
    g->saved = nullptr;
    g->tracker.reset();
    if (!ev) return;
    if (g->view_ok && g->view_ok()) {
        g->bypass = true;
        gtk_widget_event(reinterpret_cast<GtkWidget*>(g->view), ev);
        g->bypass = false;
    }
    gdk_event_free(ev);
}
inline bool gesture_view_ok(GestureState* g) { return g->view_ok && g->view_ok(); }

}  // namespace horeyeus
