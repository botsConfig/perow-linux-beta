#pragma once
// A tab's web view that is shown outside the tab area for a while (preview card, corner box). It stays the view of its tab.
// The holder calls put_back before it destroys `box`, and its `on_back` only takes its own widgets down: it neither
// closes nor selects a tab, because put_back is called in the middle of doing just that.
#include "gtk_webkit_abi.hpp"

#include <functional>
#include <map>
#include <utility>

namespace horeyeus::held_view {
inline std::map<WebKitWebView*, std::function<void()>>& holders() {
    static std::map<WebKitWebView*, std::function<void()>> held;
    return held;
}
inline bool is_held(WebKitWebView* view) { return holders().count(view) != 0; }
// A view destroyed while it is held (the window closes) leaves no entry behind; there is nothing to put back.
inline void forget_destroyed(GtkWidget* w, gpointer) { holders().erase(reinterpret_cast<WebKitWebView*>(w)); }
// From the notebook into `box`. False when the view is not in the notebook (split screen) or already held.
inline bool take(WebKitWebView* view, GtkWidget* notebook, GtkWidget* box, std::function<void()> on_back) {
    GtkWidget* w = reinterpret_cast<GtkWidget*>(view);
    const gint page = view ? gtk_notebook_page_num(reinterpret_cast<GtkNotebook*>(notebook), w) : -1;
    if (page < 0 || is_held(view)) return false;
    if (!g_object_get_data(w, "held-view-watched")) {
        g_object_set_data(w, "held-view-watched", w);
        horeyeus_signal_connect(w, "destroy", reinterpret_cast<GCallback>(forget_destroyed), nullptr);
    }
    g_object_ref(w);
    gtk_notebook_remove_page(reinterpret_cast<GtkNotebook*>(notebook), page);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), w, 1, 1, 0);
    g_object_unref(w);
    gtk_widget_show(w);
    holders()[view] = [w, notebook, box, done = std::move(on_back)]() {
        if (gtk_widget_get_parent(w) == box) {
            g_object_ref(w);
            gtk_container_remove(reinterpret_cast<GtkContainer*>(box), w);
            gtk_notebook_append_page(reinterpret_cast<GtkNotebook*>(notebook), w, nullptr);
            g_object_unref(w);
            gtk_widget_show(w);
        }
        if (done) done();
    };
    return true;
}
// Back into the notebook. Nothing happens when the view is not held.
inline void put_back(WebKitWebView* view) {
    const auto it = holders().find(view);
    if (it == holders().end()) return;
    const std::function<void()> back = std::move(it->second);
    holders().erase(it);
    back();
}
}  // namespace horeyeus::held_view
