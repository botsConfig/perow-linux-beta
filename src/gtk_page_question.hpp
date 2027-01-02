#pragma once
// The questions of pages in PEROW's own box, the GTK side (by roman a. s. arco). Included by browser_ui.cpp only.
//
// The engine's "script-dialog" is kept (one reference), and answered later: no nested main loop and no modal window, so
// the other tabs, the tab strip and the address bar stay usable. A tab's question is a card over the page area, shown
// only while its view is on screen; the AI panel and pop-up windows get a small window of their own. Every question is
// answered exactly once: by a button or a key, or without the user when its view or page goes away.

#include "gtk_webkit_abi.hpp"
#include "page_question.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <dlfcn.h>

namespace horeyeus::page_question_gtk {

struct ViewState {
    bool own_window = false;  // AI panel, pop-up window
    std::string committed;    // the address of the page the view shows
    page_question::Repeat repeat;
};

struct Question {
    WebKitWebView* view = nullptr;
    WebKitScriptDialog* dialog = nullptr;  // our reference
    page_question::Kind kind = page_question::Kind::Alert;
    std::string uri;  // the view's address when it asked; another one later: the page moved on
    std::string title, message, preset;
    bool offer = false;
    std::uint64_t number = 0;
    // made when the question first comes in front; a reference of our own on `window` and `box`
    GtkWidget* window = nullptr;  // only for a view with a window of its own
    GtkWidget* box = nullptr;
    GtkWidget *entry = nullptr, *tick = nullptr, *other = nullptr, *main = nullptr;
    bool shown = false;
    gint64 shown_at = 0;
};

inline std::vector<std::unique_ptr<Question>> g_questions;  // open ones, oldest first
inline GtkWidget* g_tab_area = nullptr;                     // the overlay over the tabs' pages (build_window)
inline std::uint64_t g_numbers = 0;

inline ViewState* state_of(WebKitWebView* view) { return static_cast<ViewState*>(g_object_get_data(view, "pw-question")); }

inline Question* question(std::uint64_t number) {
    for (const auto& q : g_questions)
        if (q->number == number) return q.get();
    return nullptr;
}

inline void set_tab_area(GtkWidget* overlay) {
    g_tab_area = overlay;
    horeyeus_signal_connect(overlay, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) { g_tab_area = nullptr; }), nullptr);
}

// The shadow of a card lies outside its widget: over a page that does not change it would stay after the card is gone.
inline void clear_shadow() {
    if (g_tab_area) gtk_widget_queue_draw(g_tab_area);
}

// ==================== ANSWERING ====================
// Only for a dialog that was kept: close it outside the "script-dialog" signal (see asked()).
inline void send(WebKitScriptDialog* dialog, const page_question::Reply& reply, const std::string& text) {
    if (reply.set_confirmed) webkit_script_dialog_confirm_set_confirmed(dialog, reply.confirmed ? 1 : 0);
    if (reply.set_text) webkit_script_dialog_prompt_set_text(dialog, text.c_str());
    webkit_script_dialog_close(dialog);
}

inline bool inside(GtkWidget* widget, GtkWidget* box) {
    return widget && box && (widget == box || gtk_widget_is_ancestor(widget, box));
}

inline GtkWindow* window_of(GtkWidget* widget) {
    GtkWidget* top = gtk_widget_get_toplevel(widget);
    return top && g_type_check_instance_is_a(top, gtk_window_get_type()) ? reinterpret_cast<GtkWindow*>(top) : nullptr;
}

inline void sync();

// Closing a tab (gtk_close_question.hpp) listens to "leave this page?".
struct LeaveHooks {
    bool (*note_only)(WebKitWebView*);    // true: answer "Stay" at once and show nothing
    void (*came_up)(WebKitWebView*);      // the box is about to be shown
    void (*ended)(WebKitWebView*, bool);  // true: the page is left
};
inline LeaveHooks g_leave{};

// The only way out of the list: the question leaves it first, so nothing can answer it twice.
inline void finish(std::uint64_t number, bool main_pressed, bool by_user) {
    auto it = std::find_if(g_questions.begin(), g_questions.end(), [number](const auto& q) { return q->number == number; });
    if (it == g_questions.end()) return;
    const std::unique_ptr<Question> q = std::move(*it);
    g_questions.erase(it);
    ViewState* s = state_of(q->view);
    if (by_user && s && q->tick && gtk_toggle_button_get_active(reinterpret_cast<GtkToggleButton*>(q->tick))) s->repeat.silence();
    const std::string typed = q->entry ? gtk_entry_get_text(reinterpret_cast<GtkEntry*>(q->entry)) : std::string();
    send(q->dialog, page_question::reply(q->kind, main_pressed), typed);
    if (q->kind == page_question::Kind::BeforeUnload && g_leave.ended) g_leave.ended(q->view, main_pressed);
    webkit_script_dialog_unref(q->dialog);
    bool had_focus = false;
    if (q->box) {
        GtkWindow* window = window_of(q->box);
        had_focus = q->shown && window && inside(gtk_window_get_focus(window), q->box);
        GtkWidget* top = q->window ? q->window : q->box;
        gtk_widget_destroy(top);
        if (q->window) g_object_unref(q->window);
        g_object_unref(q->box);
        clear_shadow();
    }
    GtkWidget* view = reinterpret_cast<GtkWidget*>(q->view);
    if (had_focus && gtk_widget_get_mapped(view)) {
        if (GtkWindow* window = q->window ? window_of(view) : nullptr) gtk_window_present(window);
        gtk_widget_grab_focus(view);
    }
    if (s && s->repeat.silent)  // the others of this page that already wait
        for (std::size_t i = 0; i < g_questions.size();) {
            if (g_questions[i]->view != q->view) { ++i; continue; }
            const std::unique_ptr<Question> next = std::move(g_questions[i]);
            g_questions.erase(g_questions.begin() + static_cast<std::ptrdiff_t>(i));
            send(next->dialog, page_question::silenced(next->kind), std::string());
            if (next->kind == page_question::Kind::BeforeUnload && g_leave.ended) g_leave.ended(next->view, true);
            webkit_script_dialog_unref(next->dialog);
            if (next->box) {
                gtk_widget_destroy(next->window ? next->window : next->box);
                if (next->window) g_object_unref(next->window);
                g_object_unref(next->box);
            }
        }
    sync();
}

// Answers what a view still asks, as Cancel: tab closed or rebuilt, page moved on, web process gone, window closed.
inline void drop(WebKitWebView* view, bool keep_leave = false) {
    std::vector<std::uint64_t> numbers;
    for (const auto& q : g_questions)
        if (q->view == view && !(keep_leave && q->kind == page_question::Kind::BeforeUnload)) numbers.push_back(q->number);
    for (const std::uint64_t n : numbers) finish(n, false, false);
}

// ==================== KEYBOARD ====================
// Which part of the box of `q` the keyboard is on.
inline page_question::Focus focus_of(const Question& q, GtkWidget* focus) {
    using page_question::Focus;
    if (!focus) return Focus::Elsewhere;
    if (focus == reinterpret_cast<GtkWidget*>(q.view)) return Focus::Page;
    if (focus == q.tick) return Focus::Tick;
    if (focus == q.other || focus == q.main) return Focus::Button;
    return inside(focus, q.box) ? Focus::Entry : Focus::Elsewhere;  // the field, or the scrolled message
}

// A key press of `window`. -1: not about a question; 0: for the widget that has the focus; 1: used up.
inline int key(GtkWindow* window, guint keyval, bool ctrl_or_alt, bool shift) {
    using page_question::Key;
    for (const auto& q : g_questions) {
        if (!q->shown || window_of(q->box) != window) continue;
        GtkWidget* focus = gtk_window_get_focus(window);
        const std::uint64_t number = q->number;
        const Key what = page_question::key(keyval, ctrl_or_alt, shift, focus_of(*q, focus), g_get_monotonic_time() - q->shown_at);
        switch (what) {
        case Key::NotMine: return -1;
        case Key::ToWidget: return 0;
        case Key::Swallow: return 1;
        case Key::Cancel: finish(number, false, true); return 1;
        case Key::Main: finish(number, true, true); return 1;
        case Key::Press: gtk_button_clicked(reinterpret_cast<GtkButton*>(focus)); return 1;
        case Key::Next:
        case Key::Previous: {
            std::vector<GtkWidget*> stops;
            for (GtkWidget* w : {q->entry, q->tick, q->other, q->main})
                if (w) stops.push_back(w);
            const std::size_t at = static_cast<std::size_t>(std::find(stops.begin(), stops.end(), focus) - stops.begin());
            const std::size_t step = what == Key::Next ? 1 : stops.size() - 1;
            gtk_widget_grab_focus(stops[at == stops.size() ? 0 : (at + step) % stops.size()]);
            return 1;
        }
        }
    }
    return -1;
}

// ==================== THE BOX ====================
inline void set_accessible(GtkWidget* widget, const std::string& name, bool alert) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto set_name = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    static const auto set_role = reinterpret_cast<void (*)(gpointer, int)>(dlsym(RTLD_DEFAULT, "atk_object_set_role"));
    gpointer a = accessible ? accessible(widget) : nullptr;
    if (!a) return;
    if (set_name) set_name(a, name.c_str());
    if (alert && set_role) set_role(a, 2);  // ATK_ROLE_ALERT: ATK has no separate alert dialog
}

inline GtkWidget* wrapped(GtkWidget* label) {
    GtkLabel* l = reinterpret_cast<GtkLabel*>(label);
    gtk_label_set_line_wrap(l, 1);
    gtk_label_set_line_wrap_mode(l, 2);  // PANGO_WRAP_WORD_CHAR: a long word never widens the box
    gtk_label_set_max_width_chars(l, 48);
    gtk_label_set_xalign(l, 0.0f);
    return label;
}

inline GtkWidget* button(GtkWidget* row, const char* words, std::uint64_t number, bool main) {
    GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(words).c_str());
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "plain-btn");
    if (main) gtk_style_context_add_class(gtk_widget_get_style_context(b), "page-question-main");
    struct Press { std::uint64_t number; bool main; };
    g_signal_connect_data(b, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
        const Press p = *static_cast<Press*>(d);
        finish(p.number, p.main, true);
    }), new Press{number, main}, +[](gpointer d, void*) { delete static_cast<Press*>(d); }, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(row), b, 0, 0, 0);
    return b;
}

inline void build(Question& q, bool own_window) {
    if (!own_window && !g_tab_area) return;
    const std::string title = ui_i18n::say(q.title);
    // The page's own words go in as they are: never markup, never through say().
    const std::string words = q.kind == page_question::Kind::BeforeUnload ? ui_i18n::say(q.message) : q.message;
    q.box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    g_object_ref(q.box);
    gtk_widget_set_name(q.box, "page-question");
    GtkWidget* head = gtk_label_new(title.c_str());
    gtk_widget_set_name(head, "page-question-title");
    gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(head), 1);  // PANGO_ELLIPSIZE_START: the end of the host stays
    gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(head), 48);
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(head), 0.0f);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(q.box), head, 0, 0, 0);
    if (!words.empty()) {
        GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
        GtkScrolledWindow* sw = reinterpret_cast<GtkScrolledWindow*>(scroll);
        gtk_scrolled_window_set_policy(sw, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_width(sw, 1);
        gtk_scrolled_window_set_propagate_natural_height(sw, 1);
        gtk_scrolled_window_set_max_content_height(sw, 140);  // longer text scrolls, the buttons stay in sight
        gtk_container_add(reinterpret_cast<GtkContainer*>(scroll), wrapped(gtk_label_new(words.c_str())));
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(q.box), scroll, 0, 0, 0);
    }
    if (q.kind == page_question::Kind::Prompt) {
        q.entry = gtk_entry_new();
        gtk_entry_set_width_chars(reinterpret_cast<GtkEntry*>(q.entry), 12);
        gtk_entry_set_text(reinterpret_cast<GtkEntry*>(q.entry), q.preset.c_str());
        set_accessible(q.entry, words.empty() ? title : words, false);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(q.box), q.entry, 0, 0, 0);
    }
    if (q.offer) {
        q.tick = gtk_check_button_new_with_label(ui_i18n::say(page_question::silence_words()).c_str());
        GList* parts = gtk_container_get_children(reinterpret_cast<GtkContainer*>(q.tick));
        if (parts) wrapped(static_cast<GtkWidget*>(parts->data));
        g_list_free(parts);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(q.box), q.tick, 0, 0, 0);
    }
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(row, GTK_ALIGN_END);
    if (const char* other = page_question::other_button(q.kind)) q.other = button(row, other, q.number, false);
    q.main = button(row, page_question::main_button(q.kind), q.number, true);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(q.box), row, 0, 0, 0);
    set_accessible(q.box, words.empty() ? title : title + ". " + words, true);
    gtk_widget_show_all(q.box);
    gtk_widget_hide(q.box);
    gtk_widget_set_no_show_all(q.box, 1);
    if (!own_window) {
        gtk_widget_set_halign(q.box, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(q.box, GTK_ALIGN_START);
        gtk_widget_set_margin_top(q.box, 8);
        gtk_widget_set_margin_start(q.box, 8);
        gtk_widget_set_margin_end(q.box, 8);
        gtk_overlay_add_overlay(g_tab_area, q.box);
        return;
    }
    q.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    g_object_ref(q.window);
    GtkWindow* w = reinterpret_cast<GtkWindow*>(q.window);
    gtk_widget_set_name(q.window, "horeyeus-window");
    gtk_window_set_title(w, title.c_str());
    gtk_window_set_resizable(w, 0);
    gtk_window_set_type_hint(w, 1);  // GDK_WINDOW_TYPE_HINT_DIALOG
    if (GtkWindow* parent = window_of(reinterpret_cast<GtkWidget*>(q.view))) {
        gtk_window_set_transient_for(w, parent);
        gtk_window_set_position(w, 4);  // GTK_WIN_POS_CENTER_ON_PARENT
    }
    // A group of its own: the grab of the AI panel's popover would otherwise take every click meant for this window.
    GtkWindowGroup* group = gtk_window_group_new();
    gtk_window_group_add_window(group, w);
    g_object_unref(group);  // the window keeps it
    gtk_widget_set_size_request(q.box, 320, -1);
    gtk_container_add(reinterpret_cast<GtkContainer*>(q.window), q.box);
    horeyeus_signal_connect(q.window, "delete-event", reinterpret_cast<GCallback>(+[](GtkWidget* window, GdkEvent*, gpointer) -> gboolean {
        for (const auto& open : g_questions)
            if (open->window == window) { finish(open->number, false, true); break; }
        return 1;  // finish() has destroyed it
    }), nullptr);
    horeyeus_signal_connect(q.window, "key-press-event", reinterpret_cast<GCallback>(+[](GtkWidget* window, GdkEvent* event, gpointer) -> gboolean {
        guint keyval = 0, state = 0;
        gdk_event_get_keyval(event, &keyval);
        gdk_event_get_state(event, &state);
        return key(reinterpret_cast<GtkWindow*>(window), keyval, (state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) != 0,
                   (state & GDK_SHIFT_MASK) != 0) == 1;
    }), nullptr);
}

// The keyboard goes into a box that came in front, but never away from a text field or another page the user is on.
inline gboolean take_focus(gpointer data) {
    Question* q = question(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(data)));
    if (!q || !q->shown) return 0;
    GtkWindow* window = window_of(q->box);
    if (!window) return 0;
    GtkWidget* focus = gtk_window_get_focus(window);
    if (focus && focus != reinterpret_cast<GtkWidget*>(q->view) && !inside(focus, q->box) &&
        (g_type_check_instance_is_a(focus, gtk_entry_get_type()) || g_type_check_instance_is_a(focus, webkit_web_view_get_type())))
        return 0;
    gtk_widget_grab_focus(q->entry ? q->entry : q->main);
    return 0;
}

inline void show(Question& q, bool own_window) {
    if (!q.box) build(q, own_window);
    if (!q.box || q.shown) return;
    q.shown = true;
    q.shown_at = g_get_monotonic_time();
    gtk_widget_show(q.box);
    if (q.window) {
        gtk_widget_show(q.window);
        gtk_window_present(reinterpret_cast<GtkWindow*>(q.window));
    }
    // Later: select_tab gives the page the focus after the view came on screen.
    g_idle_add(take_focus, reinterpret_cast<gpointer>(static_cast<std::uintptr_t>(q.number)));
}

inline void hide(Question& q) {
    if (!q.shown) return;
    q.shown = false;
    gtk_widget_hide(q.window ? q.window : q.box);
}

// Shows what belongs on screen: one card over the tabs, and one window for each other view that is visible.
inline void sync() {
    bool card = false;
    std::vector<WebKitWebView*> windows;
    for (const auto& q : g_questions) {
        const ViewState* s = state_of(q->view);
        const bool own = s && s->own_window;
        bool want = s && gtk_widget_get_mapped(reinterpret_cast<GtkWidget*>(q->view));
        if (want && own) {
            want = std::find(windows.begin(), windows.end(), q->view) == windows.end();
            windows.push_back(q->view);
        } else if (want) {
            want = !card;
            card = true;
        }
        if (want) show(*q, own);
        else hide(*q);
    }
}

// ==================== THE VIEW ====================
inline gboolean asked(WebKitWebView* view, WebKitScriptDialog* dialog, gpointer) {
    ViewState* s = state_of(view);
    if (!s) return 0;
    const auto kind = static_cast<page_question::Kind>(webkit_script_dialog_get_dialog_type(dialog));
    // The same way out as below for one that is only noted: confirmed = false is "Stay".
    if (kind == page_question::Kind::BeforeUnload && !s->repeat.silent && g_leave.note_only && g_leave.note_only(view)) {
        webkit_script_dialog_confirm_set_confirmed(dialog, 0);
        return 1;
    }
    const page_question::Repeat::Ask ask = s->repeat.ask(!page_question::own_page(s->committed));
    if (ask.answer_now) {
        // Not closed here: the engine reads its dialog again after the signal, and a dialog closed inside it is gone by
        // then (a crash). One that nobody kept is closed by the engine itself, with the answer set now.
        const page_question::Reply reply = page_question::silenced(kind);
        if (reply.set_confirmed) webkit_script_dialog_confirm_set_confirmed(dialog, reply.confirmed ? 1 : 0);
        return 1;
    }
    auto q = std::make_unique<Question>();
    q->view = view;
    q->dialog = webkit_script_dialog_ref(dialog);
    q->kind = kind;
    const gchar* uri = webkit_web_view_get_uri(view);
    q->uri = uri ? uri : "";
    q->title = page_question::title(s->committed);
    const gchar* text = webkit_script_dialog_get_message(dialog);
    q->message = page_question::message(kind, text ? text : "");
    if (kind == page_question::Kind::Prompt) {
        const gchar* preset = webkit_script_dialog_prompt_get_default_text(dialog);
        q->preset = page_question::clean(preset ? preset : "", false, false);
    }
    q->offer = ask.offer;
    q->number = ++g_numbers;
    g_questions.push_back(std::move(q));
    if (kind == page_question::Kind::BeforeUnload && g_leave.came_up) g_leave.came_up(view);
    sync();
    return 1;  // answered later, see finish()
}

// Once for every view that may ask. own_window: not a tab (AI panel, pop-up window).
inline void attach(WebKitWebView* view, bool own_window) {
    auto* state = new ViewState;
    state->own_window = own_window;
    g_object_set_data_full(view, "pw-question", state, +[](gpointer d) { delete static_cast<ViewState*>(d); });
    horeyeus_signal_connect(view, "script-dialog", reinterpret_cast<GCallback>(asked), nullptr);
    horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent ev, gpointer) {
        ViewState* s = state_of(v);
        if (!s || ev == WEBKIT_LOAD_FINISHED) return;
        if (ev != WEBKIT_LOAD_COMMITTED) { drop(v, true); return; }  // "leave this page?" is about this very load
        const gchar* uri = webkit_web_view_get_uri(v);
        s->committed = uri ? uri : "";
        drop(v);
        s->repeat.new_load();
    }), nullptr);
    // The address changes while the page waits for an answer only when the user sent the tab elsewhere.
    horeyeus_signal_connect(view, "notify::uri", reinterpret_cast<GCallback>(+[](GObject* obj, void*, gpointer) {
        WebKitWebView* v = reinterpret_cast<WebKitWebView*>(obj);
        const gchar* uri = webkit_web_view_get_uri(v);
        for (const auto& q : g_questions)
            if (q->view == v && q->uri != (uri ? uri : "")) { drop(v); return; }
    }), nullptr);
    horeyeus_signal_connect(view, "web-process-terminated", reinterpret_cast<GCallback>(+[](WebKitWebView* v, gint, gpointer) {
        drop(v);
    }), nullptr);
    horeyeus_signal_connect(view, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* v, gpointer) {
        drop(reinterpret_cast<WebKitWebView*>(v));
    }), nullptr);
    for (const char* signal : {"map", "unmap"})
        horeyeus_signal_connect(view, signal, reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) { sync(); }), nullptr);
}

}  // namespace horeyeus::page_question_gtk
