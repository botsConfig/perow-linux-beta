#pragma once
// What is playing and the video in the corner, the GTK side (by roman a. s. arco). Included by browser_ui.cpp only,
// through gtk_playing_api.hpp. The list and the box know nothing about tabs: what they show comes from the Host, and
// every press goes back to it. A web view in a row is only handed on, never used, so that the browser can check it.

#include "gtk_icons.hpp"
#include "gtk_playing_api.hpp"
#include "gtk_video_tools.hpp"
#include "playing.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>
#include <dlfcn.h>

namespace horeyeus::gtk_playing {
namespace detail {

enum class Do { Select, PlayPause, Mute, Corner };
struct Press { WebKitWebView* view; Do what; };

struct List {
    GtkWidget *pop = nullptr, *button = nullptr, *scroller = nullptr, *box = nullptr;
    Host host;
    std::vector<Row> rows;
    std::vector<std::vector<GtkWidget*>> stops;  // per row: title, play, mute, corner; nullptr when it takes no focus
};
inline List g_list;

struct Box {
    GtkWidget *notebook = nullptr, *box = nullptr, *line = nullptr, *title = nullptr, *back = nullptr, *other = nullptr,
              *other_icon = nullptr, *close = nullptr, *video = nullptr;
    Host host;
    WebKitWebView* view = nullptr;
    gulong enter = 0, leave = 0, gone = 0;
    bool left = false, full = false;
    playing::Size size;
};
inline Box g_corner;

inline void add_class(GtkWidget* w, const char* name) { gtk_style_context_add_class(gtk_widget_get_style_context(w), name); }
inline GtkBox* as_box(GtkWidget* w) { return reinterpret_cast<GtkBox*>(w); }

inline void set_accessible_name(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto rename = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (gpointer a = accessible ? accessible(widget) : nullptr; a && rename) rename(a, name.c_str());
}

// An icon button with its icon widget; `tip` and `name` are already in the language of the window.
inline GtkWidget* icon_button(const char* icon, const std::string& tip, const std::string& name, GtkWidget** image = nullptr) {
    GtkWidget* b = gtk_button_new();
    add_class(b, "icon-btn");
    GtkWidget* drawn = gtk_icons::make(icon, false, 18);
    add_class(drawn, "icon-sm");
    gtk_container_add(reinterpret_cast<GtkContainer*>(b), drawn);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(b, tip.c_str());
    set_accessible_name(b, name);
    if (image) *image = drawn;
    return b;
}

// One line of text that is cut at the end and never makes its parent wider.
inline GtkWidget* cut_label(const std::string& text, int chars) {
    GtkWidget* l = gtk_label_new(text.c_str());
    GtkLabel* label = reinterpret_cast<GtkLabel*>(l);
    gtk_label_set_ellipsize(label, 3);  // PANGO_ELLIPSIZE_END
    gtk_label_set_max_width_chars(label, chars);
    gtk_label_set_xalign(label, 0.0f);
    gtk_widget_set_hexpand(l, 1);
    return l;
}

// ==================== THE LIST ====================
inline void close_list() {
    if (!g_list.pop) return;
    GtkWidget* pop = g_list.pop;
    GtkWidget* button = g_list.button;
    g_list = List{};
    if (button) gtk_style_context_remove_class(gtk_widget_get_style_context(button), "panel-active");
    g_object_ref(pop);
    gtk_popover_popdown(reinterpret_cast<GtkPopover*>(pop));
    g_timeout_add(0, +[](gpointer p) -> gboolean {
        gtk_widget_destroy(static_cast<GtkWidget*>(p));
        g_object_unref(p);
        return 0;
    }, pop);
}

inline void pressed(GtkButton*, gpointer data) {
    const Press p = *static_cast<Press*>(data);  // copies: the calls below may build the list again
    const Host host = g_list.host;
    bool in_corner = false;
    for (const Row& row : g_list.rows)
        if (row.view == p.view) in_corner = row.in_corner;
    if (p.what == Do::Select || (p.what == Do::Corner && in_corner)) {
        close_list();
        if (host.select) host.select(p.view);
        return;
    }
    const auto& call = p.what == Do::PlayPause ? host.play_pause : p.what == Do::Mute ? host.mute : host.corner;
    if (call) call(p.view);
    refresh();
}

inline void on_press(GtkWidget* button, WebKitWebView* view, Do what) {
    g_signal_connect_data(button, "clicked", reinterpret_cast<GCallback>(pressed), new Press{view, what},
                          +[](gpointer d, void*) { delete static_cast<Press*>(d); }, 0);
}

inline void build_rows() {
    GList* old = gtk_container_get_children(reinterpret_cast<GtkContainer*>(g_list.box));
    for (GList* at = old; at; at = at->next) gtk_widget_destroy(static_cast<GtkWidget*>(at->data));
    g_list_free(old);
    g_list.stops.clear();
    for (const Row& row : g_list.rows) {
        const std::string title = playing::clean_text(row.title), site = playing::clean_text(row.site);
        GtkWidget* item = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);

        GtkWidget* open = gtk_button_new();
        add_class(open, "menu-row");
        GtkWidget* content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        GtkWidget* icon = gtk_icons::make("music", false, 18);
        add_class(icon, "icon-sm");
        gtk_box_pack_start(as_box(content), icon, 0, 0, 0);
        GtkWidget* words = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_pack_start(as_box(words), cut_label(title, 24), 0, 0, 0);
        GtkWidget* under = cut_label(site, 24);
        add_class(under, "menu-key");
        gtk_box_pack_start(as_box(words), under, 0, 0, 0);
        gtk_box_pack_start(as_box(content), words, 1, 1, 0);
        gtk_container_add(reinterpret_cast<GtkContainer*>(open), content);
        gtk_widget_set_tooltip_text(open, (title + "\n" + site).c_str());
        set_accessible_name(open, playing::named(title, site));
        on_press(open, row.view, Do::Select);
        gtk_box_pack_start(as_box(head), open, 1, 1, 0);

        const std::string play_words = ui_i18n::say(playing::play_label(row.paused));
        GtkWidget* play = icon_button(playing::play_icon(row.paused), play_words, playing::named(play_words, title));
        gtk_widget_set_sensitive(play, row.can_pause);
        on_press(play, row.view, Do::PlayPause);
        gtk_box_pack_start(as_box(head), play, 0, 0, 0);

        const std::string mute_words = ui_i18n::say(playing::mute_label(row.muted));
        GtkWidget* mute = icon_button(playing::mute_icon(row.muted), mute_words, playing::named(mute_words, title));
        on_press(mute, row.view, Do::Mute);
        gtk_box_pack_start(as_box(head), mute, 0, 0, 0);
        gtk_box_pack_start(as_box(item), head, 0, 0, 0);

        const std::string note = playing::row_note(row.can_pause, row.note);
        if (!note.empty()) {
            GtkWidget* l = gtk_label_new(ui_i18n::say(note).c_str());
            GtkLabel* label = reinterpret_cast<GtkLabel*>(l);
            gtk_label_set_line_wrap(label, 1);
            gtk_label_set_line_wrap_mode(label, 2);  // PANGO_WRAP_WORD_CHAR
            gtk_label_set_max_width_chars(label, 32);
            gtk_label_set_xalign(label, 0.0f);
            add_class(l, "menu-key");
            add_class(l, "playing-below");
            gtk_box_pack_start(as_box(item), l, 0, 0, 0);
        }
        GtkWidget* corner = nullptr;
        if (row.video) {
            corner = gtk_button_new_with_label(ui_i18n::say(playing::corner_label(row.in_corner)).c_str());
            add_class(corner, "plain-btn");
            add_class(corner, "playing-below");
            gtk_widget_set_halign(corner, GTK_ALIGN_START);
            on_press(corner, row.view, Do::Corner);
            gtk_box_pack_start(as_box(item), corner, 0, 0, 0);
        }
        gtk_box_pack_start(as_box(g_list.box), item, 0, 0, 0);
        g_list.stops.push_back({open, row.can_pause ? play : nullptr, mute, corner});
    }
    gtk_widget_show_all(g_list.box);
}

// The row and column of the widget with the keyboard; false when it is not in a row.
inline bool focused(std::size_t& row, std::size_t& column) {
    GtkWidget* top = g_list.pop ? gtk_widget_get_toplevel(g_list.pop) : nullptr;
    GtkWidget* focus = top ? gtk_window_get_focus(reinterpret_cast<GtkWindow*>(top)) : nullptr;
    if (!focus) return false;
    for (std::size_t r = 0; r < g_list.stops.size(); ++r)
        for (std::size_t c = 0; c < g_list.stops[r].size(); ++c)
            if (g_list.stops[r][c] == focus) { row = r; column = c; return true; }
    return false;
}

inline void focus_at(std::size_t row, std::size_t column) {
    if (row >= g_list.stops.size()) return;
    GtkWidget* w = column < g_list.stops[row].size() ? g_list.stops[row][column] : nullptr;
    gtk_widget_grab_focus(w ? w : g_list.stops[row][0]);
}

// Up and Down go from row to row, Left and Right within one; Tab and Escape are GTK's own.
inline gboolean on_key(GtkWidget*, GdkEvent* event, gpointer) {
    guint key = 0;
    gdk_event_get_keyval(event, &key);
    if (key < 0xff51 || key > 0xff54) return 0;  // Left, Up, Right, Down
    std::size_t row = 0, column = 0;
    if (!focused(row, column)) {
        focus_at(0, 0);
        return 1;
    }
    if (key == 0xff52 && row > 0) focus_at(row - 1, column);
    else if (key == 0xff54) focus_at(row + 1, column);
    else if (key == 0xff51 || key == 0xff53) {
        const auto& stops = g_list.stops[row];
        for (std::size_t c = column;;) {
            if (key == 0xff51 ? c == 0 : c + 1 >= stops.size()) break;
            c = key == 0xff51 ? c - 1 : c + 1;
            if (stops[c]) { gtk_widget_grab_focus(stops[c]); break; }
        }
    }
    return 1;
}

// The list scrolls from 400 on, or earlier so that 16 px of the window stay free below.
inline void fit_height() {
    GtkWidget* top = gtk_widget_get_toplevel(g_list.button);
    gint x = 0, y = 0;
    if (!top || !gtk_widget_translate_coordinates(g_list.button, top, 0, gtk_widget_get_allocated_height(g_list.button), &x, &y)) return;
    const int around = 64;  // the title and the popover's own padding
    gtk_scrolled_window_set_max_content_height(reinterpret_cast<GtkScrolledWindow*>(g_list.scroller),
                                               std::clamp(gtk_widget_get_allocated_height(top) - y - 16 - around, 100, 400));
}

inline bool same_rows(const std::vector<Row>& a, const std::vector<Row>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Row& x, const Row& y) {
        return x.view == y.view && x.title == y.title && x.site == y.site && x.note == y.note && x.paused == y.paused &&
               x.muted == y.muted && x.can_pause == y.can_pause && x.video == y.video && x.in_corner == y.in_corner;
    });
}

// ==================== THE BOX IN THE CORNER ====================
// Where the box stands: at the lower right or left, or over the whole page area while the video is in full screen.
inline void place() {
    Box& c = g_corner;
    if (!c.box) return;
    gtk_widget_set_halign(c.box, c.full ? GTK_ALIGN_FILL : c.left ? GTK_ALIGN_START : GTK_ALIGN_END);
    gtk_widget_set_valign(c.box, c.full ? GTK_ALIGN_FILL : GTK_ALIGN_END);
    gtk_widget_set_margin_start(c.box, !c.full && c.left ? 16 : 0);
    gtk_widget_set_margin_end(c.box, !c.full && !c.left ? 16 : 0);
    // At the left the address of a hovered link shows below the box.
    gtk_widget_set_margin_bottom(c.box, c.full ? 0 : c.left ? 48 : 16);
    gtk_widget_set_size_request(c.video, c.full ? -1 : c.size.w, c.full ? -1 : c.size.h);
    gtk_widget_set_visible(c.line, !c.full);
    if (c.full) add_class(c.box, "full");
    else gtk_style_context_remove_class(gtk_widget_get_style_context(c.box), "full");
    gtk_icons::set(c.other_icon, c.left ? "arrow-right" : "arrow-left");
}

inline void forget_view() {
    g_corner.view = nullptr;
    g_corner.full = false;
    gtk_widget_hide(g_corner.box);
}

// The view goes back into the notebook (held_view's on_back): the video gets its old size again.
inline void left_corner(WebKitWebView* view) {
    Box& c = g_corner;
    if (c.box && c.view == view) {
        for (const gulong id : {c.enter, c.leave, c.gone}) g_signal_handler_disconnect(view, id);
        forget_view();
    }
    video_tools::leave(view);
}

}  // namespace detail

inline void toggle_list(GtkWidget* button, const Host& host) {
    using namespace detail;
    if (g_list.pop) { close_list(); return; }
    if (!button || !host.rows) return;
    std::vector<Row> rows = host.rows();
    if (rows.empty()) return;
    g_list.host = host;
    g_list.rows = std::move(rows);
    g_list.button = button;
    // The window closes with the list open: the popover is hidden only after its button, which is gone by then.
    if (!g_object_get_data(button, "playing-watched")) {
        g_object_set_data(button, "playing-watched", button);
        horeyeus_signal_connect(button, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* w, gpointer) {
            if (g_list.button == w) g_list = List{};
        }), nullptr);
    }
    g_list.pop = gtk_popover_new(button);
    gtk_widget_set_name(g_list.pop, "playing-pop");
    add_class(g_list.pop, "menu-popover");
    add_class(button, "panel-active");
    gtk_popover_set_position(reinterpret_cast<GtkPopover*>(g_list.pop), GTK_POS_BOTTOM);

    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(content, "playing-box");  // its width comes from the theme
    gtk_widget_set_margin_start(content, 4);
    gtk_widget_set_margin_end(content, 4);
    gtk_widget_set_margin_top(content, 4);
    gtk_widget_set_margin_bottom(content, 4);
    GtkWidget* heading = gtk_label_new(ui_i18n::say("What is playing").c_str());
    add_class(heading, "menu-group-lbl");
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(heading), 0.0f);
    gtk_box_pack_start(as_box(content), heading, 0, 0, 0);

    g_list.scroller = gtk_scrolled_window_new(nullptr, nullptr);
    auto* scroller = reinterpret_cast<GtkScrolledWindow*>(g_list.scroller);
    gtk_scrolled_window_set_policy(scroller, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(scroller, 1);
    g_list.box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_add(reinterpret_cast<GtkContainer*>(g_list.scroller), g_list.box);
    // The keyboard scrolls the list with it.
    static const auto follow = reinterpret_cast<void (*)(GtkWidget*, GtkAdjustment*)>(dlsym(RTLD_DEFAULT, "gtk_container_set_focus_vadjustment"));
    if (follow) follow(g_list.box, gtk_scrolled_window_get_vadjustment(scroller));
    gtk_box_pack_start(as_box(content), g_list.scroller, 1, 1, 0);

    gtk_container_add(reinterpret_cast<GtkContainer*>(g_list.pop), content);
    gtk_widget_show_all(content);
    build_rows();
    fit_height();

    horeyeus_signal_connect(g_list.pop, "key-press-event", reinterpret_cast<GCallback>(on_key), nullptr);
    // Escape and a click elsewhere: "closed"; "hide" also covers a button that disappears.
    for (const char* signal : {"closed", "hide"})
        horeyeus_signal_connect(g_list.pop, signal, reinterpret_cast<GCallback>(+[](GtkWidget* pop, gpointer) {
            if (g_list.pop == pop) close_list();
        }), nullptr);
    // The window closes: nothing of it is touched any more.
    horeyeus_signal_connect(g_list.pop, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* pop, gpointer) {
        if (g_list.pop == pop) g_list = List{};
    }), nullptr);
    gtk_popover_popup(reinterpret_cast<GtkPopover*>(g_list.pop));
    focus_at(0, 0);
    if (host.opened) host.opened();  // the rows may be old: ask the pages
}

inline bool list_open() { return detail::g_list.pop != nullptr; }

inline void refresh() {
    using namespace detail;
    if (!g_list.pop || !g_list.host.rows) return;
    std::vector<Row> rows = g_list.host.rows();
    if (rows.empty()) { close_list(); return; }
    if (same_rows(rows, g_list.rows)) return;
    std::size_t row = 0, column = 0;
    const bool had = focused(row, column);
    WebKitWebView* was = had ? g_list.rows[row].view : nullptr;
    g_list.rows = std::move(rows);
    build_rows();
    if (!had) return;
    // The same row as before; one that went gives the keyboard to the row now in its place.
    std::size_t at = 0;
    while (at < g_list.rows.size() && g_list.rows[at].view != was) ++at;
    focus_at(at < g_list.rows.size() ? at : std::min(row, g_list.rows.size() - 1), column);
}

inline void build_corner(GtkWidget* page_overlay, GtkWidget* notebook, Host host) {
    using namespace detail;
    g_corner = Box{};
    Box& c = g_corner;
    c.notebook = notebook;
    c.host = std::move(host);
    c.box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(c.box, "corner-box");
    gtk_widget_set_no_show_all(c.box, 1);

    c.line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_name(c.line, "corner-line");
    c.title = cut_label("", 1);
    gtk_widget_set_name(c.title, "corner-title");
    gtk_box_pack_start(as_box(c.line), c.title, 1, 1, 0);
    c.back = gtk_button_new_with_label("");
    add_class(c.back, "plain-btn");
    c.other = icon_button("arrow-left", "", "", &c.other_icon);
    c.close = icon_button("x", "", "");
    for (GtkWidget* b : {c.back, c.other, c.close}) {
        gtk_widget_set_focus_on_click(b, 0);  // a click leaves the keyboard in the page
        gtk_box_pack_start(as_box(c.line), b, 0, 0, 0);
    }
    c.video = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(as_box(c.box), c.line, 0, 0, 0);
    gtk_box_pack_start(as_box(c.box), c.video, 1, 1, 0);
    gtk_widget_show_all(c.line);
    gtk_widget_show(c.video);

    horeyeus_signal_connect(c.back, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        WebKitWebView* view = g_corner.view;
        const auto select = g_corner.host.select;  // selecting the tab puts the view back
        if (view && select) select(view);
    }), nullptr);
    horeyeus_signal_connect(c.other, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        g_corner.left = !g_corner.left;
        place();
    }), nullptr);
    horeyeus_signal_connect(c.close, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        WebKitWebView* view = g_corner.view;
        if (!view) return;
        video_tools::evaluate(view, playing::play_script(false), [](WebKitWebView*, const std::string&) {});
        held_view::put_back(view);
    }), nullptr);
    gtk_overlay_add_overlay(page_overlay, c.box);
    horeyeus_signal_connect(page_overlay, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) {
        g_corner = Box{};
    }), nullptr);
}

inline bool corner_open(WebKitWebView* view, const std::string& title, playing::Size size) {
    using namespace detail;
    Box& c = g_corner;
    if (!c.box || !view || size.w <= 0 || size.h <= 0) return false;
    if (corner_view() != view) {
        if (c.view) held_view::put_back(c.view);  // a second video replaces the first
        if (!held_view::take(view, c.notebook, c.video, [view]() { left_corner(view); })) return false;
        c.view = view;
        // The caller has filled the view with its video; leave() takes that back only for a marked view.
        g_object_set_data(view, video_tools::kFilledMark, view);
        video_tools::evaluate(view, video_tools::box_script(), [](WebKitWebView*, const std::string&) {});
        c.enter = horeyeus_signal_connect(view, "enter-fullscreen",
                                          reinterpret_cast<GCallback>(+[](WebKitWebView*, gpointer) -> gboolean {
                                              g_corner.full = true;
                                              place();
                                              return 0;
                                          }), nullptr);
        c.leave = horeyeus_signal_connect(view, "leave-fullscreen",
                                          reinterpret_cast<GCallback>(+[](WebKitWebView*, gpointer) -> gboolean {
                                              g_corner.full = false;
                                              place();
                                              return 0;
                                          }), nullptr);
        c.gone = horeyeus_signal_connect(view, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* w, gpointer) {
            if (g_corner.box && reinterpret_cast<GtkWidget*>(g_corner.view) == w) forget_view();
        }), nullptr);
    }
    c.size = size;
    const std::string words = playing::clean_text(title);
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(c.title), words.c_str());
    gtk_widget_set_tooltip_text(c.title, words.c_str());
    gtk_button_set_label(reinterpret_cast<GtkButton*>(c.back), ui_i18n::say(playing::corner_label(true)).c_str());
    const std::string other = ui_i18n::say("Move to the other side");
    gtk_widget_set_tooltip_text(c.other, other.c_str());
    set_accessible_name(c.other, other);
    gtk_widget_set_tooltip_text(c.close, ui_i18n::say("Close").c_str());
    set_accessible_name(c.close, ui_i18n::say("Close the video in the corner"));
    place();
    gtk_widget_show(c.box);
    return true;
}

inline WebKitWebView* corner_view() {
    WebKitWebView* view = detail::g_corner.view;
    return view && held_view::is_held(view) ? view : nullptr;
}

}  // namespace horeyeus::gtk_playing
