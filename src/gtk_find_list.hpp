#pragma once
// PEROW find bar (by roman a. s. arco): widgets of the list of all matches, its waiting time and the number of the
// search. Included by browser_ui.cpp only.

#include "app_alive.hpp"
#include "find_list.hpp"
#include "gtk_find_and_closed_tabs.hpp"
#include "gtk_webkit_abi.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <dlfcn.h>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

extern "C" {
void gtk_label_set_markup(GtkLabel* label, const gchar* str);
GdkEvent* gtk_get_current_event(void);
gboolean gtk_widget_translate_coordinates(GtkWidget* src, GtkWidget* dest, gint src_x, gint src_y, gint* dest_x, gint* dest_y);
void gtk_adjustment_clamp_page(GtkAdjustment* adjustment, double lower, double upper);
}

namespace horeyeus::gtk_find_list {

constexpr const char* kWorld = "pw-find-list";

struct Host {
    GtkWidget* window = nullptr;
    GtkWidget* find_bar = nullptr;
    GtkWidget* entry = nullptr;
    GtkWidget* case_btn = nullptr;
    std::function<WebKitWebView*()> view;  // the page of the tab shown
    std::function<bool()> udp;             // that tab is a goudp:// app: it gets no scripts
    std::function<void()> open_bar;
    std::function<void()> bar_search;      // the find bar's own search, run again
};

struct Ui {
    Host host;
    GtkWidget* panel = nullptr;
    GtkWidget* title = nullptr;
    GtkWidget* scroll = nullptr;
    GtkWidget* box = nullptr;
    GtkWidget* words = nullptr;
    GtkWidget* accents = nullptr;
    GtkWidget* pattern = nullptr;
    std::vector<GtkWidget*> children;  // everything in the box, headings included
    std::vector<GtkWidget*> lines;     // the match lines only
    find_list::Result result;
    int current = -1;
    unsigned seq = 0;  // number of the search: an answer to an older one is dropped
    guint timer = 0;
    bool pending = false;  // asked the page, no answer yet
    bool step_wanted = false, step_back = false;
    WebKitWebView* view = nullptr;  // the page the list belongs to; only compared, never used
};
static Ui g_list;

inline bool is_open() { return g_list.panel && gtk_widget_is_visible(g_list.panel); }

inline bool ticked(GtkWidget* w) {
    return w && gtk_toggle_button_get_active(reinterpret_cast<GtkToggleButton*>(w)) != 0;
}
inline find_list::Options options_now();
// The find bar cannot find the same matches as the list's ticks: its count and marks go.
inline bool own_matches() { return find_list::own_matches(options_now()); }

inline std::string entry_text() {
    const gchar* t = gtk_entry_get_text(reinterpret_cast<GtkEntry*>(g_list.host.entry));
    return t ? t : "";
}

inline void hide_bar_marks() {
    if (WebKitWebView* view = g_list.host.view())
        if (WebKitFindController* fc = webkit_web_view_get_find_controller(view)) webkit_find_controller_search_finish(fc);
    g_find.last_text.clear();
    g_find.current = g_find.total = 0;
    g_find.counted = false;
    g_find.select_on_count = nullptr;
    find_ui_refresh();
}

// WebKit throws a named script world away, with the ranges kept in it, once nothing holds it. A message handler (never
// used; page scripts cannot reach it) holds the world for as long as the tab lives.
inline void keep_world(WebKitWebView* view) {
    using ManagerFn = WebKitUserContentManager* (*)(WebKitWebView*);
    using RegisterFn = gboolean (*)(WebKitUserContentManager*, const gchar*, const gchar*);
    static const auto manager_of = reinterpret_cast<ManagerFn>(dlsym(RTLD_DEFAULT, "webkit_web_view_get_user_content_manager"));
    static const auto add = reinterpret_cast<RegisterFn>(
        dlsym(RTLD_DEFAULT, "webkit_user_content_manager_register_script_message_handler_in_world"));
    if (!manager_of || !add) return;
    WebKitUserContentManager* manager = manager_of(view);
    if (!manager || g_object_get_data(manager, "pw-find-world")) return;
    add(manager, "perowFindList", kWorld);
    g_object_set_data(manager, "pw-find-world", manager);
}

inline void eval_in_world(WebKitWebView* view, const std::string& js, std::function<void(bool, std::string)> done) {
    struct Ctx { std::shared_ptr<std::atomic<bool>> alive; std::function<void(bool, std::string)> done; };
    auto* c = new Ctx{app_alive_flag(), std::move(done)};
    keep_world(view);
    webkit_web_view_evaluate_javascript(
        view, js.c_str(), -1, kWorld, nullptr, nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer d) {
            std::unique_ptr<Ctx> ctx(static_cast<Ctx*>(d));
            GError* err = nullptr;
            JSCValue* val = webkit_web_view_evaluate_javascript_finish(reinterpret_cast<WebKitWebView*>(src), res, &err);
            if (err) g_error_free(err);
            bool has = false;
            std::string text;
            if (val && jsc_value_is_string(val)) {
                if (gchar* s = jsc_value_to_string(val)) { text = s; g_free(s); has = true; }
            }
            if (val) g_object_unref(val);
            if (!ctx->alive || !ctx->alive->load()) return;
            ctx->done(has, std::move(text));
        }, c);
}

inline void add_class(GtkWidget* w, const char* name) { gtk_style_context_add_class(gtk_widget_get_style_context(w), name); }

// The chosen line, in the accent colour and scrolled into the part that shows.
inline void set_current(int i) {
    if (g_list.current >= 0 && g_list.current < static_cast<int>(g_list.lines.size()))
        gtk_style_context_remove_class(gtk_widget_get_style_context(g_list.lines[g_list.current]), "bm-active");
    g_list.current = i >= 0 && i < static_cast<int>(g_list.lines.size()) ? i : -1;
    if (g_list.current < 0) return;
    GtkWidget* line = g_list.lines[g_list.current];
    add_class(line, "bm-active");
    gint x = 0, y = 0;
    if (gtk_widget_translate_coordinates(line, g_list.box, 0, 0, &x, &y))
        if (GtkAdjustment* adj = gtk_scrolled_window_get_vadjustment(reinterpret_cast<GtkScrolledWindow*>(g_list.scroll)))
            gtk_adjustment_clamp_page(adj, y, y + gtk_widget_get_allocated_height(line));
}

inline void clear_lines() {
    for (GtkWidget* w : g_list.children) gtk_widget_destroy(w);
    g_list.children.clear();
    g_list.lines.clear();
    g_list.current = -1;
    g_list.result = find_list::Result();
}

inline void search_now();
inline void stop_timer() {
    if (g_list.timer) g_source_remove(g_list.timer);
    g_list.timer = 0;
}

inline find_list::Options options_now() {
    find_list::Options o;
    o.match_case = ticked(g_list.host.case_btn);
    o.whole_words = ticked(g_list.words);
    o.ignore_accents = ticked(g_list.accents);
    o.pattern = ticked(g_list.pattern);
    return o;
}

// Jumps to the match of line i. When the page changed since the search, the list is renewed once. When the page no longer
// has the search at all, search and jump run again in one script (`again`: that happens once only).
inline void choose(int i, bool again = false) {
    set_current(i);
    WebKitWebView* view = g_list.host.view();
    if (g_list.current < 0 || !view || view != g_list.view || g_list.host.udp()) return;
    const unsigned seq = g_list.seq;
    std::string js = find_list::go_script(g_list.result.rows[g_list.current].index);
    if (again) js = find_list::search_script(entry_text(), options_now()) + ";\n" + js;
    eval_in_world(view, js, [view, seq, again, line = g_list.current,
                             index = g_list.result.rows[g_list.current].index](bool has, std::string answer) {
        if (!has || seq != g_list.seq || !is_open() || g_list.host.view() != view) return;
        if (answer == "lost" && !again) choose(line, true);
        else if (answer == "gone") search_now();
        else if (answer == "ok" && !own_matches() && g_find.counted && view == g_find.last_view) {
            // The page's selection is on this match now, and the bar's next step starts there: its number follows.
            g_find.current = find_list::bar_number(index, g_find.total);
            find_ui_refresh();
        }
    });
}

// The bar made a step of its own: the marked line follows it, as long as both have the same matches.
inline void follow_bar() {
    if (!is_open() || own_matches() || g_list.timer || g_list.pending || !g_find.counted || g_list.view != g_find.last_view) return;
    const int line = find_list::line_of_bar(g_find.current, g_find.total, static_cast<int>(g_list.lines.size()));
    if (line >= 0) set_current(line);
}

// Enter, F3 and Shift+F3 while the list has matches of its own. False = the find bar handles them.
inline bool walk(bool back) {
    if (!is_open() || !own_matches()) return false;
    if (g_list.timer || g_list.pending) {  // the lines are older than the text: step when the new ones are there
        g_list.step_wanted = true;
        g_list.step_back = back;
        if (g_list.timer) search_now();
        return true;
    }
    const int next = find_list::step(g_list.current, static_cast<int>(g_list.lines.size()), back);
    if (next >= 0) choose(next);
    return true;
}

inline gboolean on_line_key(GtkWidget* line, GdkEvent* event, gpointer) {
    guint keyval = 0;
    gdk_event_get_keyval(event, &keyval);
    const bool up = keyval == GDK_KEY_Up || keyval == 0xff97;      // KP_Up
    const bool down = keyval == GDK_KEY_Down || keyval == 0xff99;  // KP_Down
    const bool jump = keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter || keyval == 0x20;  // space
    if (!up && !down && !jump) return 0;
    const auto at = std::find(g_list.lines.begin(), g_list.lines.end(), line);
    if (at == g_list.lines.end()) return 0;
    if (jump) {  // handled here: GTK's own key activation of a button waits for a keyboard grab that can fail
        choose(static_cast<int>(at - g_list.lines.begin()));
        return 1;
    }
    const int i = static_cast<int>(at - g_list.lines.begin()) + (down ? 1 : -1);
    if (i < 0) {
        gtk_widget_grab_focus(g_list.host.entry);
    } else if (i < static_cast<int>(g_list.lines.size())) {
        gtk_widget_grab_focus(g_list.lines[i]);
        set_current(i);
    }
    return 1;
}

inline void fill(find_list::Result result) {
    // A renewal must not leave the keyboard nowhere: from a line that goes away it returns to the find field.
    const GtkWidget* focused = gtk_window_get_focus(reinterpret_cast<GtkWindow*>(g_list.host.window));
    const bool in_list = std::find(g_list.lines.begin(), g_list.lines.end(), focused) != g_list.lines.end();
    clear_lines();
    if (in_list) gtk_widget_grab_focus(g_list.host.entry);
    g_list.result = std::move(result);
    const std::string title = ui_i18n::say(find_list::title(g_list.result));
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(g_list.title), title.c_str());
    gtk_widget_set_tooltip_text(g_list.title, title.c_str());
    gint width = 0, height = 0;
    gtk_window_get_size(reinterpret_cast<GtkWindow*>(g_list.host.window), &width, &height);
    // The whole list, title line included, is at most 40 percent of the window high.
    gtk_scrolled_window_set_max_content_height(reinterpret_cast<GtkScrolledWindow*>(g_list.scroll),
                                               std::max(60, height * 2 / 5 - 48));
    auto add = [](GtkWidget* w) {
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_list.box), w, 0, 0, 0);
        gtk_widget_show_all(w);
        g_list.children.push_back(w);
    };
    std::string heading;
    for (const find_list::Row& row : g_list.result.rows) {
        if (row.heading != heading) {
            heading = row.heading;
            GtkWidget* h = gtk_label_new(heading.c_str());
            add_class(h, "menu-key");  // the muted colour, 12 px
            gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(h), 0.0f);
            gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(h), 3);
            gtk_widget_set_margin_start(h, 10);
            gtk_widget_set_margin_top(h, 4);
            add(h);
        }
        GtkWidget* line = gtk_button_new();
        add_class(line, "plain-btn");
        GtkWidget* label = gtk_label_new("");
        gtk_label_set_markup(reinterpret_cast<GtkLabel*>(label), find_list::markup(row).c_str());
        gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(label), 0.0f);
        gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(label), 3);
        gtk_container_add(reinterpret_cast<GtkContainer*>(line), label);
        horeyeus_signal_connect(line, "clicked", reinterpret_cast<GCallback>(+[](GtkButton* b, gpointer) {
            const auto at = std::find(g_list.lines.begin(), g_list.lines.end(), reinterpret_cast<GtkWidget*>(b));
            if (at != g_list.lines.end()) choose(static_cast<int>(at - g_list.lines.begin()));
        }), nullptr);
        horeyeus_signal_connect(line, "key-press-event", reinterpret_cast<GCallback>(on_line_key), nullptr);
        g_list.lines.push_back(line);
        add(line);
    }
    if (g_list.children.empty()) gtk_widget_hide(g_list.scroll);
    else gtk_widget_show(g_list.scroll);
}

inline void search_now() {
    stop_timer();
    if (!is_open()) return;
    const unsigned seq = ++g_list.seq;
    g_list.pending = false;
    if (own_matches()) hide_bar_marks();
    const std::string text = entry_text();
    WebKitWebView* view = g_list.host.view();
    g_list.view = view;
    const find_list::Options options = options_now();
    find_list::Result none;
    if (g_list.host.udp()) none.error = "goudp:// pages cannot be searched.";
    else if (!view) none.error = find_list::kUnsearchable;
    else if (text.empty()) none.error = "Type the words to search for.";
    else if (options.pattern) none.error = find_list::refuse(text);
    if (!none.error.empty()) {
        g_list.step_wanted = false;
        fill(std::move(none));
        return;
    }
    g_list.pending = true;
    eval_in_world(view, find_list::search_script(text, options), [view, seq](bool has, std::string json) {
        if (seq != g_list.seq || !is_open() || g_list.host.view() != view) return;
        g_list.pending = false;
        find_list::Result result;
        if (has) result = find_list::parse(json);
        else result.error = find_list::kUnsearchable;
        fill(std::move(result));
        if (std::exchange(g_list.step_wanted, false)) walk(g_list.step_back);
    });
}

// The list renews itself 200 ms after typing stops.
inline void schedule() {
    stop_timer();
    ++g_list.seq;
    g_list.pending = false;
    g_list.timer = g_timeout_add(200, +[](gpointer) -> gboolean {
        g_list.timer = 0;
        if (app_alive_flag()->load()) search_now();
        return 0;
    }, nullptr);
}

// The find text changed. True = the find bar must not search (the list's ticks find other matches).
inline bool typed() {
    if (!is_open()) return false;
    g_list.step_wanted = false;
    const bool own = own_matches();
    if (own) hide_bar_marks();
    schedule();
    return own;
}

// A key in the find field. True = handled here.
inline bool key(guint keyval, guint state) {
    if (!is_open()) return false;
    if (keyval == GDK_KEY_Down || keyval == 0xff99) {
        if (g_list.lines.empty()) return true;
        const int i = std::max(0, g_list.current);
        gtk_widget_grab_focus(g_list.lines[i]);
        set_current(i);
        return true;
    }
    if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) return walk((state & GDK_SHIFT_MASK) != 0);
    return false;
}

inline void close() {
    if (!is_open()) return;
    stop_timer();
    ++g_list.seq;
    g_list.pending = g_list.step_wanted = false;
    g_list.view = nullptr;
    gtk_widget_hide(g_list.panel);
    clear_lines();
}

// The find bar is being closed. Escape closes the list first and leaves the bar (true); anything else closes both.
inline bool closing_bar() {
    if (!is_open()) return false;
    bool escape = false;
    if (GdkEvent* e = gtk_get_current_event()) {
        guint keyval = 0;
        escape = gdk_event_get_event_type(e) == 8 /* GDK_KEY_PRESS */ && gdk_event_get_keyval(e, &keyval) &&
                 keyval == GDK_KEY_Escape;
        gdk_event_free(e);
    }
    close();
    if (escape) gtk_widget_grab_focus(g_list.host.entry);
    return escape;
}

// Another tab is shown, or the list's page loaded something else.
inline void tab_selected(WebKitWebView* view) {
    if (is_open() && view != g_list.view) close();
}
inline void page_changed(WebKitWebView* view) {
    if (is_open() && view == g_list.view) close();
}

inline void open() {
    if (!g_list.panel) return;
    const bool bar_open = gtk_widget_is_visible(g_list.host.find_bar);
    if (!bar_open) g_list.host.open_bar();
    else gtk_widget_grab_focus(g_list.host.entry);
    gtk_widget_show(g_list.panel);
    search_now();
}

// Makes the button in the find bar and the (hidden) list. Call it before the find bar goes into root_box: both are packed
// from the end, so the list stands below the bar.
inline void build(Host host, GtkWidget* root_box, GtkWidget* prev, GtkWidget* next) {
    g_list.host = std::move(host);
    auto button = [](GtkWidget* into, const char* label, const char* tip, GCallback clicked, bool at_end) {
        GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(label).c_str());
        add_class(b, "plain-btn");
        gtk_widget_set_tooltip_text(b, ui_i18n::say(tip).c_str());
        horeyeus_signal_connect(b, "clicked", clicked, nullptr);
        if (at_end) gtk_box_pack_end(reinterpret_cast<GtkBox*>(into), b, 0, 0, 0);
        else gtk_box_pack_start(reinterpret_cast<GtkBox*>(into), b, 0, 0, 0);
    };
    button(g_list.host.find_bar, "List", "Show all matches",
           reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { open(); }), false);

    g_list.panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_name(g_list.panel, "find-bar");  // the background and border of the find bar
    GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    g_list.title = gtk_label_new("");
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(g_list.title), 0.0f);
    gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(g_list.title), 3);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(head), g_list.title, 1, 1, 4);
    auto tick = [head](const char* label, const char* tip) {
        GtkWidget* t = gtk_check_button_new_with_label(ui_i18n::say(label).c_str());
        gtk_widget_set_tooltip_text(t, ui_i18n::say(tip).c_str());
        horeyeus_signal_connect(t, "toggled", reinterpret_cast<GCallback>(+[](GtkToggleButton*, gpointer) {
            if (!is_open()) return;
            if (!own_matches()) g_list.host.bar_search();  // the bar's count and marks come back
            search_now();
        }), nullptr);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(head), t, 0, 0, 0);
        return t;
    };
    g_list.words = tick("Whole words", "Whole words only. Chinese and Japanese text is not split into words: "
                                       "there this finds the same as without the tick.");
    g_list.accents = tick("Ignore accents", "Letters match with and without accents");
    // On from the start, as the find bar does. The list is not shown yet, so this starts no search.
    gtk_toggle_button_set_active(reinterpret_cast<GtkToggleButton*>(g_list.accents), find_list::Options().ignore_accents);
    g_list.pattern = tick("Pattern", "Search for a regular expression, as in JavaScript");
    button(head, "X", "Close the list", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        close();
        gtk_widget_grab_focus(g_list.host.entry);
    }), true);
    button(head, "Copy all", "Copy the matches, one per line", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        const std::string text = find_list::copy_text(g_list.result);
        if (text.empty()) return;
        if (GtkClipboard* cb = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0)))
            gtk_clipboard_set_text(cb, text.c_str(), static_cast<gint>(text.size()));
    }), true);
    button(head, "Renew", "Search the page again", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { search_now(); }),
           true);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_list.panel), head, 0, 0, 0);

    g_list.scroll = gtk_scrolled_window_new(nullptr, nullptr);
    auto* sw = reinterpret_cast<GtkScrolledWindow*>(g_list.scroll);
    gtk_scrolled_window_set_policy(sw, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(sw, 1);
    g_list.box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(g_list.scroll), g_list.box);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_list.panel), g_list.scroll, 0, 0, 0);

    gtk_widget_show_all(head);
    gtk_widget_show_all(g_list.scroll);
    gtk_widget_set_no_show_all(g_list.panel, 1);
    gtk_box_pack_end(reinterpret_cast<GtkBox*>(root_box), g_list.panel, 0, 1, 0);
    horeyeus_signal_connect(g_list.panel, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) {
        stop_timer();  // the window goes away: nothing here may be touched afterwards
        ++g_list.seq;
        g_list.panel = nullptr;
        g_list.children.clear();
        g_list.lines.clear();
    }), nullptr);

    // PREV, NEXT and "Aa" run the bar's own search first; these run after it.
    horeyeus_signal_connect(prev, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        if (is_open() && own_matches()) { hide_bar_marks(); walk(true); }
    }), nullptr);
    horeyeus_signal_connect(next, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        if (is_open() && own_matches()) { hide_bar_marks(); walk(false); }
    }), nullptr);
    horeyeus_signal_connect(g_list.host.case_btn, "toggled", reinterpret_cast<GCallback>(+[](GtkToggleButton*, gpointer) {
        // The bar tells accents apart when "Match case" is on: the list follows, so that both count alike.
        gtk_toggle_button_set_active(reinterpret_cast<GtkToggleButton*>(g_list.accents), !ticked(g_list.host.case_btn));
        if (is_open()) search_now();
    }), nullptr);
    horeyeus_signal_connect(g_list.host.find_bar, "hide", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) { close(); }),
                            nullptr);
}

}  // namespace horeyeus::gtk_find_list
