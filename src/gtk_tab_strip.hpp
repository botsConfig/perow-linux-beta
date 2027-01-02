#pragma once
// The Linux tab strip: which tab is pointed at, where "+" and the tab search stand beside the scrolled tabs, and
// keeping the active tab in view. The look is in gtk_theme_css.hpp. Written by roman a. s. arco.

#include "gtk_webkit_abi.hpp"

#include <algorithm>
#include <vector>

namespace horeyeus::gtk_tab_strip {

// ==================== POINTED AT ====================
// A box has no window of its own, so GTK 3 gives it no :hover. The strip stands in an event box, and every tab whose
// allocation holds the pointer gets the class "tab-hover". The buttons inside a tab take the crossing events, so they
// report too (watch()): going from the title to the sound or close button does not end it.
inline bool holds_pointer(GtkWidget* w) {
    if (!w || !gtk_widget_get_visible(w) || !gtk_widget_get_mapped(w)) return false;
    gint x = -1, y = -1;
    gtk_widget_get_pointer(w, &x, &y);
    return x >= 0 && y >= 0 && x < gtk_widget_get_allocated_width(w) && y < gtk_widget_get_allocated_height(w);
}

inline void sync_hover(GtkWidget* hit) {
    if (!hit) return;
    auto* strip = static_cast<GtkWidget*>(g_object_get_data(hit, "pw-strip"));
    auto* view = static_cast<GtkWidget*>(g_object_get_data(hit, "pw-view"));
    if (!strip || !view) return;
    const bool in_view = holds_pointer(view);  // a tab scrolled out of sight is not pointed at
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(strip));
    for (GList* k = kids; k; k = k->next) {
        auto* box = static_cast<GtkWidget*>(k->data);
        GtkStyleContext* sc = gtk_widget_get_style_context(box);
        if (in_view && holds_pointer(box)) gtk_style_context_add_class(sc, "tab-hover");
        else gtk_style_context_remove_class(sc, "tab-hover");
    }
    g_list_free(kids);
}

inline gboolean on_pointer(GtkWidget*, GdkEvent*, gpointer hit) {
    sync_hover(static_cast<GtkWidget*>(hit));
    return 0;
}

// A button inside a tab; `hit` is what wrap() gave.
inline void watch(GtkWidget* button, GtkWidget* hit) {
    gtk_widget_add_events(button, GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    for (const char* ev : {"enter-notify-event", "leave-notify-event"})
        g_signal_connect_data(button, ev, reinterpret_cast<GCallback>(on_pointer), hit, nullptr, 0);
}

// Gives the widget that stands in the row in place of `strip`. `view` is the scrolled window around it.
inline GtkWidget* wrap(GtkWidget* strip, GtkWidget* view) {
    GtkWidget* hit = gtk_event_box_new();
    gtk_event_box_set_visible_window(hit, 0);
    g_object_set_data(hit, "pw-strip", strip);
    g_object_set_data(hit, "pw-view", view);
    gtk_container_add(reinterpret_cast<GtkContainer*>(hit), strip);
    constexpr gint kPointerMotion = 1 << 2;  // GDK_POINTER_MOTION_MASK
    gtk_widget_add_events(hit, kPointerMotion | GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    for (const char* ev : {"motion-notify-event", "enter-notify-event", "leave-notify-event"})
        g_signal_connect_data(hit, ev, reinterpret_cast<GCallback>(on_pointer), hit, nullptr, 0);
    return hit;
}

// ==================== "+" AND THE TAB SEARCH ====================
// They stand in the bar after the scrolled tabs (with "start", "+" before them): right of them in a strip across, under
// them at the side. So they never scroll away.
// A "+" that belongs to the toolbar is moved by the caller.
inline void place_buttons(GtkWidget* bar, GtkWidget* view, GtkWidget* plus, GtkWidget* search,
                          bool side, bool plus_first, bool plus_in_toolbar) {
    const auto move = [](GtkWidget* w, GtkWidget* box, guint padding) {
        g_object_ref(w);
        if (GtkWidget* parent = gtk_widget_get_parent(w)) gtk_container_remove(reinterpret_cast<GtkContainer*>(parent), w);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), w, 0, 0, padding);
        g_object_unref(w);
    };
    const auto index_of = [](GtkWidget* box, GtkWidget* w) {
        GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(box));
        int at = 0, found = 0;
        for (GList* k = kids; k; k = k->next, ++at)
            if (k->data == w) found = at;
        g_list_free(kids);
        return found;
    };
    gtk_box_set_child_packing(reinterpret_cast<GtkBox*>(bar), view, side ? 1 : 0, side ? 1 : 0, 0, 0 /* GTK_PACK_START */);
    GtkWidget* box = bar;
    auto* b = reinterpret_cast<GtkBox*>(box);
    if (!plus_in_toolbar) move(plus, box, 0);
    if (search) move(search, box, 2);
    // Right after the tabs; moving one child shifts the others, so each place is read again.
    const auto after = [&](GtkWidget* w, GtkWidget* prev) {
        const int w_at = index_of(box, w), prev_at = index_of(box, prev);
        gtk_box_reorder_child(b, w, w_at < prev_at ? prev_at : prev_at + 1);
    };
    GtkWidget* prev = view;
    if (!plus_in_toolbar) {
        if (plus_first) {
            const int p = index_of(box, plus), v = index_of(box, view);
            gtk_box_reorder_child(b, plus, p < v ? v - 1 : v);
        } else {
            after(plus, view);
            prev = plus;
        }
    }
    if (search) after(search, prev);
}

// The widths of everything in the bar but the tabs, for chrome::strip_tab_room().
inline std::vector<int> other_widths(GtkWidget* bar, GtkWidget* view) {
    std::vector<int> widths;
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(bar));
    for (GList* k = kids; k; k = k->next) {
        auto* w = static_cast<GtkWidget*>(k->data);
        if (w == view || !gtk_widget_get_visible(w)) continue;
        gint min_w = 0, nat_w = 0;
        gtk_widget_get_preferred_width(w, &min_w, &nat_w);
        widths.push_back(nat_w);
    }
    g_list_free(kids);
    return widths;
}

// ==================== THE WHEEL ====================
// A wheel over a strip across moves the tabs sideways. `view` is the scrolled window.
inline bool scroll_sideways(GtkWidget* view, GdkEvent* ev) {
    double dx = 0, dy = 0;
    if (!gdk_event_get_scroll_deltas(ev, &dx, &dy)) {
        guint dir = 4;  // up 0, down 1, left 2, right 3
        if (!gdk_event_get_scroll_direction(ev, &dir) || dir > 3) return false;
        dx = dir == 0 || dir == 2 ? -1 : 1;
        dy = 0;
    }
    GtkAdjustment* adj = gtk_scrolled_window_get_hadjustment(reinterpret_cast<GtkScrolledWindow*>(view));
    gtk_adjustment_set_value(adj, gtk_adjustment_get_value(adj) + (dx + dy) * 60);  // GTK keeps it inside the ends
    return true;
}

// `view` takes the wheel over the tabs; `window` takes it over the rest of `bar` (a box has no events of its own).
inline void wheel(GtkWidget* window, GtkWidget* bar, GtkWidget* view) {
    static GtkWidget* strip_bar = nullptr;  // one strip per process
    strip_bar = bar;
    constexpr gint kScroll = (1 << 21) | (1 << 23);  // GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK
    const auto handler = +[](GtkWidget*, GdkEvent* ev, gpointer v) -> gboolean {
        auto* view = static_cast<GtkWidget*>(v);
        const bool across = gtk_orientable_get_orientation(reinterpret_cast<GtkOrientable*>(strip_bar)) == GTK_ORIENTATION_HORIZONTAL;
        return across && holds_pointer(strip_bar) && scroll_sideways(view, ev) ? 1 : 0;
    };
    for (GtkWidget* w : {window, view}) {
        gtk_widget_add_events(w, kScroll);
        g_signal_connect_data(w, "scroll-event", reinterpret_cast<GCallback>(handler), view, nullptr, 0);
    }
}

// ==================== THE ACTIVE TAB STAYS IN VIEW ====================
// Scrolls only when the tab, its place, its size or the view changed since last time, so a strip scrolled by hand
// stays where it was put.
inline void show_active(GtkWidget* view, GtkWidget* row, GtkWidget* box, bool side) {
    struct Seen { GtkWidget* box = nullptr; int at = 0, size = 0, page = 0; };
    static Seen seen;  // one strip per process
    if (!view || !row || !box || !gtk_widget_get_visible(box)) return;
    gint x = 0, y = 0;
    if (!gtk_widget_translate_coordinates(box, row, 0, 0, &x, &y)) return;
    auto* sw = reinterpret_cast<GtkScrolledWindow*>(view);
    GtkAdjustment* adj = side ? gtk_scrolled_window_get_vadjustment(sw) : gtk_scrolled_window_get_hadjustment(sw);
    const Seen now{box, side ? y : x, side ? gtk_widget_get_allocated_height(box) : gtk_widget_get_allocated_width(box),
                   static_cast<int>(gtk_adjustment_get_page_size(adj))};
    if (now.size <= 1 || now.page <= 1) return;  // not laid out yet
    if (now.box == seen.box && now.at == seen.at && now.size == seen.size && now.page == seen.page) return;
    // The adjustment may not have caught up with a row that just grew: try again at the next layout.
    if (now.at + now.size > gtk_adjustment_get_upper(adj)) return;
    seen = now;
    const double value = gtk_adjustment_get_value(adj);
    const double wanted = std::max<double>(std::min<double>(value, now.at), now.at + now.size - now.page);
    if (wanted != value) gtk_adjustment_set_value(adj, wanted);
}

}  // namespace horeyeus::gtk_tab_strip
