#pragma once
// Closing a tab with something unsent in it, the GTK side (by roman a. s. arco). Included by browser_ui.cpp only.
//
// ask() puts the same two questions to a list of tabs: "is there typed text?" (a script in a world of its own, which
// answers only yes or no) and the engine's try_close, which runs the page's "beforeunload". Every tab is named by its
// tab_id; nothing of the app is touched here, the caller gets the results in `done`, from an idle, and only while the
// app lives. show_box() is PEROW's own box about one tab. The text a user typed never leaves the page.

#include "app_alive.hpp"
#include "close_question.hpp"
#include "gtk_page_question.hpp"
#include "page_identity.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <dlfcn.h>

namespace horeyeus::close_question_gtk {

struct Tab {
    std::uint64_t id = 0;
    WebKitWebView* view = nullptr;
    GtkWidget* title = nullptr;  // dimmed while the page is asked
    bool at_once = false;        // nothing to ask: asleep, never loaded, a page of PEROW, Driftline
};

struct Result {
    std::uint64_t id = 0;
    close_question::Reason reason = close_question::Reason::None;  // None: close it
    bool kept = false;  // "Stay", or the page moved on, or the view went away: leave this tab alone
};

using Done = std::function<void(std::vector<Result>)>;
using Front = std::function<void(std::uint64_t)>;  // brings a tab to the front

namespace detail {

struct Entry {
    Tab tab;
    close_question::Answers answers;
    bool resolved = false;
    Result result;
};

struct Batch {
    std::uint64_t number = 0;
    std::vector<Entry> entries;
    bool quiet = false;  // a page's own question is only noted (several tabs)
    bool ask_typed = true;
    bool starting = true;
    gint64 started = 0;
    guint limit = 0, dim = 0;  // timers
    Front front;
    Done done;
};

struct Box {
    std::uint64_t id = 0;
    WebKitWebView* view = nullptr;
    GtkWidget* box = nullptr;  // a reference of our own
    GtkWidget *close = nullptr, *keep = nullptr;
    bool shown = false;
    gint64 shown_at = 0;
    std::function<void()> on_close;
};

inline std::vector<std::unique_ptr<Batch>> g_batches;
inline std::vector<std::unique_ptr<Box>> g_boxes;
inline std::uint64_t g_numbers = 0;

constexpr gint64 kPressGraceUs = 500 * 1000;  // fast typing closes nothing

inline bool gone(WebKitWebView* view) { return g_object_get_data(view, "pw-close-gone") != nullptr; }

inline Batch* batch(std::uint64_t number) {
    for (const auto& b : g_batches)
        if (b->number == number) return b.get();
    return nullptr;
}

// The tab of `view` that is still waiting for an answer.
inline Entry* waiting(WebKitWebView* view, Batch** of = nullptr) {
    for (const auto& b : g_batches)
        for (Entry& e : b->entries)
            if (!e.resolved && e.tab.view == view) {
                if (of) *of = b.get();
                return &e;
            }
    return nullptr;
}

inline void resolve(Entry& e, close_question::Reason reason, bool kept) {
    e.resolved = true;
    e.result = {e.tab.id, reason, kept};
    e.tab.view = nullptr;
    if (e.tab.title) {
        gtk_widget_set_opacity(e.tab.title, 1.0);
        g_object_unref(e.tab.title);
        e.tab.title = nullptr;
    }
}

inline void finish_if_done(std::uint64_t number) {
    auto it = std::find_if(g_batches.begin(), g_batches.end(), [number](const auto& b) { return b->number == number; });
    if (it == g_batches.end() || (*it)->starting) return;
    for (const Entry& e : (*it)->entries)
        if (!e.resolved) return;
    const std::unique_ptr<Batch> b = std::move(*it);
    g_batches.erase(it);
    if (b->limit) g_source_remove(b->limit);
    if (b->dim) g_source_remove(b->dim);
    struct Later { std::shared_ptr<std::atomic<bool>> alive; Done done; std::vector<Result> results; };
    auto* later = new Later{app_alive_flag(), std::move(b->done), {}};
    for (const Entry& e : b->entries) later->results.push_back(e.result);
    g_idle_add(+[](gpointer d) -> gboolean {
        const std::unique_ptr<Later> l(static_cast<Later*>(d));
        if (l->alive && l->alive->load() && l->done) l->done(std::move(l->results));
        return 0;
    }, later);
}

// Looks at one tab's answers; `late`: the time limit is over.
inline void judge(const Batch& b, Entry& e, bool late) {
    using close_question::Reason;
    using close_question::Verdict;
    if (e.resolved) return;
    const long long elapsed = late ? close_question::kAnswerMs : (g_get_monotonic_time() - b.started) / 1000;
    switch (close_question::verdict(e.answers, elapsed, b.ask_typed)) {
    case Verdict::Wait: return;
    case Verdict::CloseNow: resolve(e, Reason::None, false); return;
    case Verdict::AskTyped: resolve(e, Reason::Typed, false); return;
    case Verdict::PageAsks:
        if (b.quiet) resolve(e, Reason::Page, false);  // else the page's box is open: finish() ends it
        return;
    }
}

inline void judge_view(WebKitWebView* view) {
    Batch* b = nullptr;
    Entry* e = waiting(view, &b);
    if (!e) return;
    const std::uint64_t number = b->number;
    judge(*b, *e, false);
    finish_if_done(number);
}

// ---- the page's own question (gtk_page_question.hpp)
inline bool note_only(WebKitWebView* view) {
    Batch* b = nullptr;
    Entry* e = waiting(view, &b);
    if (!e || !b->quiet) return false;
    e->answers.page_asks = true;
    const std::uint64_t number = b->number;
    judge(*b, *e, false);
    finish_if_done(number);  // `done` runs from an idle
    return true;
}

inline void came_up(WebKitWebView* view) {
    Batch* b = nullptr;
    Entry* e = waiting(view, &b);
    if (!e || b->quiet) return;
    e->answers.page_asks = true;  // no time limit while the box is open
    if (e->tab.title) gtk_widget_set_opacity(e->tab.title, 1.0);
    // Later: this runs inside the "script-dialog" signal.
    struct Show { std::shared_ptr<std::atomic<bool>> alive; Front front; std::uint64_t id; };
    g_idle_add(+[](gpointer d) -> gboolean {
        const std::unique_ptr<Show> s(static_cast<Show*>(d));
        if (s->alive && s->alive->load() && s->front) s->front(s->id);
        return 0;
    }, new Show{app_alive_flag(), b->front, e->tab.id});
}

inline void ended(WebKitWebView* view, bool leave) {
    Batch* b = nullptr;
    Entry* e = waiting(view, &b);
    if (!e || b->quiet || !e->answers.page_asks) return;
    const std::uint64_t number = b->number;
    resolve(*e, close_question::Reason::None, !leave);
    finish_if_done(number);
}

// ---- the box about typed text
inline void remove_box(std::size_t at) {
    const std::unique_ptr<Box> b = std::move(g_boxes[at]);
    g_boxes.erase(g_boxes.begin() + static_cast<std::ptrdiff_t>(at));
    gtk_widget_destroy(b->box);
    g_object_unref(b->box);
}

inline void answer(std::uint64_t id, bool close) {
    for (std::size_t i = 0; i < g_boxes.size(); ++i) {
        if (g_boxes[i]->id != id) continue;
        WebKitWebView* view = g_boxes[i]->view;
        std::function<void()> on_close = std::move(g_boxes[i]->on_close);
        const bool shown = g_boxes[i]->shown;
        remove_box(i);
        if (!close) {
            if (shown) gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(view));
            return;
        }
        struct Later { std::shared_ptr<std::atomic<bool>> alive; std::function<void()> fn; };
        g_idle_add(+[](gpointer d) -> gboolean {  // closing destroys the button that is being handled
            const std::unique_ptr<Later> l(static_cast<Later*>(d));
            if (l->alive && l->alive->load() && l->fn) l->fn();
            return 0;
        }, new Later{app_alive_flag(), std::move(on_close)});
        return;
    }
}

inline gboolean take_focus(gpointer data) {
    for (const auto& b : g_boxes)
        if (b->id == static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(data)) && b->shown) gtk_widget_grab_focus(b->keep);
    return 0;
}

// A box is on screen only while its tab is.
inline void sync_boxes() {
    for (const auto& b : g_boxes) {
        const bool want = gtk_widget_get_mapped(reinterpret_cast<GtkWidget*>(b->view)) != 0;
        if (want == b->shown) continue;
        b->shown = want;
        if (!want) { gtk_widget_hide(b->box); continue; }
        b->shown_at = g_get_monotonic_time();
        gtk_widget_show(b->box);
        // Later: select_tab gives the page the focus after the view came on screen.
        g_idle_add(take_focus, reinterpret_cast<gpointer>(static_cast<std::uintptr_t>(b->id)));
    }
}

inline GtkWidget* box_button(GtkWidget* row, const char* words, std::uint64_t id, bool close) {
    GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(words).c_str());
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "plain-btn");
    if (!close) gtk_style_context_add_class(gtk_widget_get_style_context(b), "page-question-main");
    struct Press { std::uint64_t id; bool close; };
    g_signal_connect_data(b, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
        const Press p = *static_cast<Press*>(d);
        for (const auto& open : g_boxes)  // a key press that reached the button itself
            if (open->id == p.id && g_get_monotonic_time() - open->shown_at < kPressGraceUs && p.close) return;
        answer(p.id, p.close);
    }), new Press{id, close}, +[](gpointer d, void*) { delete static_cast<Press*>(d); }, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(row), b, 0, 0, 0);
    return b;
}

// The view is gone, crashed or shows something else: what waits for it or asks about it ends.
inline void left(WebKitWebView* view, bool close_waiting) {
    Batch* b = nullptr;
    if (Entry* e = waiting(view, &b)) {
        const std::uint64_t number = b->number;
        resolve(*e, close_question::Reason::None, !close_waiting);
        finish_if_done(number);
    }
    for (std::size_t i = 0; i < g_boxes.size();) {
        if (g_boxes[i]->view == view) remove_box(i);
        else ++i;
    }
}

}  // namespace detail

inline bool can_ask() { return dlsym(RTLD_DEFAULT, "webkit_web_view_try_close") != nullptr; }

// True while the tab's page is asked or PEROW's box about it is open: a second request does nothing.
inline bool pending(std::uint64_t id) {
    for (const auto& b : detail::g_batches)
        for (const detail::Entry& e : b->entries)
            if (e.tab.id == id) return true;
    for (const auto& b : detail::g_boxes)
        if (b->id == id) return true;
    return false;
}

// "Keep the tab" for the box about `id`; false when there is none.
inline bool keep(std::uint64_t id) {
    for (const auto& b : detail::g_boxes)
        if (b->id == id) { detail::answer(id, false); return true; }
    return false;
}

// Asks all `tabs` at the same time, with one time limit. quiet: a page's own question is answered "Stay" and only noted
// (Reason::Page); else its box "Leave this page?" is shown and the tab waits for it. `done` gets one result per tab.
inline void ask(const std::vector<Tab>& tabs, bool quiet, bool ask_typed, Front front, Done done) {
    using namespace detail;
    static const auto try_close = reinterpret_cast<void (*)(WebKitWebView*)>(dlsym(RTLD_DEFAULT, "webkit_web_view_try_close"));
    auto owned = std::make_unique<Batch>();
    Batch& b = *owned;
    const std::uint64_t number = b.number = ++g_numbers;
    b.quiet = quiet;
    b.ask_typed = ask_typed;
    b.front = std::move(front);
    b.done = std::move(done);
    b.started = g_get_monotonic_time();
    for (const Tab& t : tabs) {
        Entry e;
        e.tab = t;
        if (e.tab.title) g_object_ref(e.tab.title);
        if (t.at_once || !t.view || !try_close || gone(t.view)) resolve(e, close_question::Reason::None, false);
        b.entries.push_back(e);
    }
    g_batches.push_back(std::move(owned));
    const auto data = reinterpret_cast<gpointer>(static_cast<std::uintptr_t>(number));
    b.limit = g_timeout_add(static_cast<guint>(close_question::kAnswerMs), +[](gpointer d) -> gboolean {
        const std::uint64_t n = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(d));
        if (Batch* late = detail::batch(n)) {
            late->limit = 0;
            for (Entry& e : late->entries) judge(*late, e, true);
            finish_if_done(n);
        }
        return 0;
    }, data);
    b.dim = g_timeout_add(static_cast<guint>(close_question::kDimAfterMs), +[](gpointer d) -> gboolean {
        if (Batch* slow = detail::batch(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(d)))) {
            slow->dim = 0;
            for (Entry& e : slow->entries)
                if (e.tab.title && !e.answers.page_asks) gtk_widget_set_opacity(e.tab.title, 0.6);  // as a sleeping tab
        }
        return 0;
    }, data);
    // By index and looked up again: an answer may come while the next tab is told.
    for (std::size_t i = 0; i < b.entries.size(); ++i) {
        Entry& e = b.entries[i];
        if (e.resolved) continue;
        WebKitWebView* view = e.tab.view;
        if (ask_typed) {
            struct Looked { std::shared_ptr<std::atomic<bool>> alive; std::uint64_t number, id; };
            const std::string js = close_question::typed_text_js();
            webkit_web_view_evaluate_javascript(
                view, js.c_str(), -1, page_identity::kSwitchWorld, nullptr, nullptr,
                +[](GObject* src, GAsyncResult* res, gpointer d) {
                    const std::unique_ptr<Looked> l(static_cast<Looked*>(d));
                    GError* err = nullptr;
                    JSCValue* val = webkit_web_view_evaluate_javascript_finish(reinterpret_cast<WebKitWebView*>(src), res, &err);
                    if (err) g_error_free(err);
                    const bool typed = val && jsc_value_is_boolean(val) && jsc_value_to_boolean(val);
                    if (val) g_object_unref(val);
                    if (!l->alive || !l->alive->load()) return;
                    Batch* of = detail::batch(l->number);
                    if (!of) return;
                    for (Entry& found : of->entries)
                        if (found.tab.id == l->id && !found.resolved) {
                            found.answers.script_done = true;
                            found.answers.typed = typed;
                            judge(*of, found, false);
                        }
                    finish_if_done(l->number);
                },
                new Looked{app_alive_flag(), number, e.tab.id});
        }
        // Already asking about leaving (the user was on the way elsewhere): that box decides.
        bool asks = false;
        for (const auto& q : page_question_gtk::g_questions)
            if (q->view == view && q->kind == page_question::Kind::BeforeUnload) asks = true;
        if (asks) came_up(view);
        else try_close(view);
    }
    b.starting = false;
    finish_if_done(number);
}

// PEROW's own box "Close this tab?" over the page area. `name` is close_question::name_of(). The caller brings the tab
// to the front; `on_close` runs from an idle after "Close anyway".
inline void show_box(std::uint64_t id, WebKitWebView* view, const std::string& name, std::function<void()> on_close) {
    using page_question_gtk::g_tab_area;
    using page_question_gtk::wrapped;
    if (!g_tab_area || !view || pending(id)) return;
    auto b = std::make_unique<detail::Box>();
    b->id = id;
    b->view = view;
    b->on_close = std::move(on_close);
    const std::string title = ui_i18n::say(close_question::one_title());
    const std::string words = ui_i18n::say(close_question::one_text(name));
    b->box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    g_object_ref(b->box);
    gtk_widget_set_name(b->box, "page-question");
    GtkWidget* head = gtk_label_new(title.c_str());
    gtk_widget_set_name(head, "page-question-title");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(b->box), wrapped(head), 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(b->box), wrapped(gtk_label_new(words.c_str())), 0, 0, 0);
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(row, GTK_ALIGN_END);
    b->close = detail::box_button(row, close_question::one_close_button(), id, true);
    b->keep = detail::box_button(row, close_question::one_keep_button(), id, false);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(b->box), row, 0, 0, 0);
    page_question_gtk::set_accessible(b->box, title + ". " + words, true);
    gtk_widget_show_all(b->box);
    gtk_widget_hide(b->box);
    gtk_widget_set_no_show_all(b->box, 1);
    gtk_widget_set_halign(b->box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(b->box, GTK_ALIGN_START);
    gtk_widget_set_margin_top(b->box, 8);
    gtk_widget_set_margin_start(b->box, 8);
    gtk_widget_set_margin_end(b->box, 8);
    gtk_overlay_add_overlay(g_tab_area, b->box);
    detail::g_boxes.push_back(std::move(b));
    detail::sync_boxes();
}

// A key press of the browser window, like page_question_gtk::key. -1: not about the box; 0: for the widget; 1: used up.
inline int key(GtkWindow* window, guint keyval, bool ctrl_or_alt, bool shift) {
    (void)shift;  // two buttons: forwards and backwards are the same
    for (const auto& b : detail::g_boxes) {
        if (!b->shown || page_question_gtk::window_of(b->box) != window) continue;
        GtkWidget* focus = gtk_window_get_focus(window);
        const bool on_button = focus && (focus == b->close || focus == b->keep);
        if (ctrl_or_alt || (!on_button && focus != reinterpret_cast<GtkWidget*>(b->view))) return -1;
        if (keyval == 0xff1b) { detail::answer(b->id, false); return 1; }  // Escape
        if (keyval == 0xff09 || keyval == 0xfe20) {                       // Tab
            gtk_widget_grab_focus(focus == b->keep ? b->close : b->keep);
            return 1;
        }
        if (!on_button) return -1;
        if (keyval == 0xff0d || keyval == 0xff8d || keyval == 0xfe34 || keyval == 0x20 || keyval == 0xff80) {  // Enter, Space
            if (g_get_monotonic_time() - b->shown_at >= detail::kPressGraceUs)
                gtk_button_clicked(reinterpret_cast<GtkButton*>(focus));
            return 1;
        }
        return keyval >= 0xffbe && keyval <= 0xffe0 ? -1 : 0;  // F1 ... F35
    }
    return -1;
}

// Once for every tab's view.
inline void attach(WebKitWebView* view) {
    page_question_gtk::g_leave = {detail::note_only, detail::came_up, detail::ended};
    // A page's own window.close() does nothing to a tab: only a tab that was told to close acts on this signal.
    horeyeus_signal_connect(view, "close", reinterpret_cast<GCallback>(+[](WebKitWebView* v, gpointer) {
        if (detail::Entry* e = detail::waiting(v)) {
            e->answers.close_done = true;
            detail::judge_view(v);
        }
    }), nullptr);
    horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent ev, gpointer) {
        if (ev == WEBKIT_LOAD_FINISHED) return;
        g_object_set_data(v, "pw-close-gone", nullptr);
        detail::left(v, false);
    }), nullptr);
    horeyeus_signal_connect(view, "web-process-terminated", reinterpret_cast<GCallback>(+[](WebKitWebView* v, gint, gpointer) {
        g_object_set_data(v, "pw-close-gone", v);
        detail::left(v, true);  // nothing left to lose for a tab that was told to close
    }), nullptr);
    horeyeus_signal_connect(view, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* v, gpointer) {
        detail::left(reinterpret_cast<WebKitWebView*>(v), false);
    }), nullptr);
    for (const char* signal : {"map", "unmap"})
        horeyeus_signal_connect(view, signal, reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) { detail::sync_boxes(); }), nullptr);
}

}  // namespace horeyeus::close_question_gtk
