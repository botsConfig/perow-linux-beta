#pragma once
// Closing a tab with something unsent in it, the GTK side (by roman a. s. arco). Included by browser_ui.cpp only.
//
// ask() puts the same two questions to a list of tabs: "is there typed text?" (a script in a world of its own, which
// answers only yes or no) and the engine's try_close, which runs the page's "beforeunload". Every tab is named by its
// tab_id; nothing of the app is touched here, the caller gets the results in `done`, from an idle, and only while the
// app lives. show_box() is PEROW's own box about one tab, show_pdf_box()
// the one about entries in a PDF, show_several() the one about several tabs. The text a user typed never leaves the page.

#include "app_alive.hpp"
#include "close_question.hpp"
#include "gtk_icons.hpp"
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
    bool pdf = false;            // the tab's PDF has entries that are not saved
};

struct Result {
    std::uint64_t id = 0;
    close_question::Reason reason = close_question::Reason::None;  // None: close it
    bool kept = false;  // "Stay", or the page moved on, or the view went away: leave this tab alone
};

using Done = std::function<void(std::vector<Result>)>;
using Front = std::function<void(std::uint64_t)>;  // brings a tab to the front

// One line of the box about several tabs: a tab that has something to lose.
struct Row {
    std::uint64_t id = 0;
    std::string name, site;  // close_question::name_of() and the host; plain text
    close_question::Reason reason = close_question::Reason::None;
    bool isolated = false, tor = false;
};

// What the buttons of that box do. Each runs from an idle, only while the app lives.
struct SeveralAnswers {
    std::function<void()> all, others, cancel;
    std::function<void(std::uint64_t)> go;  // a click on a line
};

// What the buttons of the box about a PDF do. Each runs from an idle, only while the app lives. `save` leaves the box
// open: pdf_box_done() or pdf_box_failed() says how it went.
struct PdfAnswers {
    std::function<void()> save, leave, keep;
};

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
    std::function<void()> on_close, on_keep;
    // The box about a PDF only: close is "Close without saving", keep is "Cancel".
    GtkWidget *save = nullptr, *text = nullptr;
    bool saving = false;
    std::function<void()> on_save;
};

struct Several {
    GtkWidget* box = nullptr;  // a reference of our own
    std::vector<GtkWidget*> stops;  // the lines, then Cancel, Close the others, Close all
    std::vector<std::uint64_t> listed;
    gint64 shown_at = 0;
    SeveralAnswers answers;
};

inline std::vector<std::unique_ptr<Batch>> g_batches;
inline std::vector<std::unique_ptr<Box>> g_boxes;
inline std::unique_ptr<Several> g_several;  // at most one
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
    page_question_gtk::clear_shadow();
}

inline void later(std::function<void()> fn) {
    if (!fn) return;
    struct Later { std::shared_ptr<std::atomic<bool>> alive; std::function<void()> fn; };
    g_idle_add(+[](gpointer d) -> gboolean {  // closing destroys the button that is being handled
        const std::unique_ptr<Later> l(static_cast<Later*>(d));
        if (l->alive && l->alive->load()) l->fn();
        return 0;
    }, new Later{app_alive_flag(), std::move(fn)});
}

inline void answer(std::uint64_t id, bool close) {
    for (std::size_t i = 0; i < g_boxes.size(); ++i) {
        if (g_boxes[i]->id != id) continue;
        WebKitWebView* view = g_boxes[i]->view;
        std::function<void()> on_close = std::move(g_boxes[i]->on_close);
        std::function<void()> on_keep = std::move(g_boxes[i]->on_keep);
        const bool shown = g_boxes[i]->shown;
        remove_box(i);
        if (!close) {
            if (shown) gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(view));
            later(std::move(on_keep));
            return;
        }
        later(std::move(on_close));
        return;
    }
}

// ---- the box about several tabs
// `what`: the index in Several::stops.
inline void press_several(std::size_t what) {
    if (!g_several || what >= g_several->stops.size()) return;
    const std::size_t lines = g_several->listed.size();
    const bool closes = what > lines;
    if (closes && g_get_monotonic_time() - g_several->shown_at < kPressGraceUs) return;
    const std::unique_ptr<Several> s = std::move(g_several);
    gtk_widget_destroy(s->box);
    g_object_unref(s->box);
    page_question_gtk::clear_shadow();
    if (what == lines) later(s->answers.cancel);
    else if (what == lines + 1) later(s->answers.others);
    else if (what == lines + 2) later(s->answers.all);
    else if (s->answers.go) later([go = s->answers.go, id = s->listed[what]] { go(id); });
}

inline void press_when_clicked(GtkWidget* button, std::size_t what) {
    g_signal_connect_data(button, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
        press_several(static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(d)));
    }), reinterpret_cast<gpointer>(static_cast<std::uintptr_t>(what)), nullptr, 0);
}

inline GtkWidget* line_label(const std::string& text, const char* name, int chars) {
    GtkWidget* label = gtk_label_new(text.c_str());
    gtk_widget_set_name(label, name);
    GtkLabel* l = reinterpret_cast<GtkLabel*>(label);
    gtk_label_set_ellipsize(l, 3);  // PANGO_ELLIPSIZE_END
    gtk_label_set_max_width_chars(l, chars);
    gtk_label_set_xalign(l, 0.0f);
    return label;
}

inline GtkWidget* line_button(const Row& row) {
    GtkWidget* b = gtk_button_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "plain-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "close-question-line");
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkBox* in = reinterpret_cast<GtkBox*>(line);
    if (row.isolated || row.tor) gtk_box_pack_start(in, gtk_icons::make(row.tor ? "globe" : "shield", false, 14), 0, 0, 0);
    const std::string name = row.name.empty() ? ui_i18n::say(close_question::no_name()) : row.name;
    gtk_box_pack_start(in, line_label(name, "close-question-name", 28), 0, 0, 0);
    if (!row.site.empty() && row.site != row.name) gtk_box_pack_start(in, line_label(row.site, "close-question-site", 20), 0, 0, 0);
    const std::string why = close_question::reason_words(row.reason);
    if (!why.empty()) gtk_box_pack_start(in, line_label(ui_i18n::say(why), "close-question-site", 24), 0, 0, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(b), line);
    page_question_gtk::set_accessible(b, ui_i18n::say(close_question::go_to(row.name)), false);
    return b;
}

inline gboolean take_focus(gpointer data) {
    for (const auto& b : g_boxes)
        if (b->id == static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(data)) && b->shown) gtk_widget_grab_focus(b->save ? b->save : b->keep);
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

// ---- the box about a PDF
inline Box* pdf_box(std::uint64_t id) {
    for (const auto& b : g_boxes)
        if (b->id == id && b->save) return b.get();
    return nullptr;
}

inline void set_saving(Box& b, bool saving) {
    b.saving = saving;
    for (GtkWidget* button : {b.keep, b.close, b.save}) gtk_widget_set_sensitive(button, !saving);
}

// The box stays. Looked up again in the idle: a box that went away meanwhile saves nothing.
inline void press_save(std::uint64_t id) {
    Box* b = pdf_box(id);
    if (!b || b->saving) return;
    gtk_button_set_label(reinterpret_cast<GtkButton*>(b->save), ui_i18n::say(pdf_tools::saving_button()).c_str());
    set_saving(*b, true);
    later([id] {
        const Box* open = pdf_box(id);
        if (!open || !open->saving) return;
        const std::function<void()> save = open->on_save;  // may end the box
        if (save) save();
    });
}

inline GtkWidget* pdf_button(GtkWidget* row, const char* words, std::uint64_t id) {
    GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(words).c_str());
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "plain-btn");
    g_object_set_data(b, "pw-box-id", reinterpret_cast<gpointer>(static_cast<std::uintptr_t>(id)));
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(row), b, 0, 0, 0);
    return b;
}

inline void pdf_clicked(GtkButton* button, gpointer) {
    const auto id = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(g_object_get_data(button, "pw-box-id")));
    const Box* b = pdf_box(id);
    if (!b) return;
    GtkWidget* pressed = reinterpret_cast<GtkWidget*>(button);
    if (pressed == b->save) press_save(id);
    else if (pressed == b->keep) answer(id, false);
    else if (g_get_monotonic_time() - b->shown_at >= kPressGraceUs) answer(id, true);
}

// A key press while the box about a PDF is on screen; as key() below.
inline int pdf_key(const Box& b, GtkWidget* focus, guint keyval, bool ctrl_or_alt, bool shift) {
    GtkWidget* const stops[] = {b.keep, b.close, b.save};
    const auto at = static_cast<std::size_t>(std::find(std::begin(stops), std::end(stops), focus) - std::begin(stops));
    const bool inside = at < 3;
    const bool ours = inside || focus == reinterpret_cast<GtkWidget*>(b.view) || (b.saving && !focus);
    if (ctrl_or_alt || !ours) return -1;
    const bool press = keyval == 0xff0d || keyval == 0xff8d || keyval == 0xfe34 || keyval == 0x20 || keyval == 0xff80;  // Enter, Space
    const bool tab = keyval == 0xff09 || keyval == 0xfe20;
    if (keyval == 0xff1b) {  // Escape: Cancel
        if (!b.saving) answer(b.id, false);
        return 1;
    }
    if (tab) {
        const std::size_t step = (shift || keyval == 0xfe20) ? 2 : 1;
        if (!b.saving) gtk_widget_grab_focus(inside ? stops[(at + step) % 3] : b.save);
        return 1;
    }
    if (b.saving && press) return 1;
    if (!inside) return -1;
    if (press) {
        if (focus == b.keep || g_get_monotonic_time() - b.shown_at >= kPressGraceUs)
            gtk_button_clicked(reinterpret_cast<GtkButton*>(focus));
        return 1;
    }
    return keyval >= 0xffbe && keyval <= 0xffe0 ? -1 : 0;  // F1 ... F35
}

// The frame of a box about one tab: title, text and `row` of buttons; over the page area while its tab is on screen.
inline void place_box(std::unique_ptr<Box> b, const std::string& title, const std::string& words, GtkWidget* row) {
    using page_question_gtk::wrapped;
    b->box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    g_object_ref(b->box);
    gtk_widget_set_name(b->box, "page-question");
    GtkWidget* head = gtk_label_new(title.c_str());
    gtk_widget_set_name(head, "page-question-title");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(b->box), wrapped(head), 0, 0, 0);
    b->text = gtk_label_new(words.c_str());
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(b->box), wrapped(b->text), 0, 0, 0);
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
    gtk_overlay_add_overlay(page_question_gtk::g_tab_area, b->box);
    g_boxes.push_back(std::move(b));
    sync_boxes();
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
    if (detail::g_several)
        for (const std::uint64_t listed : detail::g_several->listed)
            if (listed == id) return true;
    return false;
}

// True while several tabs are asked or the box about them is open.
inline bool several_pending() {
    if (detail::g_several) return true;
    for (const auto& b : detail::g_batches)
        if (b->quiet) return true;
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
    if (quiet)  // what was already asked about one of these tabs alone ends: this round asks again
        for (const Tab& t : tabs) {
            keep(t.id);
            if (!t.view) continue;
            Batch* of = nullptr;
            if (const Entry* e = waiting(t.view, &of); e && !of->quiet && e->answers.page_asks) page_question_gtk::drop(t.view);
            left(t.view, false);
        }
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
        else if (t.pdf) resolve(e, close_question::Reason::Pdf, false);  // the page is not asked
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
        if (!asks) try_close(view);
        else if (quiet) note_only(view);
        else came_up(view);
    }
    b.starting = false;
    finish_if_done(number);
}

// PEROW's own box "Close this tab?" over the page area. `name` is close_question::name_of(). The caller brings the tab
// to the front; `on_close` runs from an idle after "Close anyway".
inline void show_box(std::uint64_t id, WebKitWebView* view, const std::string& name, std::function<void()> on_close,
                     std::function<void()> on_keep = {}) {
    if (!page_question_gtk::g_tab_area || !view || detail::g_several || pending(id)) return;
    auto b = std::make_unique<detail::Box>();
    b->id = id;
    b->view = view;
    b->on_close = std::move(on_close);
    b->on_keep = std::move(on_keep);
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(row, GTK_ALIGN_END);
    b->close = detail::box_button(row, close_question::one_close_button(), id, true);
    b->keep = detail::box_button(row, close_question::one_keep_button(), id, false);
    detail::place_box(std::move(b), ui_i18n::say(close_question::one_title()), ui_i18n::say(close_question::one_text(name)), row);
}

// PEROW's box "Save your entries?" about the PDF of a tab, on the terms of show_box(). `file_name` is short plain text;
// `closing` false: the tab goes elsewhere. "Save" keeps the box open and busy until one of the two calls below.
inline void show_pdf_box(std::uint64_t id, WebKitWebView* view, const std::string& file_name, bool closing, PdfAnswers answers) {
    GtkWidget* area = reinterpret_cast<GtkWidget*>(page_question_gtk::g_tab_area);
    if (!area || !view || detail::g_several || pending(id)) return;
    auto b = std::make_unique<detail::Box>();
    b->id = id;
    b->view = view;
    b->on_save = std::move(answers.save);
    b->on_close = std::move(answers.leave);
    b->on_keep = std::move(answers.keep);
    const bool narrow = gtk_widget_get_allocated_width(area) < 480;  // the buttons under each other
    GtkWidget* row = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, 6);
    if (!narrow) gtk_widget_set_halign(row, GTK_ALIGN_END);
    b->keep = detail::pdf_button(row, pdf_tools::cancel_button(), id);
    b->close = detail::pdf_button(row, closing ? pdf_tools::close_button() : pdf_tools::leave_button(), id);
    b->save = detail::pdf_button(row, pdf_tools::save_button(), id);
    gtk_style_context_add_class(gtk_widget_get_style_context(b->save), "page-question-main");
    for (GtkWidget* button : {b->keep, b->close, b->save})
        g_signal_connect_data(button, "clicked", reinterpret_cast<GCallback>(detail::pdf_clicked), nullptr, nullptr, 0);
    detail::place_box(std::move(b), ui_i18n::say(pdf_tools::question_title()), ui_i18n::say(pdf_tools::question_text(file_name)), row);
}

// The save did not work: the box says so and offers it again.
inline void pdf_box_failed(std::uint64_t id) {
    detail::Box* b = detail::pdf_box(id);
    if (!b) return;
    const std::string words = ui_i18n::say(pdf_tools::failed_text());
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(b->text), words.c_str());
    gtk_button_set_label(reinterpret_cast<GtkButton*>(b->save), ui_i18n::say(pdf_tools::retry_button()).c_str());
    page_question_gtk::set_accessible(b->box, ui_i18n::say(pdf_tools::question_title()) + ". " + words, true);
    detail::set_saving(*b, false);
    if (b->shown) gtk_widget_grab_focus(b->save);
}

// Removes the box; nothing of it is called.
inline void pdf_box_done(std::uint64_t id) {
    for (std::size_t i = 0; i < detail::g_boxes.size(); ++i) {
        const detail::Box& b = *detail::g_boxes[i];
        if (b.id != id || !b.save) continue;
        if (b.shown) gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(b.view));
        detail::remove_box(i);
        return;
    }
}

inline bool pdf_box_open(std::uint64_t id) { return detail::pdf_box(id) != nullptr; }

// The box about several tabs: `rows` of the `closing` tabs have something to lose. It is seen whatever tab is in front
// and goes with the window; while one is open a second call does nothing.
inline void show_several(const std::vector<Row>& rows, std::size_t closing, SeveralAnswers answers) {
    using page_question_gtk::g_tab_area;
    using page_question_gtk::wrapped;
    if (!g_tab_area || rows.empty() || detail::g_several) return;
    while (!detail::g_boxes.empty()) detail::answer(detail::g_boxes.front()->id, false);  // never two boxes about tabs
    auto s = std::make_unique<detail::Several>();
    s->answers = std::move(answers);
    const std::string title = ui_i18n::say(close_question::several_title(rows.size(), closing));
    s->box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    g_object_ref(s->box);
    gtk_widget_set_name(s->box, "page-question");
    GtkWidget* head = gtk_label_new(title.c_str());
    gtk_widget_set_name(head, "page-question-title");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(s->box), wrapped(head), 0, 0, 0);
    GtkWidget* list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    for (const Row& row : rows) {
        GtkWidget* line = detail::line_button(row);
        detail::press_when_clicked(line, s->stops.size());
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(list), line, 0, 0, 0);
        s->stops.push_back(line);
        s->listed.push_back(row.id);
    }
    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    GtkScrolledWindow* sw = reinterpret_cast<GtkScrolledWindow*>(scroll);
    gtk_scrolled_window_set_policy(sw, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(sw, 1);
    gtk_scrolled_window_set_propagate_natural_height(sw, 1);
    gtk_container_add(reinterpret_cast<GtkContainer*>(scroll), list);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(s->box), scroll, 0, 0, 0);
    if (std::any_of(rows.begin(), rows.end(), [](const Row& row) { return row.reason == close_question::Reason::Pdf; })) {
        GtkWidget* note = gtk_label_new(ui_i18n::say(pdf_tools::list_note()).c_str());
        gtk_widget_set_name(note, "close-question-site");
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(s->box), wrapped(note), 0, 0, 0);
    }
    const bool narrow = gtk_widget_get_allocated_width(g_tab_area) < 480;  // the buttons under each other, Cancel on top
    GtkWidget* buttons = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, 6);
    if (!narrow) gtk_widget_set_halign(buttons, GTK_ALIGN_END);
    for (const char* words : {close_question::cancel_button(), close_question::close_others_button(), close_question::close_all_button()}) {
        GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(words).c_str());
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "plain-btn");
        if (s->stops.size() == rows.size()) gtk_style_context_add_class(gtk_widget_get_style_context(b), "page-question-main");
        if (s->stops.size() == rows.size() + 2) gtk_style_context_add_class(gtk_widget_get_style_context(b), "close-question-all");
        detail::press_when_clicked(b, s->stops.size());
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(buttons), b, 0, 0, 0);
        s->stops.push_back(b);
    }
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(s->box), buttons, 0, 0, 0);
    page_question_gtk::set_accessible(s->box, title, true);
    gtk_widget_set_halign(s->box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(s->box, GTK_ALIGN_START);
    gtk_widget_set_margin_top(s->box, 8);
    gtk_widget_set_margin_start(s->box, 8);
    gtk_widget_set_margin_end(s->box, 8);
    horeyeus_signal_connect(s->box, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* box, gpointer) {
        if (!detail::g_several || detail::g_several->box != box) return;  // else: the window is going away
        const std::unique_ptr<detail::Several> gone = std::move(detail::g_several);
        g_object_unref(gone->box);
    }), nullptr);
    gtk_overlay_add_overlay(g_tab_area, s->box);
    gtk_widget_show_all(s->box);
    // At most five lines, then the list scrolls.
    static const auto height = reinterpret_cast<void (*)(GtkWidget*, gint*, gint*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_preferred_height"));
    gint least = 0, line = 32;
    if (height) height(s->stops.front(), &least, &line);
    gtk_scrolled_window_set_max_content_height(sw, line * 5);
    s->shown_at = g_get_monotonic_time();
    detail::g_several = std::move(s);
    g_idle_add(+[](gpointer) -> gboolean {
        if (detail::g_several) gtk_widget_grab_focus(detail::g_several->stops[detail::g_several->listed.size()]);  // Cancel
        return 0;
    }, nullptr);
}

// A key press of the browser window, like page_question_gtk::key. -1: not about the box; 0: for the widget; 1: used up.
inline int key(GtkWindow* window, guint keyval, bool ctrl_or_alt, bool shift) {
    if (const detail::Several* s = detail::g_several.get(); s && page_question_gtk::window_of(s->box) == window) {
        GtkWidget* focus = gtk_window_get_focus(window);
        const auto at = static_cast<std::size_t>(std::find(s->stops.begin(), s->stops.end(), focus) - s->stops.begin());
        const bool inside = at < s->stops.size();
        if (ctrl_or_alt || (!inside && !(focus && g_type_check_instance_is_a(focus, webkit_web_view_get_type())))) return -1;
        if (keyval == 0xff1b) { detail::press_several(s->listed.size()); return 1; }  // Escape: Cancel
        if (keyval == 0xff09 || keyval == 0xfe20) {                                  // Tab
            const std::size_t step = (shift || keyval == 0xfe20) ? s->stops.size() - 1 : 1;
            gtk_widget_grab_focus(s->stops[inside ? (at + step) % s->stops.size() : s->listed.size()]);
            return 1;
        }
        if (!inside) return -1;
        if (keyval == 0xff0d || keyval == 0xff8d || keyval == 0xfe34 || keyval == 0x20 || keyval == 0xff80) {  // Enter, Space
            if (g_get_monotonic_time() - s->shown_at >= detail::kPressGraceUs)
                gtk_button_clicked(reinterpret_cast<GtkButton*>(focus));
            return 1;
        }
        return keyval >= 0xffbe && keyval <= 0xffe0 ? -1 : 0;
    }
    for (const auto& b : detail::g_boxes) {
        if (!b->shown || page_question_gtk::window_of(b->box) != window) continue;
        GtkWidget* focus = gtk_window_get_focus(window);
        if (b->save) return detail::pdf_key(*b, focus, keyval, ctrl_or_alt, shift);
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
