#pragma once
// Workspaces, the GTK side (by roman a. s. arco): the button at the start of the tab strip, its list and the question
// before a workspace with tabs is deleted. Included by browser_ui.cpp only. Nothing here knows about tabs: what is
// counted, shown, added or removed goes through the Host. A name is the user's own text: always plain, never markup.

#include "gtk_icons.hpp"
#include "gtk_webkit_abi.hpp"
#include "ui_i18n.hpp"
#include "workspaces.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include <dlfcn.h>

namespace horeyeus::workspaces_gtk {

struct Host {
    std::function<workspaces::Workspaces&()> model;
    std::function<std::size_t(int)> tabs;
    std::function<void(int)> show;
    std::function<int()> add;          // a new workspace with a new tab, shown; 0 when full
    std::function<void(int)> remove;   // asks if needed
    std::function<void()> changed;     // after rename or colour
};

// "Main" alone is the main profile in the translations, another word in some languages: the first workspace has its own entry.
inline std::string main_name() {
    const std::string key = "Main (workspace)", said = ui_i18n::say(key);
    return said == key ? "Main" : said;
}
inline std::string label(const workspaces::Workspace& w) { return w.name.empty() ? main_name() : w.name; }

namespace detail {

inline constexpr const char* kColourNames[] = {"Violet", "Green", "Blue", "Rose", "Amber"};
inline constexpr int kColours = 5;

enum class Kind { None, Row, More, Rename, Colour, Delete, New, Entry };
struct Stop { GtkWidget* widget; Kind kind; int id; int index; };
struct Act { Kind kind; int id; int index; };

struct State {
    Host host;
    GtkWidget *button = nullptr, *icon = nullptr, *name = nullptr, *arrow = nullptr;
    int mode = 0;  // 0: name up to 16, 1: up to 8, 2: no name
    bool vertical = false;
    double scale = 1.0;
    GtkWidget *pop = nullptr, *scroller = nullptr, *box = nullptr, *entry = nullptr;
    std::vector<std::vector<Stop>> lines;              // what Up and Down walk through
    std::vector<std::pair<int, GtkWidget*>> mores;     // id and its "More" button
    int more = 0, rename = 0, hot = 0;                 // workspace ids; 0: none
    std::string typed;                                 // the field's text, kept while the list is built again
    bool typed_set = false;
    std::string signature;                             // what the list shows
};
inline State g;
inline unsigned g_generation = 0;

inline void add_class(GtkWidget* w, const char* name) { gtk_style_context_add_class(gtk_widget_get_style_context(w), name); }
inline void remove_class(GtkWidget* w, const char* name) { gtk_style_context_remove_class(gtk_widget_get_style_context(w), name); }
inline GtkBox* as_box(GtkWidget* w) { return reinterpret_cast<GtkBox*>(w); }
inline GtkContainer* as_container(GtkWidget* w) { return reinterpret_cast<GtkContainer*>(w); }
inline int scaled(int base) { return static_cast<int>(base * g.scale + 0.5); }

inline void set_accessible_name(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto rename = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (gpointer a = accessible ? accessible(widget) : nullptr; a && rename) rename(a, name.c_str());
}

// Runs after the signal that is running now, so that a handler may destroy its own row. Dropped once the window goes.
inline void later(std::function<void()> what) {
    struct Job { std::function<void()> what; unsigned generation; };
    g_idle_add(+[](gpointer data) -> gboolean {
        Job* job = static_cast<Job*>(data);
        if (job->generation == g_generation) job->what();
        delete job;
        return 0;
    }, new Job{std::move(what), g_generation});
}

// At most `chars` signs (UTF-8 code points), then "…".
inline std::string clipped(const std::string& text, int chars) {
    int seen = 0;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if ((static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) continue;
        if (seen++ == chars) return text.substr(0, at) + "…";
    }
    return text;
}

inline std::string tab_words(std::size_t n) { return ui_i18n::say(n == 1 ? std::string("1 tab") : std::to_string(n) + " tabs"); }

inline bool shown() { return g.button && gtk_widget_get_visible(g.button); }

inline GtkWidget* text_label(const std::string& text) {
    GtkWidget* l = gtk_label_new(text.c_str());
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(l), 0.0f);
    return l;
}

inline GtkWidget* icon(const char* name, int size) {
    GtkWidget* i = gtk_icons::make(name, false, size);
    add_class(i, "icon-sm");
    return i;
}

inline GtkWidget* dot(int colour, const char* size) {
    GtkWidget* d = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    add_class(d, "ws-dot");
    add_class(d, size);
    add_class(d, ("ws-" + std::to_string(colour >= 0 && colour < kColours ? colour : 0)).c_str());
    gtk_widget_set_halign(d, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(d, GTK_ALIGN_CENTER);
    return d;
}

// ==================== THE BUTTON ====================
inline void update_button() {
    if (!g.button || !g.host.model) return;
    workspaces::Workspaces& model = g.host.model();
    const auto* now = model.find(model.current());
    if (model.count() < 2 || !now) {
        gtk_widget_hide(g.button);
        return;
    }
    const std::string name = label(*now);
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(g.name), clipped(name, g.mode == 1 ? 8 : 16).c_str());
    gtk_widget_set_visible(g.name, g.mode != 2);
    const std::size_t n = g.host.tabs ? g.host.tabs(now->id) : 0;
    const std::string words = ui_i18n::say("Workspace " + name + ", " + (n == 1 ? std::string("1 tab") : std::to_string(n) + " tabs") +
                                           ". Change workspace");
    gtk_widget_set_tooltip_text(g.button, g.pop ? nullptr : words.c_str());  // it would cover the open list
    set_accessible_name(g.button, words);
    gtk_widget_show(g.button);
}

// ==================== THE LIST ====================
inline void rebuild(const Stop* want);
inline void update_list(bool force);

inline Stop focused() {
    GtkWidget* top = g.pop ? gtk_widget_get_toplevel(g.pop) : nullptr;
    GtkWidget* focus = top ? gtk_window_get_focus(reinterpret_cast<GtkWindow*>(top)) : nullptr;
    if (focus)
        for (const auto& line : g.lines)
            for (const Stop& s : line)
                if (s.widget == focus) return s;
    return {nullptr, Kind::None, 0, 0};
}

inline void update_mores() {
    const Stop at = focused();
    for (const auto& [id, button] : g.mores)
        gtk_widget_set_opacity(button, id == g.hot || id == g.more || (at.id == id && (at.kind == Kind::Row || at.kind == Kind::More)) ? 1.0 : 0.0);
}

// The keyboard goes to the stop of this kind; else to its row, else to the first one.
inline void focus_stop(Kind kind, int id, int index) {
    GtkWidget *same = nullptr, *row = nullptr;
    for (const auto& line : g.lines)
        for (const Stop& s : line) {
            if (s.kind == kind && s.id == id && (kind != Kind::Colour || s.index == index)) same = s.widget;
            if (s.kind == Kind::Row && s.id == id) row = s.widget;
        }
    GtkWidget* to = same ? same : row ? row : g.lines.empty() ? nullptr : g.lines.front().front().widget;
    if (!to) return;
    gtk_widget_grab_focus(to);
    // A field takes all its text with the focus; one that was typed in keeps the caret at the end.
    if (to == g.entry && g.typed_set) gtk_editable_select_region(reinterpret_cast<GtkEditable*>(g.entry), -1, -1);
    update_mores();
}

inline void set_more(int id, Kind focus) {
    g.more = id;
    const Stop want{nullptr, focus, id, 0};
    rebuild(&want);
}

inline void start_rename(int id) {
    g.rename = id;
    g.typed_set = false;
    g.more = 0;
    const Stop want{nullptr, Kind::Entry, id, 0};
    rebuild(&want);
}

inline void end_rename(bool save) {
    const int id = g.rename;
    if (!id || !g.entry) return;
    const std::string text = gtk_entry_get_text(reinterpret_cast<GtkEntry*>(g.entry));
    g.rename = 0;
    g.typed_set = false;
    bool changed = false;
    if (save && g.host.model) {
        workspaces::Workspaces& model = g.host.model();
        const auto* w = model.find(id);
        // Unchanged "Main" is not written down: it goes on following the language.
        if (w && !text.empty() && text != label(*w)) changed = model.rename(id, text);
    }
    const Stop want{nullptr, Kind::Row, id, 0};
    rebuild(&want);
    if (changed) {
        update_button();
        if (g.host.changed) g.host.changed();
    }
}

inline void close_list_now();
inline void open_now(int rename_id);

inline void choose(Act a) {
    if (!g.pop || !g.host.model) return;
    switch (a.kind) {
    case Kind::Row: {
        const bool current = g.host.model().current() == a.id;
        close_list_now();
        const auto show = g.host.show;
        if (!current && show) show(a.id);
        break;
    }
    case Kind::More: set_more(g.more == a.id ? 0 : a.id, Kind::More); break;
    case Kind::Rename: start_rename(a.id); break;
    case Kind::Colour: {
        g.host.model().set_colour(a.id, a.index);
        const auto changed = g.host.changed;
        if (changed) changed();
        update_button();
        const Stop want{nullptr, Kind::Colour, a.id, a.index};
        if (g.pop) rebuild(&want);
        break;
    }
    case Kind::Delete: {
        if (g.host.model().count() < 2) return;
        close_list_now();
        const auto remove = g.host.remove;
        if (remove) remove(a.id);
        break;
    }
    case Kind::New: {
        close_list_now();
        const auto add = g.host.add;
        const int id = add ? add() : 0;
        if (!id) break;
        update_button();
        // Later again: the new tab takes the keyboard first, and that would close the list.
        later([id]() { open_now(id); });
        break;
    }
    default: break;
    }
}

inline void on_click(GtkWidget* button, Kind kind, int id, int index = 0) {
    g_signal_connect_data(button, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
        const Act a = *static_cast<Act*>(d);
        later([a]() { choose(a); });
    }), new Act{kind, id, index}, +[](gpointer d, void*) { delete static_cast<Act*>(d); }, 0);
}

// "More" shows while the pointer or the keyboard is on its row.
inline void watch_row(GtkWidget* w, int id) {
    gpointer data = reinterpret_cast<gpointer>(static_cast<std::intptr_t>(id));
    horeyeus_signal_connect(w, "enter-notify-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
        g.hot = static_cast<int>(reinterpret_cast<std::intptr_t>(d));
        update_mores();
        return 0;
    }), data);
    horeyeus_signal_connect(w, "leave-notify-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        g.hot = 0;
        update_mores();
        return 0;
    }), data);
    for (const char* signal : {"focus-in-event", "focus-out-event"})
        horeyeus_signal_connect(w, signal, reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
            later([]() { update_mores(); });
            return 0;
        }), data);
}

// A row of the popup: icon or dot, words, and at the right a key or a count.
inline GtkWidget* menu_row(GtkWidget* lead, const std::string& words, const std::string& right) {
    GtkWidget* b = gtk_button_new();
    add_class(b, "menu-row");
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    if (lead) gtk_box_pack_start(as_box(line), lead, 0, 0, 0);
    gtk_box_pack_start(as_box(line), text_label(words), 1, 1, 0);
    if (!right.empty()) {
        GtkWidget* r = text_label(right);
        add_class(r, "menu-key");
        gtk_box_pack_start(as_box(line), r, 0, 0, 0);
    }
    gtk_container_add(as_container(b), line);
    return b;
}

inline std::string signature_of() {
    workspaces::Workspaces& model = g.host.model();
    std::string s = std::to_string(model.current()) + (model.can_add() ? "+" : "-");
    for (const auto& w : model.list())
        s += "\n" + std::to_string(w.id) + " " + std::to_string(w.colour) + " " +
             std::to_string(g.host.tabs ? g.host.tabs(w.id) : 0) + " " + label(w);
    return s;
}

inline void rebuild(const Stop* want) {
    if (!g.pop || !g.box || !g.host.model) return;
    Stop back = want ? *want : focused();
    if (g.entry && g.rename) {
        g.typed = gtk_entry_get_text(reinterpret_cast<GtkEntry*>(g.entry));
        g.typed_set = true;
    }
    // Where the focused row stood: a workspace that went gives the keyboard to the one now in its place.
    std::size_t place = 0;
    for (std::size_t i = 0, rows = 0; i < g.lines.size(); ++i) {
        if (g.lines[i].front().kind == Kind::Row || g.lines[i].front().kind == Kind::Entry) ++rows;
        if (g.lines[i].front().id == back.id) { place = rows ? rows - 1 : 0; break; }
    }
    g.entry = nullptr;
    g.lines.clear();
    g.mores.clear();
    GList* old = gtk_container_get_children(as_container(g.box));
    for (GList* at = old; at; at = at->next) gtk_widget_destroy(static_cast<GtkWidget*>(at->data));
    g_list_free(old);

    workspaces::Workspaces& model = g.host.model();
    const int current = model.current();
    const bool can_delete = model.count() > 1;
    std::vector<int> ids;
    for (const auto& w : model.list()) {
        const int id = w.id;
        ids.push_back(id);
        const std::string name = label(w);
        const std::size_t tabs = g.host.tabs ? g.host.tabs(id) : 0;
        GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        gtk_widget_set_size_request(line, -1, scaled(44));
        if (id == g.rename) {
            gtk_box_pack_start(as_box(line), dot(w.colour, "ws-small"), 0, 0, scaled(12));
            g.entry = gtk_entry_new();
            auto* entry = reinterpret_cast<GtkEntry*>(g.entry);
            gtk_entry_set_max_length(entry, workspaces::kNameChars);
            gtk_entry_set_width_chars(entry, 12);
            gtk_entry_set_text(entry, (g.typed_set ? g.typed : name).c_str());
            set_accessible_name(g.entry, ui_i18n::say("Rename"));
            gtk_widget_set_valign(g.entry, GTK_ALIGN_CENTER);
            horeyeus_signal_connect(g.entry, "activate", reinterpret_cast<GCallback>(+[](GtkEntry*, gpointer) {
                later([]() { end_rename(true); });
            }), nullptr);
            gtk_box_pack_start(as_box(line), g.entry, 1, 1, 0);
            g.lines.push_back({{g.entry, Kind::Entry, id, 0}});
        } else {
            GtkWidget* b = gtk_button_new();
            add_class(b, "menu-row");
            GtkWidget* content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
            gtk_box_pack_start(as_box(content), dot(w.colour, "ws-small"), 0, 0, 0);
            GtkWidget* words = text_label(name);
            gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(words), 3);  // PANGO_ELLIPSIZE_END
            gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(words), 20);
            if (id == current) add_class(words, "ws-name-current");
            gtk_box_pack_start(as_box(content), words, 1, 1, 0);
            if (id == current) gtk_box_pack_start(as_box(content), icon("check", 16), 0, 0, 0);
            GtkWidget* count = text_label(std::to_string(tabs));
            add_class(count, "menu-key");
            gtk_box_pack_start(as_box(content), count, 0, 0, 0);
            gtk_container_add(as_container(b), content);
            set_accessible_name(b, name + ", " + tab_words(tabs));
            on_click(b, Kind::Row, id);
            watch_row(b, id);
            gtk_box_pack_start(as_box(line), b, 1, 1, 0);

            GtkWidget* more = gtk_button_new();
            add_class(more, "icon-btn");
            gtk_container_add(as_container(more), icon("ellipsis-vertical", 18));
            gtk_widget_set_size_request(more, scaled(28), scaled(28));
            gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
            const std::string words_more = ui_i18n::say("More for " + name);
            gtk_widget_set_tooltip_text(more, words_more.c_str());
            set_accessible_name(more, words_more);
            on_click(more, Kind::More, id);
            watch_row(more, id);
            gtk_box_pack_start(as_box(line), more, 0, 0, 0);
            g.mores.push_back({id, more});
            g.lines.push_back({{b, Kind::Row, id, 0}, {more, Kind::More, id, 0}});
        }
        gtk_box_pack_start(as_box(g.box), line, 0, 0, 0);

        if (id != g.more || id == g.rename) continue;
        GtkWidget* sub = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_widget_set_margin_start(sub, scaled(28));
        GtkWidget* rename = menu_row(nullptr, ui_i18n::say("Rename"), ui_i18n::say_keys("F2"));
        on_click(rename, Kind::Rename, id);
        gtk_box_pack_start(as_box(sub), rename, 0, 0, 0);
        g.lines.push_back({{rename, Kind::Rename, id, 0}});

        GtkWidget* colours = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget* heading = text_label(ui_i18n::say("Colour"));
        gtk_widget_set_margin_start(heading, scaled(12));
        gtk_box_pack_start(as_box(colours), heading, 1, 1, 0);
        std::vector<Stop> dots;
        for (int c = 0; c < kColours; ++c) {
            GtkWidget* d = gtk_button_new();
            add_class(d, "ws-dot");
            add_class(d, "ws-mid");
            add_class(d, ("ws-" + std::to_string(c)).c_str());
            gtk_widget_set_valign(d, GTK_ALIGN_CENTER);
            const bool chosen = c == (w.colour >= 0 && w.colour < kColours ? w.colour : 0);
            if (chosen) {
                add_class(d, "ws-chosen");
                gtk_container_add(as_container(d), gtk_icons::make("check", false, 14));
            }
            const std::string words = ui_i18n::say(kColourNames[c]);
            gtk_widget_set_tooltip_text(d, words.c_str());
            set_accessible_name(d, words);
            on_click(d, Kind::Colour, id, c);
            gtk_box_pack_start(as_box(colours), d, 0, 0, 0);
            dots.push_back({d, Kind::Colour, id, c});
        }
        gtk_widget_set_size_request(colours, -1, scaled(38));
        gtk_box_pack_start(as_box(sub), colours, 0, 0, 0);
        g.lines.push_back(std::move(dots));

        if (can_delete) {
            GtkWidget* del = menu_row(nullptr, ui_i18n::say("Delete"), ui_i18n::say_keys("Delete"));
            add_class(del, "ws-delete");
            on_click(del, Kind::Delete, id);
            gtk_box_pack_start(as_box(sub), del, 0, 0, 0);
            g.lines.push_back({{del, Kind::Delete, id, 0}});
        }
        gtk_box_pack_start(as_box(g.box), sub, 0, 0, 0);
    }

    const bool can_add = model.can_add();
    GtkWidget* add = gtk_button_new();
    add_class(add, "menu-row");
    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(as_box(content), icon("plus", 18), 0, 0, 0);
    GtkWidget* words = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(words, GTK_ALIGN_CENTER);
    gtk_box_pack_start(as_box(words), text_label(ui_i18n::say("New workspace")), 0, 0, 0);
    if (!can_add) {
        GtkWidget* why = text_label(ui_i18n::say("12 is the most."));
        add_class(why, "menu-key");
        gtk_box_pack_start(as_box(words), why, 0, 0, 0);
    }
    gtk_box_pack_start(as_box(content), words, 1, 1, 0);
    gtk_container_add(as_container(add), content);
    gtk_widget_set_margin_top(add, scaled(8));
    gtk_widget_set_sensitive(add, can_add);
    on_click(add, Kind::New, 0);
    gtk_box_pack_start(as_box(g.box), add, 0, 0, 0);
    if (can_add) g.lines.push_back({{add, Kind::New, 0, 0}});

    gtk_widget_show_all(g.box);
    g.signature = signature_of();
    update_mores();
    if (back.kind == Kind::None) return;
    // A row that is being renamed is its field.
    if (back.id && back.id == g.rename) back.kind = Kind::Entry;
    if (back.id && std::find(ids.begin(), ids.end(), back.id) == ids.end() && !ids.empty())
        back.id = ids[std::min(place, ids.size() - 1)];
    focus_stop(back.kind, back.id, back.index);
}

inline void update_list(bool force) {
    if (!g.pop || !g.host.model) return;
    if (g.host.model().count() < 2) { close_list_now(); return; }
    if (!force && signature_of() == g.signature) return;
    if (g.rename && !g.host.model().find(g.rename)) g.rename = 0;
    rebuild(nullptr);
}

inline gboolean on_key(GtkWidget*, GdkEvent* event, gpointer) {
    guint key = 0;
    gdk_event_get_keyval(event, &key);
    const bool escape = key == 0xff1b, left = key == 0xff51, up = key == 0xff52, right = key == 0xff53, down = key == 0xff54,
               home = key == 0xff50, end = key == 0xff57, f2 = key == 0xffbf, del = key == 0xffff || key == 0xff9f;
    const Stop at = focused();
    if (at.kind == Kind::Entry) {
        if (escape) { later([]() { end_rename(false); }); return 1; }
        return up || down;  // everything else is the field's own
    }
    if (escape) {
        const int more = g.more;
        later([more]() {
            if (more) set_more(0, Kind::Row);
            else close_list_now();
        });
        return 1;
    }
    if (!(left || up || right || down || home || end || f2 || del)) return 0;  // Tab, Enter, Space: GTK's own
    if (g.lines.empty()) return 1;
    if (home) { focus_stop(g.lines.front().front().kind, g.lines.front().front().id, 0); return 1; }
    if (end) { const Stop s = g.lines.back().front(); focus_stop(s.kind, s.id, s.index); return 1; }
    if (at.kind == Kind::None) { focus_stop(g.lines.front().front().kind, g.lines.front().front().id, 0); return 1; }
    const bool of_row = at.id != 0;
    if (f2) {
        const int id = at.id;
        if (of_row) later([id]() { start_rename(id); });
    } else if (del) {
        const Act a{Kind::Delete, at.id, 0};
        if (of_row) later([a]() { choose(a); });
    } else if (up || down) {
        for (std::size_t i = 0; i < g.lines.size(); ++i) {
            if (std::none_of(g.lines[i].begin(), g.lines[i].end(), [&](const Stop& s) { return s.widget == at.widget; })) continue;
            if (up ? i == 0 : i + 1 >= g.lines.size()) break;
            const auto& line = g.lines[up ? i - 1 : i + 1];
            Stop to = line.front();
            if (to.kind == Kind::Colour)
                if (const auto* w = g.host.model().find(to.id); w && w->colour >= 0 && w->colour < static_cast<int>(line.size()))
                    to = line[static_cast<std::size_t>(w->colour)];
            focus_stop(to.kind, to.id, to.index);
            break;
        }
    } else if (at.kind == Kind::Colour && (right || at.index > 0)) {
        const int next = at.index + (right ? 1 : -1);
        if (next < kColours) focus_stop(Kind::Colour, at.id, next);
    } else if (right) {
        const int id = at.id;
        if (of_row && (at.kind == Kind::Row || at.kind == Kind::More)) later([id]() { set_more(id, Kind::Rename); });
    } else if (of_row) {
        const int id = at.id;
        if (g.more == id) later([id]() { set_more(0, Kind::Row); });
        else if (at.kind == Kind::More) focus_stop(Kind::Row, id, 0);
    }
    return 1;
}

inline void fit_height() {
    GtkWidget* top = gtk_widget_get_toplevel(g.button);
    gint x = 0, y = 0;
    int most = scaled(420);
    if (top && gtk_widget_translate_coordinates(g.button, top, 0, gtk_widget_get_allocated_height(g.button), &x, &y))
        most = std::clamp(gtk_widget_get_allocated_height(top) - y - 40, 100, std::max(100, most));
    gtk_scrolled_window_set_max_content_height(reinterpret_cast<GtkScrolledWindow*>(g.scroller), most);
}

inline void forget_list() {
    if (g.button) remove_class(g.button, "ws-open");
    g.pop = g.scroller = g.box = g.entry = nullptr;
    g.lines.clear();
    g.mores.clear();
    g.more = g.rename = g.hot = 0;
    g.typed_set = false;
}

inline void close_list_now() {
    if (!g.pop) return;
    GtkWidget* pop = g.pop;
    forget_list();
    update_button();
    g_object_ref(pop);
    gtk_popover_popdown(reinterpret_cast<GtkPopover*>(pop));
    g_timeout_add(0, +[](gpointer p) -> gboolean {
        gtk_widget_destroy(static_cast<GtkWidget*>(p));
        g_object_unref(p);
        return 0;
    }, pop);
}

inline void open_now(int rename_id) {
    update_button();
    if (!shown() || !g.host.model || !gtk_widget_get_mapped(gtk_widget_get_parent(g.button))) return;
    if (rename_id && !g.host.model().find(rename_id)) rename_id = 0;
    if (g.pop) {
        if (rename_id) start_rename(rename_id);
        return;
    }
    g.pop = gtk_popover_new(g.button);
    gtk_widget_set_name(g.pop, "ws-pop");
    add_class(g.pop, "menu-popover");
    add_class(g.button, "ws-open");
    gtk_popover_set_position(reinterpret_cast<GtkPopover*>(g.pop), GTK_POS_BOTTOM);

    g.scroller = gtk_scrolled_window_new(nullptr, nullptr);
    auto* scroller = reinterpret_cast<GtkScrolledWindow*>(g.scroller);
    gtk_scrolled_window_set_policy(scroller, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(scroller, 1);
    g.box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(g.box, scaled(304) - 8, -1);  // 320 with the popover's padding
    for (const auto set : {gtk_widget_set_margin_start, gtk_widget_set_margin_end, gtk_widget_set_margin_top, gtk_widget_set_margin_bottom})
        set(g.box, 4);  // the focus ring stands outside its row, and the scroller cuts there
    gtk_container_add(as_container(g.scroller), g.box);
    static const auto follow = reinterpret_cast<void (*)(GtkWidget*, GtkAdjustment*)>(dlsym(RTLD_DEFAULT, "gtk_container_set_focus_vadjustment"));
    if (follow) follow(g.box, gtk_scrolled_window_get_vadjustment(scroller));
    gtk_container_add(as_container(g.pop), g.scroller);
    gtk_widget_show_all(g.scroller);

    g.rename = rename_id;
    g.typed_set = false;
    g.lines.clear();
    const Stop nothing{nullptr, Kind::None, 0, 0};
    rebuild(&nothing);
    fit_height();
    update_button();

    horeyeus_signal_connect(g.pop, "key-press-event", reinterpret_cast<GCallback>(on_key), nullptr);
    for (const char* signal : {"closed", "hide"})
        horeyeus_signal_connect(g.pop, signal, reinterpret_cast<GCallback>(+[](GtkWidget* pop, gpointer) {
            if (g.pop == pop) close_list_now();
        }), nullptr);
    horeyeus_signal_connect(g.pop, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* pop, gpointer) {
        if (g.pop == pop) forget_list();
    }), nullptr);
    gtk_popover_popup(reinterpret_cast<GtkPopover*>(g.pop));
    if (rename_id) focus_stop(Kind::Entry, rename_id, 0);
    else focus_stop(Kind::Row, g.host.model().current(), 0);
}

// ==================== THE QUESTION ====================
struct Ask {
    std::function<void(int)> answer;
    GtkWidget *overlay = nullptr, *card = nullptr;
    std::vector<GtkWidget*> buttons;  // in Tab order: cancel, close, move
    bool done = false;
};
inline Ask* g_ask = nullptr;

// Answers and takes the card away.
inline void answer_ask(Ask* ask, int what) {
    if (ask->done) return;
    ask->done = true;
    if (g_ask == ask) g_ask = nullptr;
    const auto answer = std::move(ask->answer);
    GtkWidget* overlay = ask->overlay;
    gtk_widget_destroy(ask->card);  // frees ask
    gtk_widget_queue_draw(overlay);  // the card's shadow lies outside it
    if (answer) answer(what);
}

}  // namespace detail

inline GtkWidget* build(GtkWidget* tab_bar, Host host) {
    using namespace detail;
    ++g_generation;
    g = State{};
    g.host = std::move(host);
    g.button = gtk_button_new();
    add_class(g.button, "ws-pill");
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    g.icon = gtk_icons::make("layers", false, 16);
    g.name = text_label("");
    g.arrow = gtk_icons::make("chevron-down", false, 14);
    gtk_box_pack_start(as_box(line), g.icon, 0, 0, 0);
    gtk_box_pack_start(as_box(line), g.name, 1, 1, 0);
    gtk_box_pack_start(as_box(line), g.arrow, 0, 0, 0);
    gtk_widget_set_halign(line, GTK_ALIGN_FILL);
    gtk_container_add(as_container(g.button), line);
    gtk_widget_show_all(line);
    gtk_widget_set_no_show_all(g.button, 1);
    gtk_widget_set_valign(g.button, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_end(g.button, 6);
    gtk_box_pack_start(as_box(tab_bar), g.button, 0, 0, 0);
    gtk_box_reorder_child(as_box(tab_bar), g.button, 0);
    horeyeus_signal_connect(g.button, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        later([]() {
            if (g.pop) close_list_now();
            else open_now(0);
        });
    }), nullptr);
    horeyeus_signal_connect(g.button, "button-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent* event, gpointer) -> gboolean {
        guint number = 0;
        gdk_event_get_button(event, &number);
        if (number != 3) return 0;
        later([]() { open_now(0); });
        return 1;
    }), nullptr);
    horeyeus_signal_connect(g.button, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* w, gpointer) {
        if (g.button != w) return;
        ++g_generation;
        g = State{};
    }), nullptr);
    update_button();
    return g.button;
}

inline void refresh() {
    detail::update_button();
    detail::update_list(false);
}

inline void fit(int window_width, double ui_scale, bool vertical) {
    using namespace detail;
    const double scale = ui_scale > 0 ? ui_scale : 1.0;
    const double width = window_width / scale;
    const int mode = vertical ? 0 : width < 640 ? 2 : width < 900 ? 1 : 0;
    if (!g.button || (mode == g.mode && vertical == g.vertical && scale == g.scale)) return;
    g.mode = mode;
    g.vertical = vertical;
    g.scale = scale;
    // At the side: the whole width of the column, the arrow at its end. Never with hexpand: that would widen the column itself.
    gtk_widget_set_valign(g.button, vertical ? GTK_ALIGN_START : GTK_ALIGN_CENTER);
    gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(g.name), vertical ? 3 : 0);  // PANGO_ELLIPSIZE_END
    gtk_widget_set_margin_end(g.button, vertical ? 0 : 6);
    update_button();
}

inline void open_list(int rename_id = 0) { detail::open_now(rename_id); }
inline void close_list() { detail::close_list_now(); }
inline bool list_open() { return detail::g.pop != nullptr; }

inline void destroy() {
    using namespace detail;
    close_list_now();
    if (g_ask) answer_ask(g_ask, 0);
    if (g.button) gtk_widget_destroy(g.button);
    ++g_generation;
    g = State{};
}

inline void ask_delete(GtkWidget* overlay, const std::string& name, std::size_t tabs, std::size_t private_tabs,
                       const std::string& target_name, std::function<void(int)> answer) {
    using namespace detail;
    if (g_ask) answer_ask(g_ask, 0);
    if (!overlay) {
        if (answer) answer(0);
        return;
    }
    const bool one = tabs == 1;
    auto* ask = new Ask;
    ask->answer = std::move(answer);
    ask->overlay = overlay;
    ask->card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    g_ask = ask;
    gtk_widget_set_name(ask->card, "page-question");

    const auto line = [ask](const std::string& words, const char* id) {
        GtkWidget* l = text_label(words);
        auto* label = reinterpret_cast<GtkLabel*>(l);
        gtk_label_set_line_wrap(label, 1);
        gtk_label_set_line_wrap_mode(label, 2);  // PANGO_WRAP_WORD_CHAR
        gtk_label_set_max_width_chars(label, 48);
        if (id) gtk_widget_set_name(l, id);
        gtk_box_pack_start(as_box(ask->card), l, 0, 0, 0);
    };
    const std::string title = ui_i18n::say("Delete \"" + name + "\" and close its " +
                                           (one ? std::string("1 tab?") : std::to_string(tabs) + " tabs?"));
    line(title, "page-question-title");
    line(ui_i18n::say(one ? "You find the tab under Recently closed." : "You find the tabs under Recently closed."), nullptr);
    if (private_tabs)
        line(ui_i18n::say(private_tabs == 1 ? std::string("1 isolated or Tor tab is closed for good.")
                                            : std::to_string(private_tabs) + " isolated or Tor tabs are closed for good."), nullptr);

    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(row, GTK_ALIGN_END);
    const auto button = [ask, row](const std::string& words, const char* first, const char* second, int what) {
        GtkWidget* b = gtk_button_new_with_label(words.c_str());
        add_class(b, "plain-btn");
        add_class(b, first);
        if (second) add_class(b, second);
        g_object_set_data(b, "ws-answer", reinterpret_cast<gpointer>(static_cast<std::intptr_t>(what)));
        horeyeus_signal_connect(b, "clicked", reinterpret_cast<GCallback>(+[](GtkButton* pressed, gpointer d) {
            const auto what_pressed = reinterpret_cast<std::intptr_t>(g_object_get_data(pressed, "ws-answer"));
            answer_ask(static_cast<Ask*>(d), static_cast<int>(what_pressed));
        }), ask);
        gtk_box_pack_start(as_box(row), b, 0, 0, 0);
        ask->buttons.push_back(b);
    };
    button(ui_i18n::say("Cancel"), "soft-btn", nullptr, 0);
    button(ui_i18n::say(one ? "Close the tab" : "Close the tabs"), "soft-btn", "close-question-all", 1);
    button(ui_i18n::say((one ? "Move it to " : "Move them to ") + target_name), "main-btn", nullptr, 2);
    gtk_box_pack_start(as_box(ask->card), row, 0, 0, 0);
    set_accessible_name(ask->card, title);

    gtk_widget_set_halign(ask->card, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(ask->card, GTK_ALIGN_START);
    gtk_widget_set_margin_top(ask->card, 8);
    gtk_widget_set_margin_start(ask->card, 8);
    gtk_widget_set_margin_end(ask->card, 8);
    horeyeus_signal_connect(ask->card, "key-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent* event, gpointer d) -> gboolean {
        Ask* open = static_cast<Ask*>(d);
        guint key = 0, state = 0;
        gdk_event_get_keyval(event, &key);
        gdk_event_get_state(event, &state);
        if (key == 0xff1b) {  // Escape
            answer_ask(open, 0);
            return 1;
        }
        if (key != 0xff09 && key != 0xfe20) return 0;  // Tab, Shift+Tab
        GtkWidget* top = gtk_widget_get_toplevel(open->card);
        GtkWidget* focus = gtk_window_get_focus(reinterpret_cast<GtkWindow*>(top));
        const std::size_t count = open->buttons.size();
        const std::size_t at = static_cast<std::size_t>(std::find(open->buttons.begin(), open->buttons.end(), focus) - open->buttons.begin());
        const std::size_t step = key == 0xfe20 || (state & GDK_SHIFT_MASK) ? count - 1 : 1;
        gtk_widget_grab_focus(open->buttons[at == count ? 0 : (at + step) % count]);
        return 1;
    }), ask);
    // The overlay or its window goes away with the question open: that is "Cancel".
    horeyeus_signal_connect(ask->card, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
        Ask* gone = static_cast<Ask*>(d);
        if (g_ask == gone) g_ask = nullptr;
        if (!gone->done) {
            gone->done = true;
            if (gone->answer) gone->answer(0);
        }
        delete gone;
    }), ask);
    gtk_overlay_add_overlay(overlay, ask->card);
    gtk_widget_show_all(ask->card);
    // Later: a closing popover or menu gives the focus back first. Not through later(): the card may be gone.
    g_idle_add(+[](gpointer) -> gboolean {
        if (g_ask) gtk_widget_grab_focus(g_ask->buttons.back());
        return 0;
    }, nullptr);
}

}  // namespace horeyeus::workspaces_gtk
