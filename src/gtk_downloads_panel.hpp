#pragma once
// The list under the download button (by roman a. s. arco), GTK side, Linux only. It draws downloads_panel::Row values
// and reports every press through Host; it knows nothing about the browser. One list at a time.

#include "gtk_downloads_panel_api.hpp"
#include "gtk_icons.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <dlfcn.h>

extern "C" {
const gchar* gtk_widget_get_name(GtkWidget* widget);
gboolean gtk_widget_get_sensitive(GtkWidget* widget);
void gtk_widget_get_preferred_height(GtkWidget* widget, gint* minimum_height, gint* natural_height);
void gtk_container_set_focus_vadjustment(GtkContainer* container, GtkAdjustment* adjustment);
void* gtk_gesture_multi_press_new(GtkWidget* widget);
void gtk_gesture_single_set_button(void* gesture, guint button);
void gtk_event_controller_set_propagation_phase(void* controller, int phase);
GdkEvent* gtk_get_current_event(void);
GtkWidget* gtk_get_event_widget(GdkEvent* event);
void gdk_event_free(GdkEvent* event);
}

namespace horeyeus::gtk_downloads_panel {
namespace detail {

inline constexpr gint64 kShownFor = 5000000;  // microseconds: opened by itself, and again after the pointer left

enum class Kind { Act, Ask, Anyway, Back };

struct Press {
    std::string id, label, message;
    Kind kind = Kind::Act;
};

struct Line {
    downloads_panel::Row row;
    GtkWidget *box = nullptr, *name = nullptr, *text = nullptr, *bar = nullptr, *buttons = nullptr;
    std::vector<GtkWidget*> pressable;  // the buttons, left to right
    bool asking = false;                // the question before a file that can run is opened
};

struct State {
    Host host;
    GtkWidget *pop = nullptr, *anchor = nullptr, *window = nullptr, *content = nullptr, *scroll = nullptr, *list = nullptr,
              *empty = nullptr, *all = nullptr, *clear = nullptr;
    std::vector<std::unique_ptr<Line>> lines;  // as shown, top first
    bool by_itself = false;
    guint timer = 0;
    gint64 until = 0;
    gulong key_handler = 0;
    void* gesture = nullptr;
};
inline State g;

inline std::string say(const std::string& text) { return ui_i18n::say(text); }

inline void add_class(GtkWidget* w, const char* name) { gtk_style_context_add_class(gtk_widget_get_style_context(w), name); }

inline bool inside(GtkWidget* widget, GtkWidget* box) {
    return widget && box && (widget == box || gtk_widget_is_ancestor(widget, box));
}

inline GtkWidget* focused() { return g.window ? gtk_window_get_focus(reinterpret_cast<GtkWindow*>(g.window)) : nullptr; }

inline void set_accessible_name(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto set_name = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (!accessible || !set_name) return;
    if (gpointer a = accessible(widget)) set_name(a, name.c_str());
}

inline GtkWidget* label(const std::string& text, const char* css_class) {
    GtkWidget* l = gtk_label_new(text.c_str());
    if (css_class) add_class(l, css_class);
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(l), 0.0f);
    return l;
}

// A label that takes the width it gets and never asks for more: 2 = cut in the middle, 3 = at the end.
inline void cut(GtkWidget* l, int where) {
    auto* lb = reinterpret_cast<GtkLabel*>(l);
    gtk_label_set_line_wrap(lb, 0);
    gtk_label_set_ellipsize(lb, where);
    gtk_label_set_max_width_chars(lb, 1);
}

// ==================== CLOSING ====================
inline void forget() {
    if (g.timer) g_source_remove(g.timer);
    if (g.key_handler) g_signal_handler_disconnect(g.window, g.key_handler);
    if (g.gesture) {  // not at once: it may be the one that is calling
        g_idle_add(+[](gpointer p) -> gboolean {
            g_object_unref(p);
            return 0;
        }, g.gesture);
    }
    if (g.anchor) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(g.anchor), "panel-active");
        g_object_unref(g.anchor);
    }
    if (g.window) g_object_unref(g.window);
    g = State{};
}

inline void close() {
    if (!g.pop) return;
    GtkWidget* pop = g.pop;
    g_object_ref(pop);
    forget();
    gtk_popover_popdown(reinterpret_cast<GtkPopover*>(pop));
    g_idle_add(+[](gpointer p) -> gboolean {
        gtk_widget_destroy(static_cast<GtkWidget*>(p));
        g_object_unref(p);
        return 0;
    }, pop);
}

// ==================== ROWS ====================
inline Line* line_of(const std::string& id) {
    for (const auto& l : g.lines)
        if (l->row.id == id) return l.get();
    return nullptr;
}

inline Press* press_of(GtkWidget* button) { return static_cast<Press*>(g_object_get_data(button, "dl-press")); }

inline bool focus_button(const std::vector<GtkWidget*>& buttons) {
    for (GtkWidget* b : buttons)
        if (gtk_widget_get_sensitive(b)) {
            gtk_widget_grab_focus(b);
            return true;
        }
    return false;
}

inline void focus_first() {
    for (const auto& l : g.lines)
        if (focus_button(l->pressable)) return;
    if (g.all) gtk_widget_grab_focus(g.all);
}

inline void pressed(GtkButton* button, gpointer);

inline GtkWidget* make_button(const Press& p) {
    GtkWidget* b = gtk_button_new_with_label(say(p.label).c_str());
    add_class(b, "plain-btn");
    if (p.kind == Kind::Anyway) add_class(b, "dl-anyway");
    gtk_widget_set_focus_on_click(b, 0);  // a click in the list leaves the keyboard where it is
    g_object_set_data_full(b, "dl-press", new Press(p), +[](gpointer d) { delete static_cast<Press*>(d); });
    horeyeus_signal_connect(b, "clicked", reinterpret_cast<GCallback>(pressed), nullptr);
    return b;
}

// Makes the widgets of a row say what its values say; a button that stays keeps its widget and with it the focus.
inline void render(Line& l) {
    const downloads_panel::Row& r = l.row;
    const gchar* shown = gtk_label_get_text(reinterpret_cast<GtkLabel*>(l.name));
    if (!shown || r.name != shown) {
        gtk_label_set_text(reinterpret_cast<GtkLabel*>(l.name), r.name.c_str());
        gtk_widget_set_tooltip_text(l.name, r.name.c_str());
        set_accessible_name(l.bar, say("Progress of " + r.name));
    }

    const std::string text = l.asking ? say(kRunnableWarning) : r.line;
    auto* tl = reinterpret_cast<GtkLabel*>(l.text);
    const gchar* old = gtk_label_get_text(tl);
    if (!old || text != old) {
        gtk_label_set_text(tl, text.c_str());
        gtk_widget_set_tooltip_text(l.text, text.c_str());
    }
    GtkStyleContext* sc = gtk_widget_get_style_context(l.text);
    if (l.asking) {
        gtk_style_context_add_class(sc, "dl-ask");
        gtk_label_set_ellipsize(tl, 0);
        gtk_label_set_line_wrap(tl, 1);
        gtk_label_set_max_width_chars(tl, 36);
    } else {
        gtk_style_context_remove_class(sc, "dl-ask");
        cut(l.text, 3);
    }
    gtk_widget_set_visible(l.text, !text.empty());

    const bool has_bar = r.running || r.percent >= 0;
    if (has_bar) {
        gtk_progress_bar_set_fraction(reinterpret_cast<GtkProgressBar*>(l.bar), std::clamp(r.percent, 0, 100) / 100.0);
        if (r.running) gtk_style_context_remove_class(gtk_widget_get_style_context(l.bar), "dl-still");
        else add_class(l.bar, "dl-still");
    }
    gtk_widget_set_visible(l.bar, has_bar);

    std::vector<Press> want;
    if (l.asking) {
        want.push_back({r.id, "Open anyway", "download-open:" + r.id, Kind::Anyway});
        want.push_back({r.id, "Cancel", std::string(), Kind::Back});
    } else {
        for (const auto& b : r.buttons)
            want.push_back({r.id, b.label, b.message, r.warn && b.message.rfind("download-open:", 0) == 0 ? Kind::Ask : Kind::Act});
    }
    GtkWidget* focus = focused();
    std::vector<GtkWidget*> next, before = l.pressable;
    bool changed = false;
    for (const Press& p : want) {
        GtkWidget* kept = nullptr;
        for (GtkWidget*& b : before) {
            const Press* was = b ? press_of(b) : nullptr;
            if (was && was->label == p.label && was->message == p.message && was->kind == p.kind) {
                kept = b;
                b = nullptr;
                break;
            }
        }
        if (!kept) {
            kept = make_button(p);
            gtk_box_pack_start(reinterpret_cast<GtkBox*>(l.buttons), kept, 0, 0, 0);
            gtk_widget_show(kept);
            changed = true;
        }
        set_accessible_name(kept, say(p.label) + ": " + r.name);
        next.push_back(kept);
    }
    bool lost = false;
    l.pressable = next;  // before destroying: nothing may find a button that is going away
    for (GtkWidget* b : before) {
        if (!b) continue;
        lost = lost || b == focus;
        changed = true;
        gtk_widget_destroy(b);
    }
    for (size_t i = 0; i < next.size(); ++i) {
        gtk_box_reorder_child(reinterpret_cast<GtkBox*>(l.buttons), next[i], static_cast<gint>(i));
        const Press* p = press_of(next[i]);
        if (changed) gtk_widget_set_sensitive(next[i], p->kind != Kind::Act || !p->message.empty());
    }
    gtk_widget_set_visible(l.buttons, !next.empty());
    if (lost && !focus_button(l.pressable)) focus_first();
}

// After a press the button waits until its row changes, at most four seconds.
inline void hold(GtkWidget* button) {
    gtk_widget_set_sensitive(button, 0);
    g_object_ref(button);
    g_timeout_add(4000, +[](gpointer p) -> gboolean {
        auto* b = static_cast<GtkWidget*>(p);
        gtk_widget_set_sensitive(b, 1);
        g_object_unref(b);
        return 0;
    }, button);
}

inline void pressed(GtkButton* button, gpointer) {
    auto* w = reinterpret_cast<GtkWidget*>(button);
    const Press p = *press_of(w);  // a copy: the button may go away below
    Line* l = line_of(p.id);
    if (!l) return;
    const auto act = g.host.act;
    if (p.kind == Kind::Ask || p.kind == Kind::Back) {
        l->asking = p.kind == Kind::Ask;
        render(*l);
        // Asking: the keyboard goes to "Cancel". Taken back: to "Open".
        GtkWidget* to = l->asking ? l->pressable.back() : l->pressable.front();
        gtk_widget_grab_focus(to);
        return;
    }
    if (p.message.empty()) return;
    if (p.kind == Kind::Anyway) {
        const bool had = focused() == w;
        l->asking = false;
        render(*l);
        if (!l->pressable.empty()) {
            if (had) gtk_widget_grab_focus(l->pressable.front());
            hold(l->pressable.front());
        }
    } else {
        hold(w);
    }
    if (act) act(p.message);  // last: it may redraw the list
}

inline std::unique_ptr<Line> make_line(const downloads_panel::Row& row) {
    auto l = std::make_unique<Line>();
    l->row = row;
    l->box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    add_class(l->box, "dl-item");
    GtkWidget* icon = gtk_icons::make("file-text", false, 18);
    add_class(icon, "icon-sm");
    gtk_widget_set_valign(icon, GTK_ALIGN_START);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(l->box), icon, 0, 0, 0);
    GtkWidget* column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    add_class(column, "dl-text");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(l->box), column, 1, 1, 0);
    l->name = label("", "dl-name");
    cut(l->name, 2);  // the ending of the name stays
    l->text = label("", "menu-key");
    add_class(l->text, "dl-gap");
    l->bar = gtk_progress_bar_new();
    add_class(l->bar, "dl-gap");
    l->buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    add_class(l->buttons, "dl-gap");
    add_class(l->buttons, "dl-buttons");
    for (GtkWidget* part : {l->name, l->text, l->bar, l->buttons})
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(column), part, 0, 0, 0);
    gtk_widget_show_all(l->box);
    return l;
}

// The list scrolls from 400 on, or earlier so that 16 px of the window stay free below it.
inline void fit() {
    gint min_w = 0, nat_w = 0, min_h = 0, all_h = 0, list_h = 0;
    gtk_widget_get_preferred_width(g.content, &min_w, &nat_w);
    const double scale = std::clamp(min_w / 368.0, 0.75, 2.0);  // the CSS width and margins are scaled
    gtk_widget_get_preferred_height(g.content, &min_h, &all_h);
    gtk_widget_get_preferred_height(g.scroll, &min_h, &list_h);
    gint x = 0, y = 0;
    int room = static_cast<int>(std::lround(400 * scale));
    if (gtk_widget_translate_coordinates(g.anchor, g.window, 0, gtk_widget_get_allocated_height(g.anchor), &x, &y))
        room = std::min(room, gtk_widget_get_allocated_height(g.window) - y - (all_h - list_h) -
                                  static_cast<int>(std::lround(32 * scale)));  // 16 free, 16 padding of the popover
    gtk_scrolled_window_set_max_content_height(reinterpret_cast<GtkScrolledWindow*>(g.scroll),
                                               std::max(room, static_cast<int>(std::lround(80 * scale))));
}

inline void fill(const std::vector<downloads_panel::Row>& rows) {
    GtkWidget* focus = focused();
    bool lost = false;
    for (size_t i = 0; i < g.lines.size();) {
        const std::string& id = g.lines[i]->row.id;
        if (std::any_of(rows.begin(), rows.end(), [&id](const downloads_panel::Row& r) { return r.id == id; })) {
            ++i;
            continue;
        }
        lost = lost || inside(focus, g.lines[i]->box);
        GtkWidget* box = g.lines[i]->box;
        g.lines.erase(g.lines.begin() + static_cast<std::ptrdiff_t>(i));
        gtk_widget_destroy(box);
    }
    // A row that is shown keeps its place; a new one goes where rows() put it.
    for (size_t i = 0; i < rows.size(); ++i) {
        const downloads_panel::Row& r = rows[i];
        if (Line* l = line_of(r.id)) {
            l->row = r;
            l->asking = l->asking && r.warn;
            render(*l);
            continue;
        }
        const size_t at = std::min(i, g.lines.size());
        auto made = make_line(r);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(g.list), made->box, 0, 0, 0);
        gtk_box_reorder_child(reinterpret_cast<GtkBox*>(g.list), made->box, static_cast<gint>(at));
        Line& line = *made;
        g.lines.insert(g.lines.begin() + static_cast<std::ptrdiff_t>(at), std::move(made));
        render(line);
    }
    const bool none = g.lines.empty();
    const bool can = !none && downloads_panel::can_clear(rows);
    gtk_widget_set_visible(g.empty, none);
    gtk_widget_set_visible(g.clear, !none);
    gtk_widget_set_sensitive(g.clear, can);
    if (lost) focus_first();
    else if (!can && focus == g.clear) gtk_widget_grab_focus(g.all);
}

// ==================== KEYBOARD AND POINTER ====================
// Up and Down go from row to row, Left and Right within one; Tab takes every button (GTK's own).
inline bool arrow(guint keyval) {
    const bool up = keyval == GDK_KEY_Up, down = keyval == GDK_KEY_Down, left = keyval == GDK_KEY_Left;
    if (!up && !down && !left && keyval != GDK_KEY_Right) return false;
    std::vector<std::vector<GtkWidget*>> rows;
    for (const auto& l : g.lines) {
        std::vector<GtkWidget*> row;
        for (GtkWidget* b : l->pressable)
            if (gtk_widget_get_sensitive(b)) row.push_back(b);
        if (!row.empty()) rows.push_back(std::move(row));
    }
    rows.push_back({g.all});
    if (gtk_widget_get_visible(g.clear) && gtk_widget_get_sensitive(g.clear)) rows.push_back({g.clear});
    GtkWidget* focus = focused();
    for (size_t y = 0; y < rows.size(); ++y) {
        for (size_t x = 0; x < rows[y].size(); ++x) {
            if (rows[y][x] != focus) continue;
            size_t to_y = y, to_x = x;
            if (up && y > 0) --to_y;
            if (down && y + 1 < rows.size()) ++to_y;
            if (left && x > 0) --to_x;
            if (!up && !down && !left && x + 1 < rows[y].size()) ++to_x;
            gtk_widget_grab_focus(rows[to_y][std::min(to_x, rows[to_y].size() - 1)]);
            return true;
        }
    }
    focus_first();
    return true;
}

// Asked of the window: a popover's own answer can be in the window's coordinates (Wayland), and then the window's upper
// left corner, where GTK also puts a pointer that is away, counts as the list.
inline bool pointer_over() {
    gint wx = -1, wy = -1, x = -1, y = -1;
    gtk_widget_get_pointer(g.window, &wx, &wy);
    return gtk_widget_translate_coordinates(g.window, g.pop, wx, wy, &x, &y) && x >= 0 && y >= 0 &&
           x < gtk_widget_get_allocated_width(g.pop) && y < gtk_widget_get_allocated_height(g.pop);
}

// A list that opened by itself is not modal: it closes after five seconds, on a click elsewhere, and on a key that
// is not for it.
inline void watch() {
    g.until = g_get_monotonic_time() + kShownFor;
    g.timer = g_timeout_add(250, +[](gpointer) -> gboolean {
        const gint64 now = g_get_monotonic_time();
        if (pointer_over() || inside(focused(), g.pop)) g.until = now + kShownFor;
        if (now < g.until) return 1;
        g.timer = 0;  // this one ends by returning 0
        close();
        return 0;
    }, nullptr);
    g.key_handler = horeyeus_signal_connect(g.window, "key-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent* ev, gpointer) -> gboolean {
        guint keyval = 0;
        gdk_event_get_keyval(ev, &keyval);
        if (keyval == GDK_KEY_Escape) {
            close();
            return 1;
        }
        const bool modifier = (keyval >= 0xffe1 && keyval <= 0xffee) || keyval == 0xfe03;  // Shift .. Hyper, AltGr
        if (!modifier && !inside(focused(), g.pop)) close();
        return 0;
    }), nullptr);
    g.gesture = gtk_gesture_multi_press_new(g.window);
    gtk_gesture_single_set_button(g.gesture, 0);  // every button
    gtk_event_controller_set_propagation_phase(g.gesture, 1 /* GTK_PHASE_CAPTURE */);
    horeyeus_signal_connect(g.gesture, "pressed", reinterpret_cast<GCallback>(+[](void*, gint, double, double, gpointer) {
        GdkEvent* ev = g.pop ? gtk_get_current_event() : nullptr;
        if (!ev) return;
        GtkWidget* hit = gtk_get_event_widget(ev);
        gdk_event_free(ev);
        // The download button closes by its own press; the menu button (the stand-in) does not.
        const bool own_button = std::strcmp(gtk_widget_get_name(g.anchor), "menu-btn") != 0 && inside(hit, g.anchor);
        if (hit && !inside(hit, g.pop) && !own_button) close();
    }), nullptr);
}

// The button, or the menu button beside it when the button is hidden for lack of room.
inline GtkWidget* anchor_for(GtkWidget* button) {
    if (!button || gtk_widget_get_visible(button)) return button;
    GtkWidget* parent = gtk_widget_get_parent(button);
    if (!parent) return nullptr;
    GtkWidget* menu = nullptr;
    GList* children = gtk_container_get_children(reinterpret_cast<GtkContainer*>(parent));
    for (GList* c = children; c; c = c->next) {
        auto* w = static_cast<GtkWidget*>(c->data);
        if (gtk_widget_get_visible(w) && std::strcmp(gtk_widget_get_name(w), "menu-btn") == 0) menu = w;
    }
    g_list_free(children);
    return menu;
}

inline GtkWidget* foot_button(const char* icon, const char* text, GCallback on_click) {
    GtkWidget* b = gtk_button_new();
    add_class(b, "menu-row");
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget* picture = gtk_icons::make(icon, false, 18);
    add_class(picture, "icon-sm");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(row), picture, 0, 0, 0);
    GtkWidget* words = label(say(text), "dl-text");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(row), words, 1, 1, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(b), row);
    gtk_widget_set_focus_on_click(b, 0);
    set_accessible_name(b, say(text));
    horeyeus_signal_connect(b, "clicked", on_click, nullptr);
    return b;
}

inline void open(GtkWidget* button, const Host& host, const std::vector<downloads_panel::Row>& rows, bool by_itself) {
    close();
    GtkWidget* anchor = anchor_for(button);
    if (!anchor) return;
    g.host = host;
    g.by_itself = by_itself;
    g.anchor = anchor;
    g.window = gtk_widget_get_toplevel(anchor);
    g_object_ref(g.anchor);
    g_object_ref(g.window);
    g.pop = gtk_popover_new(anchor);
    gtk_widget_set_name(g.pop, "downloads-pop");
    add_class(g.pop, "menu-popover");
    auto* pop = reinterpret_cast<GtkPopover*>(g.pop);
    gtk_popover_set_position(pop, GTK_POS_BOTTOM);
    gtk_popover_set_modal(pop, by_itself ? 0 : 1);

    g.content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    add_class(g.content, "dl-box");
    auto add = [](GtkWidget* w) { gtk_box_pack_start(reinterpret_cast<GtkBox*>(g.content), w, 0, 0, 0); };
    add(label(say("Downloads"), "menu-group-lbl"));

    g.scroll = gtk_scrolled_window_new(nullptr, nullptr);
    auto* scroll = reinterpret_cast<GtkScrolledWindow*>(g.scroll);
    gtk_scrolled_window_set_policy(scroll, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(scroll, 1);
    gtk_scrolled_window_set_propagate_natural_height(scroll, 1);
    g.list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_set_focus_vadjustment(reinterpret_cast<GtkContainer*>(g.list), gtk_scrolled_window_get_vadjustment(scroll));
    g.empty = label(say("No downloads in this list."), "menu-key");
    add_class(g.empty, "dl-empty");
    gtk_label_set_line_wrap(reinterpret_cast<GtkLabel*>(g.empty), 1);
    gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(g.empty), 36);
    gtk_box_pack_end(reinterpret_cast<GtkBox*>(g.list), g.empty, 0, 0, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(g.scroll), g.list);
    add(g.scroll);
    add(gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    g.all = foot_button("download", "All downloads", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        const auto all_downloads = g.host.all_downloads;
        close();
        if (all_downloads) all_downloads();
    }));
    add(g.all);
    g.clear = foot_button("trash", "Clear finished", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        const auto act = g.host.act;
        if (act) act(downloads_panel::kClearMessage);
    }));
    add(g.clear);

    // Esc and a click elsewhere on a modal list, or an anchor that disappears.
    for (const char* signal : {"closed", "hide"})
        horeyeus_signal_connect(g.pop, signal, reinterpret_cast<GCallback>(+[](GtkWidget* w, gpointer) {
            if (w == g.pop) close();
        }), nullptr);
    horeyeus_signal_connect(g.pop, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* w, gpointer) {
        if (w == g.pop) forget();
    }), nullptr);
    horeyeus_signal_connect(g.pop, "key-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent* ev, gpointer) -> gboolean {
        guint keyval = 0;
        gdk_event_get_keyval(ev, &keyval);
        if (keyval == GDK_KEY_Escape) {
            close();
            return 1;
        }
        return arrow(keyval) ? 1 : 0;
    }), nullptr);

    gtk_container_add(reinterpret_cast<GtkContainer*>(g.pop), g.content);
    gtk_widget_show_all(g.content);
    fill(rows);
    fit();
    if (std::strcmp(gtk_widget_get_name(anchor), "menu-btn") != 0) add_class(anchor, "panel-active");
    gtk_popover_popup(pop);
    if (by_itself) watch();
    else focus_first();
}

}  // namespace detail

// A press of the download button: opens the list with the keyboard in it, or closes it.
inline void toggle(GtkWidget* button, const Host& host, const std::vector<downloads_panel::Row>& rows) {
    if (!button) return;
    if (detail::g.pop) {
        const bool same = detail::g.window == gtk_widget_get_toplevel(button);
        detail::close();
        if (same) return;
    }
    detail::open(button, host, rows, false);
}

// A download started: the list shows it for five seconds without taking the keyboard.
inline void started(GtkWidget* button, const Host& host, const std::vector<downloads_panel::Row>& rows) {
    if (!button) return;
    if (detail::g.pop && detail::g.window == gtk_widget_get_toplevel(button)) {
        update(rows);
        if (detail::g.by_itself) detail::g.until = g_get_monotonic_time() + detail::kShownFor;
        return;
    }
    detail::open(button, host, rows, true);
}

inline void update(const std::vector<downloads_panel::Row>& rows) {
    if (!detail::g.pop) return;
    detail::fill(rows);
    detail::fit();
}

inline bool is_open() { return detail::g.pop != nullptr; }

inline void dismiss() { detail::close(); }

}  // namespace horeyeus::gtk_downloads_panel
