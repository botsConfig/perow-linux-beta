#pragma once
// The card of the link preview, GTK side (by roman a. s. arco). Included by browser_ui.cpp only. Rules: peek.hpp.
//
// A hidden child over the page area: the dimmed rim, on it the card with its line and a box that holds the tab's own web
// view (held_view). The card never closes or selects a tab itself: it asks the host, and held_view::put_back takes it down.

#include "gtk_icons.hpp"
#include "gtk_page_question.hpp"
#include "gtk_peek_api.hpp"
#include "ui_i18n.hpp"

#include <utility>
#include <dlfcn.h>

extern "C" {
GdkEvent* gtk_get_current_event(void);
}

namespace horeyeus::gtk_peek {
namespace detail {

struct Card {
    GtkWidget *overlay = nullptr, *notebook = nullptr, *dim = nullptr, *grip = nullptr, *card = nullptr, *line = nullptr;
    GtkWidget *icon = nullptr, *badge = nullptr, *texts = nullptr, *title = nullptr, *address = nullptr, *as_tab = nullptr, *body = nullptr;
    WebKitWebView* view = nullptr;
    Host host;
    std::string full_address, only_host, on_label;  // the second line: wanted, its host, and what stands there
    gulong enter_full = 0, leave_full = 0, committed = 0, tabbed_in = 0;
    bool full = false, shown = false;  // shown: a page was committed in the card
    int side = -1, edge = -1;
};

inline Card g_card;

inline void ellipsize(GtkWidget* label, bool at_start) {
    gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(label), at_start ? 1 : 3);  // PANGO_ELLIPSIZE_START, _END
}

inline void set_text(GtkWidget* label, const std::string& text) { gtk_label_set_text(reinterpret_cast<GtkLabel*>(label), text.c_str()); }

inline int text_width(GtkWidget* label, const std::string& text) {
    static const auto make = reinterpret_cast<gpointer (*)(GtkWidget*, const gchar*)>(dlsym(RTLD_DEFAULT, "gtk_widget_create_pango_layout"));
    static const auto measure = reinterpret_cast<void (*)(gpointer, int*, int*)>(dlsym(RTLD_DEFAULT, "pango_layout_get_pixel_size"));
    if (!make || !measure) return 0;
    gpointer layout = make(label, text.c_str());
    int width = 0;
    measure(layout, &width, nullptr);
    g_object_unref(layout);
    return width;
}

// The address is cut at its end; a host too long for the line stands alone, cut at its start.
inline void fit_address() {
    if (!g_card.address) return;
    const int room = gtk_widget_get_allocated_width(g_card.texts);
    const bool host_only = room > 1 && !g_card.only_host.empty() && text_width(g_card.address, g_card.only_host) > room;
    const std::string& text = host_only ? g_card.only_host : g_card.full_address;
    if (text == g_card.on_label) return;  // set from a size change: never again for the same words
    g_card.on_label = text;
    ellipsize(g_card.address, host_only);
    set_text(g_card.address, text);
}

inline void fit() {
    if (!g_card.grip) return;
    GtkAllocation area{};
    gtk_widget_get_allocation(g_card.overlay, &area);
    const int side = g_card.full ? 0 : peek::side_margin(area.width);
    const int edge = g_card.full ? 0 : peek::kEdge;
    if (side == g_card.side && edge == g_card.edge) return;
    g_card.side = side;
    g_card.edge = edge;
    gtk_widget_set_margin_start(g_card.grip, side);
    gtk_widget_set_margin_end(g_card.grip, side);
    gtk_widget_set_margin_top(g_card.grip, edge);
    gtk_widget_set_margin_bottom(g_card.grip, edge);
}

// A video of the card in full screen: margins, line, frame and radius go, and come back together.
inline void set_full(bool full) {
    g_card.full = full;
    if (!g_card.line) return;
    GtkStyleContext* style = gtk_widget_get_style_context(g_card.card);
    if (full) {
        gtk_widget_hide(g_card.line);
        gtk_style_context_add_class(style, "peek-full");
    } else {
        gtk_widget_show(g_card.line);
        gtk_style_context_remove_class(style, "peek-full");
    }
    fit();
}

inline void focus_page() {
    static const auto current = reinterpret_cast<gint (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_notebook_get_current_page"));
    static const auto nth = reinterpret_cast<GtkWidget* (*)(GtkWidget*, gint)>(dlsym(RTLD_DEFAULT, "gtk_notebook_get_nth_page"));
    GtkWidget* page = current && nth ? nth(g_card.notebook, current(g_card.notebook)) : nullptr;
    if (page) gtk_widget_grab_focus(page);
}

// held_view's on_back: the view is in the notebook again.
inline void taken_down() {
    WebKitWebView* was = g_card.view;
    g_card.view = nullptr;
    if (was && g_card.enter_full) g_signal_handler_disconnect(was, g_card.enter_full);
    if (was && g_card.leave_full) g_signal_handler_disconnect(was, g_card.leave_full);
    if (was && g_card.committed) g_signal_handler_disconnect(was, g_card.committed);
    if (was && g_card.tabbed_in) g_signal_handler_disconnect(was, g_card.tabbed_in);
    g_card.enter_full = g_card.leave_full = g_card.committed = g_card.tabbed_in = 0;
    if (!g_card.dim) return;
    set_full(false);
    GtkWidget* window = gtk_widget_get_toplevel(g_card.overlay);
    GtkWidget* focus = window ? gtk_window_get_focus(reinterpret_cast<GtkWindow*>(window)) : nullptr;
    const bool ours = !focus || gtk_widget_is_ancestor(focus, g_card.dim);  // not when the user is in the toolbar
    gtk_widget_hide(g_card.dim);
    gtk_widget_set_sensitive(g_card.notebook, 1);
    if (ours) focus_page();
}

// Tab or Shift+Tab takes the keyboard into the page of the card. WebKit focuses nothing by itself then, so no ring
// would show anywhere: the page gets the same key and focuses its first (or last) control.
inline gboolean tabbed_into(GtkWidget* page, gint, gpointer) {
    GtkWidget* window = gtk_widget_get_toplevel(page);
    if (!window || gtk_window_get_focus(reinterpret_cast<GtkWindow*>(window)) == page) return 0;  // on its way out
    GdkEvent* event = gtk_get_current_event();
    if (!event) return 0;
    guint key = 0, state = 0;
    gdk_event_get_keyval(event, &key);
    gdk_event_get_state(event, &state);
    const bool tab = gdk_event_get_event_type(event) == 8 /* GDK_KEY_PRESS */ && peek::tab_key(key, state);
    if (tab) {
        gtk_widget_grab_focus(page);
        gtk_widget_event(page, event);
    }
    gdk_event_free(event);
    return tab ? 1 : 0;
}

inline void ask(bool close) {
    WebKitWebView* shown = g_card.view;
    const auto act = close ? g_card.host.close : g_card.host.as_tab;
    if (shown && held_view::is_held(shown) && act) act(shown);
}

inline GtkWidget* label(const char* name) {
    GtkWidget* l = gtk_label_new("");
    gtk_widget_set_name(l, name);
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(l), 0.0f);
    ellipsize(l, false);
    return l;
}

inline GtkWidget* line_button(GtkWidget* button, const char* style, const char* tip) {
    gtk_style_context_add_class(gtk_widget_get_style_context(button), style);
    gtk_widget_set_valign(button, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(button, ui_i18n::say(tip).c_str());
    return button;
}

// An event box that only takes presses: it paints nothing.
inline GtkWidget* press_box(GtkWidget* child) {
    GtkWidget* box = gtk_event_box_new();
    gtk_event_box_set_visible_window(box, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(box), child);
    return box;
}

inline GtkWidget* build_line() {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_name(row, "peek-line");
    GtkBox* line = reinterpret_cast<GtkBox*>(row);

    g_card.icon = gtk_icons::make("rotate-cw", false, 18);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_card.icon), "icon-sm");
    gtk_box_pack_start(line, g_card.icon, 0, 0, 0);

    g_card.badge = gtk_label_new(ui_i18n::say("Not secure").c_str());
    gtk_widget_set_name(g_card.badge, "sec-badge");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_card.badge), "sec-http");
    gtk_widget_set_valign(g_card.badge, GTK_ALIGN_CENTER);
    gtk_widget_set_no_show_all(g_card.badge, 1);
    gtk_box_pack_start(line, g_card.badge, 0, 0, 0);

    g_card.texts = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(g_card.texts, GTK_ALIGN_CENTER);
    g_card.title = label("peek-title");
    g_card.address = label("peek-address");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_card.texts), g_card.title, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_card.texts), g_card.address, 0, 0, 0);
    horeyeus_signal_connect(g_card.texts, "size-allocate", reinterpret_cast<GCallback>(+[](GtkWidget*, GtkAllocation*, gpointer) {
        g_idle_add(+[](gpointer) -> gboolean { fit_address(); return 0; }, nullptr);
    }), nullptr);
    gtk_box_pack_start(line, g_card.texts, 1, 1, 0);

    g_card.as_tab = line_button(gtk_button_new_with_label(ui_i18n::say("Open as tab").c_str()), "plain-btn", "Open as tab (Ctrl+Enter)");
    horeyeus_signal_connect(g_card.as_tab, "clicked", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) { ask(false); }), nullptr);
    gtk_box_pack_start(line, g_card.as_tab, 0, 0, 0);

    GtkWidget* close = line_button(gtk_button_new(), "icon-btn", "Close the preview (Esc)");
    GtkWidget* cross = gtk_icons::make("x", false, 18);
    gtk_style_context_add_class(gtk_widget_get_style_context(cross), "icon-sm");
    gtk_container_add(reinterpret_cast<GtkContainer*>(close), cross);
    page_question_gtk::set_accessible(close, ui_i18n::say("Close the preview"), false);
    horeyeus_signal_connect(close, "clicked", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) { ask(true); }), nullptr);
    gtk_box_pack_start(line, close, 0, 0, 0);

    horeyeus_signal_connect(row, "key-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent* event, gpointer) -> gboolean {
        guint key = 0, state = 0;
        gdk_event_get_keyval(event, &key);
        gdk_event_get_state(event, &state);
        if (!peek::line_key(key, state)) return 0;
        ask(false);
        return 1;
    }), nullptr);

    // A click on the line takes the keyboard there, for Ctrl+Enter.
    GtkWidget* hit = press_box(row);
    horeyeus_signal_connect(hit, "button-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        gtk_widget_grab_focus(g_card.as_tab);
        return 1;
    }), nullptr);
    return hit;
}

}  // namespace detail

inline void build(GtkWidget* page_overlay, GtkWidget* notebook, Host host) {
    using detail::g_card;
    g_card = detail::Card{};
    g_card.overlay = page_overlay;
    g_card.notebook = notebook;
    g_card.host = std::move(host);

    g_card.card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(g_card.card, "peek-card");
    g_card.line = detail::build_line();
    g_card.body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_card.card), g_card.line, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_card.card), g_card.body, 1, 1, 0);

    // The card takes its own presses, so a press that reaches the rim is beside the card.
    g_card.grip = detail::press_box(g_card.card);
    horeyeus_signal_connect(g_card.grip, "button-press-event",
                            reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean { return 1; }), nullptr);
    g_card.dim = gtk_event_box_new();
    gtk_widget_set_name(g_card.dim, "peek-dim");
    gtk_container_add(reinterpret_cast<GtkContainer*>(g_card.dim), g_card.grip);
    horeyeus_signal_connect(g_card.dim, "button-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent* event, gpointer) -> gboolean {
        guint button = 0;
        if (gdk_event_get_event_type(event) != 4 /* GDK_BUTTON_PRESS */ || !gdk_event_get_button(event, &button) || button != 1) return 1;
        // The keyboard comes from wherever it is to the card first, so closing gives it to the page behind.
        if (detail::g_card.view) gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(detail::g_card.view));
        detail::ask(true);
        return 1;
    }), nullptr);
    horeyeus_signal_connect(g_card.dim, "destroy",
                            reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) { detail::g_card = detail::Card{}; }), nullptr);

    gtk_overlay_add_overlay(page_overlay, g_card.dim);
    gtk_widget_show_all(g_card.dim);
    gtk_widget_hide(g_card.dim);
    gtk_widget_set_no_show_all(g_card.dim, 1);

    // The area changes (window, side panel): the margins follow, after this round of layout.
    horeyeus_signal_connect(page_overlay, "size-allocate", reinterpret_cast<GCallback>(+[](GtkWidget*, GtkAllocation* area, gpointer) {
        if (detail::g_card.view && !detail::g_card.full && peek::side_margin(area->width) != detail::g_card.side)
            g_idle_add(+[](gpointer) -> gboolean { detail::fit(); return 0; }, nullptr);
    }), nullptr);
}

inline WebKitWebView* view() {
    WebKitWebView* shown = detail::g_card.view;
    return shown && held_view::is_held(shown) ? shown : nullptr;
}

inline void update(WebKitWebView* of, const std::string& title, const std::string& address, bool loading) {
    using detail::g_card;
    if (!of || of != view()) return;
    const peek::Line line = peek::line_of(title, address, loading);
    gtk_icons::set(g_card.icon, loading ? "rotate-cw" : "globe");
    gtk_widget_set_visible(g_card.badge, line.not_secure ? 1 : 0);
    const std::string words = line.waiting ? ui_i18n::say("Loading…") : line.title;  // the page's words stay as they are
    detail::ellipsize(g_card.title, line.host_as_title);
    detail::set_text(g_card.title, words);
    gtk_widget_set_tooltip_text(g_card.title, words.c_str());
    g_card.full_address = line.address;
    g_card.only_host = line.address.empty() ? std::string() : line.host;
    detail::fit_address();
    const std::string& named = line.host.empty() ? line.address : line.host;
    page_question_gtk::set_accessible(g_card.card, ui_i18n::say("Preview: " + (named.empty() ? words : named)), false);
}

inline bool has_shown() { return detail::g_card.shown; }

inline bool open(WebKitWebView* of) {
    using detail::g_card;
    if (!of || !g_card.dim || view() || !held_view::take(of, g_card.notebook, g_card.body, detail::taken_down)) return false;
    g_card.view = of;
    g_card.shown = false;
    g_card.committed = horeyeus_signal_connect(of, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitLoadEvent event, gpointer) {
        if (event == WEBKIT_LOAD_COMMITTED) detail::g_card.shown = true;
    }), nullptr);
    g_card.tabbed_in = horeyeus_signal_connect(of, "focus", reinterpret_cast<GCallback>(detail::tabbed_into), nullptr);
    gtk_widget_set_sensitive(g_card.notebook, 0);  // the page behind takes no keys while the card is open
    g_card.enter_full = horeyeus_signal_connect(of, "enter-fullscreen", reinterpret_cast<GCallback>(+[](WebKitWebView*, gpointer) -> gboolean {
        detail::set_full(true);
        return 0;
    }), nullptr);
    g_card.leave_full = horeyeus_signal_connect(of, "leave-fullscreen", reinterpret_cast<GCallback>(+[](WebKitWebView*, gpointer) -> gboolean {
        detail::set_full(false);
        return 0;
    }), nullptr);
    detail::fit();
    gtk_widget_show(g_card.dim);
    update(of, "", "", true);
    gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(of));
    return true;
}

}  // namespace horeyeus::gtk_peek
