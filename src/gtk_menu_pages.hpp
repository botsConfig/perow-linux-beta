#pragma once
// The three-dot menu, the GTK side (by roman a. s. arco): one page at a time inside the one popup, built from
// menu_pages.hpp. Included by browser_ui.cpp only. Nothing here knows about tabs: the program binds an action to each
// id in the Model. Names from outside are shown as plain text, never markup.

#include "debug_log.hpp"
#include "gtk_icons.hpp"
#include "gtk_webkit_abi.hpp"
#include "menu_pages.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include <dlfcn.h>

namespace horeyeus::menu_pages_gtk {

// What one row of an id does. An id may have several rows (one per reskin, per account) or none.
struct Item {
    std::function<void()> run;
    std::string label{};  // "": the label of the table
    std::string key{};    // "": the key of the table; used for the interface size
    std::string icon{};   // "": the icon of the table
    bool on = false;      // switches and ticks
};
struct Space { int id = 0; int colour = 0; std::string name; std::size_t tabs = 0; };

struct Model {
    uint32_t flags = 0;
    std::map<std::string, std::vector<Item>> items;
    std::vector<Space> spaces;
    int current_space = 0;
    std::function<std::string(const char*)> key_of;  // the shown key of a keymap action
    std::function<std::string()> zoom_text;
    std::function<void(int)> show_space;
    std::function<void()> all_spaces;
    std::function<void()> close;      // popdown
    std::function<void()> to_button;  // the keyboard back to the menu button
    double scale = 1.0;
    int window_height = 0;
    int button_bottom = 0;  // the menu button's lower edge, from the top of the window
    bool developer = false;  // say which ids have no action
};

namespace detail {

struct Stop {
    GtkWidget* widget = nullptr;
    std::string label;
    bool submenu = false;
    menu_pages::Page opens = menu_pages::Page::First;
};
struct State {
    Model m;
    GtkWidget *popover = nullptr, *box = nullptr, *zoom_label = nullptr;
    menu_pages::Page page = menu_pages::Page::First;
    std::vector<Stop> stops;
    std::vector<GtkWidget*> zoom;  // minus, number, plus
    int tiles = 0, zoom_stop = -1;
    unsigned generation = 0;
};
inline State g;

inline void add_class(GtkWidget* w, const char* name) { gtk_style_context_add_class(gtk_widget_get_style_context(w), name); }
inline GtkBox* as_box(GtkWidget* w) { return reinterpret_cast<GtkBox*>(w); }
inline GtkContainer* as_container(GtkWidget* w) { return reinterpret_cast<GtkContainer*>(w); }
inline int px(int base) { return static_cast<int>(base * g.m.scale + 0.5); }

inline void accessible_name(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto rename = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (gpointer a = accessible ? accessible(widget) : nullptr; a && rename) rename(a, name.c_str());
}

// Runs after the signal that is running now, so that a row may replace its own page. Dropped once the page is rebuilt.
inline void later(std::function<void()> what) {
    struct Job { std::function<void()> what; unsigned generation; };
    g_idle_add(+[](gpointer data) -> gboolean {
        Job* job = static_cast<Job*>(data);
        if (job->generation == g.generation) job->what();
        delete job;
        return 0;
    }, new Job{std::move(what), g.generation});
}

inline void on_click(GtkWidget* button, std::function<void()> what) {
    g_signal_connect_data(button, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
        const auto fn = *static_cast<std::function<void()>*>(d);  // a copy: the menu may be rebuilt
        if (fn) fn();
    }), new std::function<void()>(std::move(what)), +[](gpointer d, void*) { delete static_cast<std::function<void()>*>(d); }, 0);
}

// Closes the menu, then acts.
inline std::function<void()> closing(std::function<void()> fn) {
    return [fn = std::move(fn)]() {
        if (g.m.close) g.m.close();
        if (fn) fn();
    };
}

inline GtkWidget* label(const std::string& text, const char* css = nullptr, int chars = 0) {
    GtkWidget* l = gtk_label_new(text.c_str());
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(l), 0.0f);
    if (css) add_class(l, css);
    if (chars > 0) {
        gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(l), 3);  // PANGO_ELLIPSIZE_END
        gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(l), chars);
    }
    return l;
}

// An 18px icon, or a blank of that size so that every label stays in line.
inline GtkWidget* icon(const std::string& name) {
    const char* use = name == "code" ? "file-text" : name.c_str();  // no "code" among the icons: a page of text
    GtkWidget* w = nullptr;
    if (name.empty()) {
        w = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_set_size_request(w, px(18), px(18));
    } else {
        w = gtk_icons::make(use, false, px(18));
    }
    add_class(w, "icon-sm");
    return w;
}

// The switch, 36 x 20: a track with a knob at one of its ends.
inline GtkWidget* switch_mark(bool on) {
    GtkWidget* track = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    add_class(track, "menu-switch");
    if (on) add_class(track, "on");
    gtk_widget_set_valign(track, GTK_ALIGN_CENTER);
    GtkWidget* knob = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    add_class(knob, "menu-knob");
    gtk_widget_set_valign(knob, GTK_ALIGN_CENTER);
    if (on) gtk_box_pack_end(as_box(track), knob, 0, 0, 0);
    else gtk_box_pack_start(as_box(track), knob, 0, 0, 0);
    return track;
}

// A row: icon, words, and `right` at its end.
inline GtkWidget* row(const std::string& icon_name, const std::string& words, GtkWidget* right) {
    GtkWidget* b = gtk_button_new();
    add_class(b, "menu-row");
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, px(12));
    gtk_box_pack_start(as_box(line), icon(icon_name), 0, 0, 0);
    gtk_box_pack_start(as_box(line), label(words, nullptr, 30), 1, 1, 0);
    if (right) gtk_box_pack_end(as_box(line), right, 0, 0, 0);
    gtk_container_add(as_container(b), line);
    return b;
}

inline std::string key_text(const menu_pages::Entry& e) {
    if (*e.fixed_key) return e.fixed_key;
    return *e.action && g.m.key_of ? g.m.key_of(e.action) : std::string();
}

inline void add_stop(GtkWidget* w, const std::string& words) { g.stops.push_back({w, words, false, menu_pages::Page::First}); }

inline void show_page(menu_pages::Page page, menu_pages::Page left);

inline void add_zoom_row(GtkWidget* content, const menu_pages::Entry& e) {
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, px(12));
    add_class(line, "menu-line");
    gtk_box_pack_start(as_box(line), icon(e.icon), 0, 0, 0);
    const std::string words = ui_i18n::say(e.label);
    gtk_box_pack_start(as_box(line), label(words), 1, 1, 0);
    GtkWidget* parts = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, px(4));
    for (int i = 0; i < 3; ++i) {
        const menu_pages::ZoomPart& part = menu_pages::kZoomParts[i];
        GtkWidget* b = gtk_button_new();
        add_class(b, "menu-zoom-btn");
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        if (*part.icon) {
            gtk_container_add(as_container(b), icon(part.icon));
            gtk_widget_set_size_request(b, px(32), px(32));
        } else {
            g.zoom_label = gtk_label_new(g.m.zoom_text ? g.m.zoom_text().c_str() : "");
            gtk_container_add(as_container(b), g.zoom_label);
            gtk_widget_set_size_request(b, -1, px(32));
        }
        std::string name = ui_i18n::say(part.label);
        const std::string keys = g.m.key_of ? g.m.key_of(part.action) : std::string();
        accessible_name(b, name);
        if (!keys.empty()) name += " (" + keys + ")";
        gtk_widget_set_tooltip_text(b, name.c_str());
        std::function<void()> run;
        if (const auto it = g.m.items.find(part.id); it != g.m.items.end() && !it->second.empty()) run = it->second.front().run;
        on_click(b, [run]() {  // the menu stays open
            if (run) run();
            if (g.zoom_label && g.m.zoom_text) gtk_label_set_text(reinterpret_cast<GtkLabel*>(g.zoom_label), g.m.zoom_text().c_str());
        });
        gtk_box_pack_start(as_box(parts), b, 0, 0, 0);
        g.zoom.push_back(b);
    }
    gtk_box_pack_end(as_box(line), parts, 0, 0, 0);
    gtk_box_pack_start(as_box(content), line, 0, 0, 0);
    g.zoom_stop = static_cast<int>(g.stops.size());
    add_stop(g.zoom[1], words);
}

inline void add_entry(GtkWidget* content, const menu_pages::Entry& e, GtkWidget* grid) {
    using menu_pages::Kind;
    if (e.kind == Kind::Submenu) {
        const std::string words = ui_i18n::say(e.label);
        GtkWidget* b = row(e.icon, words, icon("chevron-right"));
        const auto opens = e.opens;
        on_click(b, [opens]() { later([opens]() { show_page(opens, menu_pages::Page::First); }); });
        gtk_box_pack_start(as_box(content), b, 0, 0, 0);
        g.stops.push_back({b, words, true, opens});
        return;
    }
    if (e.kind == Kind::Zoom) { add_zoom_row(content, e); return; }
    const auto found = g.m.items.find(e.id);
    if (found == g.m.items.end()) return;
    for (const Item& item : found->second) {
        const std::string words = ui_i18n::say(item.label.empty() ? std::string(e.label) : item.label);
        const std::string icon_name = item.icon.empty() ? std::string(e.icon) : item.icon;
        GtkWidget* b = nullptr;
        if (grid && menu_pages::is_tile(e, g.m.flags)) {
            b = gtk_button_new();
            add_class(b, "menu-tile");
            GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, px(8));
            gtk_box_pack_start(as_box(line), icon(icon_name), 0, 0, 0);
            gtk_box_pack_start(as_box(line), label(words, nullptr, 15), 1, 1, 0);
            gtk_container_add(as_container(b), line);
            gtk_widget_set_size_request(b, (px(336) - px(4)) / 2, px(44));
            const std::string keys = key_text(e);
            if (!keys.empty()) gtk_widget_set_tooltip_text(b, (words + " (" + keys + ")").c_str());
            gtk_grid_attach(reinterpret_cast<GtkGrid*>(grid), b, g.tiles % 2, g.tiles / 2, 1, 1);
            ++g.tiles;
        } else {
            GtkWidget* right = nullptr;
            if (e.kind == Kind::Switch) {
                right = switch_mark(item.on);
            } else if (e.kind == Kind::Check) {
                right = icon("check");
                if (!item.on) gtk_widget_set_opacity(right, 0.0);
            } else {
                const std::string keys = item.key.empty() ? key_text(e) : item.key;
                if (!keys.empty()) right = label(keys, "menu-key");
            }
            b = row(icon_name, words, right);
            if (e.kind == Kind::Switch || e.kind == Kind::Check)
                accessible_name(b, words + ", " + ui_i18n::say(item.on ? "On" : "Off"));
            gtk_box_pack_start(as_box(content), b, 0, 0, 0);
        }
        on_click(b, closing(item.run));
        add_stop(b, words);
    }
}

inline GtkWidget* header() {
    GtkWidget* head = gtk_box_new(GTK_ORIENTATION_VERTICAL, px(8));
    add_class(head, "menu-head");
    const Space* now = nullptr;
    for (const Space& s : g.m.spaces)
        if (s.id == g.m.current_space) now = &s;
    gtk_box_pack_start(as_box(head), label(ui_i18n::say(menu_pages::kWorkspaceCaption)), 0, 0, 0);
    gtk_box_pack_start(as_box(head), label(now ? now->name : std::string(), "menu-head-name", 24), 0, 0, 0);

    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, px(8));
    std::vector<const Space*> dots;
    for (const Space& s : g.m.spaces)
        if (dots.size() < menu_pages::kMaxDots) dots.push_back(&s);
    if (now && !dots.empty() && std::find(dots.begin(), dots.end(), now) == dots.end()) dots.back() = now;
    for (const Space* s : dots) {
        const bool chosen = s == now;
        GtkWidget* d = gtk_button_new();
        add_class(d, "ws-dot");
        add_class(d, ("ws-" + std::to_string(s->colour >= 0 && s->colour < 5 ? s->colour : 0)).c_str());
        gtk_widget_set_valign(d, GTK_ALIGN_CENTER);
        if (chosen) {
            add_class(d, "ws-chosen");
            gtk_container_add(as_container(d), gtk_icons::make("check", false, px(14)));
        }
        std::string name = ui_i18n::say("Workspace " + s->name + ", " +
                                        (s->tabs == 1 ? std::string("1 tab") : std::to_string(s->tabs) + " tabs"));
        if (chosen) name += ", " + ui_i18n::say("selected");
        accessible_name(d, name);
        gtk_widget_set_tooltip_text(d, s->name.c_str());
        const int id = s->id;
        const auto show = g.m.show_space;
        on_click(d, closing([show, id]() { if (show) show(id); }));
        gtk_box_pack_start(as_box(line), d, 0, 0, 0);
    }
    const auto head_button = [](const char* icon_name, const std::string& name, std::function<void()> fn) {
        GtkWidget* b = gtk_button_new();
        add_class(b, "menu-head-btn");
        gtk_widget_set_size_request(b, px(36), px(36));
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_container_add(as_container(b), icon(icon_name));
        accessible_name(b, name);
        gtk_widget_set_tooltip_text(b, name.c_str());
        on_click(b, closing(std::move(fn)));
        return b;
    };
    if (g.m.spaces.size() > menu_pages::kMaxDots)
        gtk_box_pack_start(as_box(line), head_button("ellipsis-vertical", ui_i18n::say(menu_pages::kAllWorkspaces), g.m.all_spaces), 0, 0, 0);
    if (const auto it = g.m.items.find("new_workspace"); it != g.m.items.end() && !it->second.empty())
        gtk_box_pack_end(as_box(line), head_button("plus", ui_i18n::say("New workspace"), it->second.front().run), 0, 0, 0);
    gtk_box_pack_start(as_box(head), line, 0, 0, 0);
    return head;
}

inline void focus(int index) {
    if (index >= 0 && index < static_cast<int>(g.stops.size())) gtk_widget_grab_focus(g.stops[static_cast<std::size_t>(index)].widget);
}

// Scrolls the page so that the row with the keyboard is in view.
inline void into_view(GtkWidget* content, GtkAdjustment* adjustment, GtkWidget* row_widget) {
    static const auto clamp = reinterpret_cast<void (*)(GtkAdjustment*, double, double)>(dlsym(RTLD_DEFAULT, "gtk_adjustment_clamp_page"));
    gint x = 0, y = 0;
    if (!clamp || !gtk_widget_translate_coordinates(row_widget, content, 0, 0, &x, &y) || y < 0) return;
    clamp(adjustment, y - px(2), y + gtk_widget_get_allocated_height(row_widget) + px(2));
}

// Every stop of the page, however it got the keyboard (arrows, Tab, letters, the way back). Run later: a page that
// was just built has no places yet.
inline void follow_focus(GtkWidget* content, GtkAdjustment* adjustment) {
    struct Follow { GtkWidget* content; GtkAdjustment* adjustment; };
    for (const Stop& stop : g.stops) {
        if (!gtk_widget_is_ancestor(stop.widget, content)) continue;
        g_signal_connect_data(stop.widget, "focus-in-event", reinterpret_cast<GCallback>(+[](GtkWidget* w, GdkEvent*, gpointer d) -> gboolean {
            const Follow f = *static_cast<Follow*>(d);
            later([f, w]() { into_view(f.content, f.adjustment, w); });
            return 0;
        }), new Follow{content, adjustment}, +[](gpointer d, void*) { delete static_cast<Follow*>(d); }, 0);
    }
}

// Fills the box with the page of g.page.
inline void build() {
    using menu_pages::Page;
    ++g.generation;
    g.stops.clear();
    g.zoom.clear();
    g.zoom_label = nullptr;
    g.tiles = 0;
    g.zoom_stop = -1;
    GList* old = gtk_container_get_children(as_container(g.box));
    for (GList* at = old; at; at = at->next) gtk_widget_destroy(static_cast<GtkWidget*>(at->data));
    g_list_free(old);

    const bool first = g.page == Page::First;
    int head_height = 0;
    if (first && menu_pages::has_header(g.m.spaces.size())) {
        gtk_box_pack_start(as_box(g.box), header(), 0, 0, 0);
        head_height = px(128) + px(8);
    }

    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    add_class(content, "menu-page");
    gtk_widget_set_size_request(content, px(336), -1);
    if (!first) {
        const std::string title = ui_i18n::say(menu_pages::page_title(g.page));
        GtkWidget* back = row("arrow-left", title, nullptr);
        add_class(back, "menu-back");
        accessible_name(back, ui_i18n::say(menu_pages::kBackName));
        gtk_widget_set_tooltip_text(back, ui_i18n::say(menu_pages::kBackName).c_str());
        const Page left = g.page;
        on_click(back, [left]() { later([left]() { show_page(Page::First, left); }); });
        gtk_box_pack_start(as_box(content), back, 0, 0, 0);
        add_stop(back, std::string());  // letters do not reach the way back
    }
    GtkWidget* grid = nullptr;
    int block = 0;
    std::string group;
    for (const menu_pages::Entry* e : menu_pages::layout(g.page, g.m.flags)) {
        const bool tile = first && menu_pages::is_tile(*e, g.m.flags);
        if (tile && !grid) {
            grid = gtk_grid_new();
            gtk_grid_set_row_spacing(reinterpret_cast<GtkGrid*>(grid), static_cast<guint>(px(4)));
            gtk_grid_set_column_spacing(reinterpret_cast<GtkGrid*>(grid), static_cast<guint>(px(4)));
            gtk_box_pack_start(as_box(content), grid, 0, 0, 0);
        }
        if (first && !tile && e->block != block) {
            block = e->block;
            GtkWidget* gap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
            gtk_widget_set_size_request(gap, -1, px(8));
            gtk_box_pack_start(as_box(content), gap, 0, 0, 0);
        }
        if (*e->group && group != e->group) {
            const auto items = g.m.items.find(e->id);
            if (items != g.m.items.end() && !items->second.empty()) {
                group = e->group;
                gtk_box_pack_start(as_box(content), label(ui_i18n::say(group), "menu-group-lbl"), 0, 0, 0);
            }
        }
        add_entry(content, *e, tile ? grid : nullptr);
    }

    GtkWidget* scroller = gtk_scrolled_window_new(nullptr, nullptr);
    auto* sw = reinterpret_cast<GtkScrolledWindow*>(scroller);
    gtk_scrolled_window_set_policy(sw, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(sw, 1);
    // Only the room below the menu button, so that the popup always hangs under it and never goes beside it: the
    // window minus the button's lower edge, the arrow (12), 16 of space, the popup's padding and line, and the header.
    const int room = g.m.window_height - g.m.button_bottom - 12 - px(16) - px(16) - 2 * px(1) - head_height - (head_height ? px(8) : 0);
    gtk_scrolled_window_set_max_content_height(sw, std::max(px(100), room));
    gtk_container_add(as_container(scroller), content);
    follow_focus(content, gtk_scrolled_window_get_vadjustment(sw));
    if (head_height) gtk_widget_set_margin_top(scroller, px(8));
    gtk_box_pack_start(as_box(g.box), scroller, 1, 1, 0);
    gtk_widget_show_all(g.box);
}

// `left`: the submenu that was left, for the focus on the way back.
inline void show_page(menu_pages::Page page, menu_pages::Page left) {
    if (!g.box) return;
    g.page = page;
    build();
    // The page comes in over 160ms (gtk_theme_css.hpp; not at all when motion is reduced).
    if (GList* kids = gtk_container_get_children(as_container(g.box))) {
        GList* last = kids;
        while (last->next) last = last->next;
        GtkWidget* shown = static_cast<GtkWidget*>(last->data);
        g_list_free(kids);
        add_class(shown, "menu-page-new");
        const unsigned generation = g.generation;
        later([shown, generation]() {
            if (generation == g.generation) gtk_style_context_remove_class(gtk_widget_get_style_context(shown), "menu-page-new");
        });
    }
    if (page != menu_pages::Page::First) {
        focus(g.stops.size() > 1 ? 1 : 0);
        return;
    }
    for (std::size_t i = 0; i < g.stops.size(); ++i)
        if (g.stops[i].submenu && g.stops[i].opens == left) { focus(static_cast<int>(i)); return; }
    focus(0);
}

inline void report_unbound() {
    for (const menu_pages::Entry& e : menu_pages::entries()) {
        if (e.kind == menu_pages::Kind::Submenu || e.kind == menu_pages::Kind::Zoom || g.m.items.count(e.id)) continue;
        debuglog::log("menu", std::string("no action for menu entry ") + e.id);
    }
    for (const menu_pages::ZoomPart& part : menu_pages::kZoomParts)
        if (!g.m.items.count(part.id)) debuglog::log("menu", std::string("no action for menu entry ") + part.id);
}

inline int handle_key(guint keyval, bool modified);

// A popup takes Escape for itself and closes, before the window's key handler sees it: here it goes back first.
inline void take_escape(GtkWidget* popover) {
    static GtkWidget* taken = nullptr;
    if (taken == popover) return;
    taken = popover;
    g_signal_connect_data(popover, "key-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent* event, gpointer) -> gboolean {
        guint keyval = 0;
        if (!gdk_event_get_keyval(event, &keyval) || keyval != 0xff1b) return 0;
        return handle_key(keyval, false) == 1;
    }), nullptr, nullptr, 0);
}

}  // namespace detail

// Fills `box` (inside `popover`) with the first page.
inline void open(GtkWidget* popover, GtkWidget* box, Model model) {
    using namespace detail;
    g.popover = popover;
    g.box = box;
    g.m = std::move(model);
    g.page = menu_pages::Page::First;
    take_escape(popover);
    if (g.m.developer) report_unbound();
    build();
}

// After the popup came up: the keyboard on the first tile.
inline void focus_first() { detail::focus(0); }

// A key of the window while the menu is open. 1: used; 0: for GTK (Tab, Space, Enter on the header); -1: not the menu's.
inline int key(guint keyval, bool modified) { return detail::handle_key(keyval, modified); }

namespace detail {
inline int handle_key(guint keyval, bool modified) {
    using menu_pages::Act;
    using menu_pages::Key;
    if (!g.popover || !gtk_widget_get_visible(g.popover) || modified) return -1;
    const bool up = keyval == 0xff52 || keyval == 0xff97, down = keyval == 0xff54 || keyval == 0xff99,
               left = keyval == 0xff51 || keyval == 0xff96, right = keyval == 0xff53 || keyval == 0xff98,
               enter = keyval == 0xff0d || keyval == 0xff8d, escape = keyval == 0xff1b;
    if (keyval == 0x20 || keyval == 0xff09 || keyval == 0xfe20) return 0;  // Space, Tab, Shift+Tab

    GtkWidget* top = gtk_widget_get_toplevel(g.popover);
    GtkWidget* focused = top ? gtk_window_get_focus(reinterpret_cast<GtkWindow*>(top)) : nullptr;
    int i = -1, zoom = -1;
    for (std::size_t k = 0; k < g.zoom.size(); ++k)
        if (g.zoom[k] == focused) { zoom = static_cast<int>(k); i = g.zoom_stop; }
    for (std::size_t k = 0; i < 0 && k < g.stops.size(); ++k)
        if (g.stops[k].widget == focused) i = static_cast<int>(k);

    if (!(up || down || left || right || enter || escape)) {
        static const auto unicode = reinterpret_cast<guint (*)(guint)>(dlsym(RTLD_DEFAULT, "gdk_keyval_to_unicode"));
        const guint typed = unicode ? unicode(keyval) : 0;
        if (typed <= 0x20) return -1;
        std::vector<std::string> labels;
        for (const Stop& s : g.stops) labels.push_back(s.label);
        const int to = menu_pages::jump_to_letter(labels, i, typed);
        if (to >= 0) focus(to);
        return 1;
    }
    if (zoom >= 0 && (left || right)) {  // among minus, the number and plus
        const int to = zoom + (right ? 1 : -1);
        if (to >= 0 && to < 3) gtk_widget_grab_focus(g.zoom[static_cast<std::size_t>(to)]);
        return 1;
    }
    const bool on_header = i < 0 && focused && gtk_widget_is_ancestor(focused, g.box);
    if (on_header && (enter || left || right)) return 0;

    const Key k = up ? Key::Up : down ? Key::Down : left ? Key::Left : right ? Key::Right : enter ? Key::Enter : Key::Escape;
    const bool in_submenu = g.page != menu_pages::Page::First;
    const bool on_submenu = i >= 0 && g.stops[static_cast<std::size_t>(i)].submenu;
    const auto step = menu_pages::on_key(k, i, g.tiles, static_cast<int>(g.stops.size()), in_submenu, on_submenu);
    switch (step.act) {
    case Act::Focus: focus(step.index); break;
    case Act::Activate:
    case Act::Open:
        if (focused && i >= 0) gtk_button_clicked(reinterpret_cast<GtkButton*>(focused));
        break;
    case Act::Back: {
        const menu_pages::Page from = g.page;
        later([from]() { show_page(menu_pages::Page::First, from); });
        break;
    }
    case Act::Close:
        if (g.m.close) g.m.close();
        if (g.m.to_button) g.m.to_button();
        break;
    case Act::None: break;
    }
    return 1;
}
}  // namespace detail

}  // namespace horeyeus::menu_pages_gtk
