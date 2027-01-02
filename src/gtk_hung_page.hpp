#pragma once
// A page that does not answer, the GTK side (by roman a. s. arco). Included by browser_ui.cpp only.
//
// The engine says when the web process of a view hangs. The bar stands directly above the page and belongs to the page
// in front. "Stop the page" ends the process and the stopped page takes its place under the same address. States, times
// and words: hung_page.hpp. Without the three engine calls nothing happens at all.

#include "app_alive.hpp"
#include "gtk_capture_bar.hpp"
#include "gtk_icons.hpp"
#include "gtk_page_question.hpp"  // set_accessible
#include "gtk_perow_access.hpp"
#include "gtk_permission_prompts.hpp"
#include "gtk_save_login.hpp"
#include "gtk_webkit_abi.hpp"
#include "hung_page.hpp"
#include "ui_i18n.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace horeyeus::gtk_hung_page {

struct Info {
    std::string address, title;
    bool isolated = false;
};

// What the window gives this file. All calls run on the GTK thread.
struct Host {
    const UserConfig* config = nullptr;
    // A view that is a web tab's page (no perow:// and no goudp:// page). False for any other view.
    std::function<bool(WebKitWebView*, Info&)> info;
    std::function<WebKitWebView*()> front;               // the page of the tab in front
    std::function<std::vector<WebKitWebView*>()> views;  // every tab's page
    std::function<std::string(const Info&, const std::string& stopped_with)> page;  // the stopped page
    std::function<void(WebKitWebView*)> reload;    // the tab's address again, the normal way
    std::function<void(WebKitWebView*)> apply_js;  // the JavaScript rule of the view
    std::function<void()> focus_page;
};

namespace detail {

inline constexpr const char* kState = "pw-hung";   // on a view: its State
inline constexpr const char* kGroup = "pw-proc";  // on a view: the number of the process it was made to share
inline constexpr long long kStopMs = 2000;        // a process that was told to end has ended by then
inline constexpr int kGap = 8, kIcon = 20, kPadSides = 24, kNarrow = 480;  // px at scale 1

struct Engine {
    gboolean (*responsive)(WebKitWebView*) = nullptr;
    void (*terminate)(WebKitWebView*) = nullptr;
    GtkWidget* (*inspector_view)(WebKitWebInspector*) = nullptr;  // null while the developer tools are closed
    bool ok() const { return responsive && terminate; }
};
inline const Engine& engine() {
    static const Engine e = [] {
        Engine x;
        x.responsive = reinterpret_cast<gboolean (*)(WebKitWebView*)>(dlsym(RTLD_DEFAULT, "webkit_web_view_get_is_web_process_responsive"));
        x.terminate = reinterpret_cast<void (*)(WebKitWebView*)>(dlsym(RTLD_DEFAULT, "webkit_web_view_terminate_web_process"));
        x.inspector_view = reinterpret_cast<GtkWidget* (*)(WebKitWebInspector*)>(dlsym(RTLD_DEFAULT, "webkit_web_inspector_get_web_view"));
        return x;
    }();
    return e;
}

struct State {
    hung_page::Tab tab;
    bool writing = false;  // the stopped page is being loaded
    bool asked = false;    // a script waits for the page (ask_page)
};

struct Ui {
    Host host;
    GtkWidget *bar = nullptr, *content = nullptr, *top = nullptr, *title = nullptr, *line = nullptr;
    GtkWidget *buttons = nullptr, *stop = nullptr, *wait = nullptr;
    WebKitWebView* shown = nullptr;  // only compared, never followed
    std::string said;                // what the bar says now
    int mode = 0;  // the buttons: 0 beside the text, 1 in a row of their own, 2 under each other
    bool layout_queued = false;
    guint timer = 0;
    long long stopped_at = 0;  // when "Stop the page" was pressed
    std::string stopped_title;
};
inline Ui& ui() {
    static Ui u;
    return u;
}

inline bool alive() { return app_alive_flag() && app_alive_flag()->load(); }
inline long long now_ms() { return g_get_monotonic_time() / 1000; }
inline int px(int base) {
    const double scale = ui().host.config ? std::clamp(ui().host.config->ui_scale, 0.75, 2.0) : 1.0;
    return static_cast<int>(std::round(base * scale));
}

inline State* peek(WebKitWebView* view) { return view ? static_cast<State*>(g_object_get_data(view, kState)) : nullptr; }
inline State& state_of(WebKitWebView* view) {
    State* s = peek(view);
    if (!s) {
        s = new State;
        g_object_set_data_full(view, kState, s, +[](gpointer p) { delete static_cast<State*>(p); });
    }
    return *s;
}

// Is this still the view of a tab? Never follows the pointer.
inline bool is_tab_view(WebKitWebView* view) {
    for (WebKitWebView* v : ui().host.views())
        if (v == view) return true;
    return false;
}

inline bool debugger_open(WebKitWebView* view) {
    if (!engine().inspector_view) return false;
    WebKitWebInspector* inspector = webkit_web_view_get_inspector(view);
    return inspector && engine().inspector_view(inspector);
}

inline GtkWidget* focused() {
    GtkWidget* top = ui().bar ? gtk_widget_get_toplevel(ui().bar) : nullptr;
    return top && g_type_check_instance_is_a(top, gtk_window_get_type())
               ? gtk_window_get_focus(reinterpret_cast<GtkWindow*>(top)) : nullptr;
}
inline bool has_keyboard() {
    GtkWidget* f = focused();
    return f && (f == ui().stop || f == ui().wait);
}

inline void set_mode(int mode) {
    Ui& u = ui();
    if (mode == u.mode) return;
    GtkWidget* f = has_keyboard() ? focused() : nullptr;
    g_object_ref(u.buttons);
    gtk_container_remove(reinterpret_cast<GtkContainer*>(u.mode == 0 ? u.top : u.content), u.buttons);
    gtk_orientable_set_orientation(reinterpret_cast<GtkOrientable*>(u.buttons),
                                   mode == 2 ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_halign(u.buttons, GTK_ALIGN_END);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(mode == 0 ? u.top : u.content), u.buttons, 0, 0, 0);
    g_object_unref(u.buttons);
    u.mode = mode;
    if (f) gtk_widget_grab_focus(f);
}

inline void layout() {
    Ui& u = ui();
    if (!u.bar || !gtk_widget_get_visible(u.bar)) return;
    const int width = gtk_widget_get_allocated_width(u.bar);
    if (width <= 1) return;
    gint min = 0, stop = 0, wait = 0, title = 0, line = 0;
    gtk_widget_get_preferred_width(u.stop, &min, &stop);
    gtk_widget_get_preferred_width(u.wait, &min, &wait);
    gtk_widget_get_preferred_width(u.title, &min, &title);
    if (gtk_widget_get_visible(u.line)) gtk_widget_get_preferred_width(u.line, &min, &line);
    const int row = stop + px(kGap) + wait, inner = width - px(kPadSides);
    const int beside = px(kIcon) + px(kGap) + std::max(title, line) + px(kGap) + row;
    set_mode(width < px(kNarrow) || inner < row ? 2 : beside > inner ? 1 : 0);
}

inline void hide() {
    Ui& u = ui();
    u.shown = nullptr;
    u.said.clear();
    if (!u.bar || !gtk_widget_get_visible(u.bar)) return;
    const bool had = has_keyboard();
    gtk_widget_hide(u.bar);
    if (had && u.host.focus_page) u.host.focus_page();
}

// The titles of the other tabs that share the process of this one.
inline std::vector<std::string> others(WebKitWebView* view) {
    std::vector<std::string> titles;
    void* group = g_object_get_data(view, kGroup);
    if (!group) return titles;
    for (WebKitWebView* v : ui().host.views()) {
        Info info;
        if (v != view && g_object_get_data(v, kGroup) == group && ui().host.info(v, info)) titles.push_back(info.title);
    }
    return titles;
}

inline void show(WebKitWebView* view, const State& s) {
    Ui& u = ui();
    const std::string title = ui_i18n::say(hung_page::bar_text());
    const std::string also = hung_page::also_stops(others(view));
    const std::string line = also.empty() ? std::string() : ui_i18n::say(also);
    gtk_widget_set_sensitive(u.stop, s.tab.buttons_enabled() ? 1 : 0);
    gtk_widget_set_sensitive(u.wait, s.tab.buttons_enabled() ? 1 : 0);
    if (u.shown == view && u.said == title + line && gtk_widget_get_visible(u.bar)) return;
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(u.title), title.c_str());
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(u.line), line.c_str());
    gtk_button_set_label(reinterpret_cast<GtkButton*>(u.stop), ui_i18n::say(hung_page::stop_button()).c_str());
    gtk_button_set_label(reinterpret_cast<GtkButton*>(u.wait), ui_i18n::say(hung_page::wait_button()).c_str());
    // Read once, as an alert; set before the bar shows.
    page_question_gtk::set_accessible(u.bar, ui_i18n::say(hung_page::alert_text()) + (line.empty() ? "" : " " + line), true);
    u.shown = view;
    u.said = title + line;
    gtk_widget_set_no_show_all(u.bar, 0);
    gtk_widget_show_all(u.bar);
    gtk_widget_set_no_show_all(u.bar, 1);
    if (line.empty()) gtk_widget_hide(u.line);
    layout();
}

inline gboolean timed(gpointer);

// Every hanging tab learns where it stands, the bar follows the tab in front, and the one timer is set again.
inline void sync() {
    Ui& u = ui();
    if (!u.bar || !alive()) return;
    if (u.timer) g_source_remove(u.timer);
    u.timer = 0;
    const long long now = now_ms();
    WebKitWebView* front = u.host.front();
    WebKitWebView* with_bar = nullptr;
    long long wait = -1;
    for (WebKitWebView* view : u.host.views()) {
        State* s = peek(view);
        if (!s) continue;
        if (view == front) s->tab.comes_front(now);
        else s->tab.leaves_front();
        using Is = hung_page::State;
        if (s->tab.state == Is::Fine || s->tab.state == Is::Stopped) continue;
        if (s->tab.state == Is::Stopping) {
            if (now - u.stopped_at >= kStopMs) s->tab.load_again();  // it did not end: nothing is stopped
        } else {
            s->tab.set_debugger(debugger_open(view), now);
            s->tab.tick(now);
        }
        if (s->tab.state == Is::Fine) continue;
        if (view == front && s->tab.bar_visible()) with_bar = view;
        // At least once a second while a page hangs: the developer tools give no word when they open.
        const long long next = s->tab.due >= 0 ? std::clamp(s->tab.due - now, 10LL, 1000LL) : 1000LL;
        wait = wait < 0 ? next : std::min(wait, next);
    }
    if (with_bar) show(with_bar, *peek(with_bar));
    else hide();
    if (wait >= 0) u.timer = g_timeout_add(static_cast<guint>(wait), timed, nullptr);
}

inline gboolean timed(gpointer) {
    ui().timer = 0;
    sync();
    return 0;
}

// The engine calls every page it hides responsive, and looks again only when the user does something in it. So a page that
// hung when its tab was left has to say so itself: an empty script is answered as soon as the page runs again.
inline void ask_page(WebKitWebView* view, State& s) {
    if (s.asked) return;
    s.asked = true;
    webkit_web_view_evaluate_javascript(view, "1", -1, "perow_hung", nullptr, nullptr, +[](GObject* source, GAsyncResult* result, gpointer) {
        WebKitWebView* v = reinterpret_cast<WebKitWebView*>(source);
        GError* error = nullptr;
        JSCValue* value = webkit_web_view_evaluate_javascript_finish(v, result, &error);
        const bool answered = value != nullptr;
        if (error) g_error_free(error);
        if (value) g_object_unref(value);
        if (!alive() || !is_tab_view(v)) return;
        State* state = peek(v);
        if (!state) return;
        state->asked = false;
        if (!answered) return;  // the process ended: process_ended() has the word
        state->tab.responsive();
        sync();
    }, nullptr);
}

inline void responsive_changed(GObject* object, void*, gpointer) {
    if (!alive() || !ui().bar) return;
    WebKitWebView* view = reinterpret_cast<WebKitWebView*>(object);
    if (!is_tab_view(view)) return;
    if (engine().responsive(view)) {
        if (State* s = peek(view)) {
            using Is = hung_page::State;
            const bool hangs = s->tab.state == Is::Waiting || s->tab.state == Is::Shown || s->tab.state == Is::PutOff;
            if (hangs && view != ui().host.front()) ask_page(view, *s);
            else s->tab.responsive();
        }
    } else {
        Info info;
        if (!ui().host.info(view, info)) return;
        State& s = state_of(view);
        const long long now = now_ms();
        if (view == ui().host.front()) s.tab.comes_front(now);
        else s.tab.leaves_front();
        s.tab.set_debugger(debugger_open(view), now);
        s.tab.not_responsive();
    }
    sync();
}

// The stopped state ends when anything else is loaded in the tab.
inline void load_changed(WebKitWebView* view, WebKitLoadEvent event, gpointer) {
    State* s = alive() ? peek(view) : nullptr;
    if (!s) return;
    if (event == WEBKIT_LOAD_STARTED && !s->writing && s->tab.load_again()) ui().host.apply_js(view);
    if (event == WEBKIT_LOAD_COMMITTED) s->writing = false;
}

inline void wait_pressed(GtkButton*, gpointer) {
    if (!alive()) return;
    State* s = peek(ui().shown);
    if (s && ui().shown == ui().host.front()) s->tab.wait_pressed(now_ms());
    sync();
}

inline void stop_pressed(GtkButton*, gpointer) {
    if (!alive()) return;
    Ui& u = ui();
    WebKitWebView* view = u.host.front();
    State* s = view && view == u.shown ? peek(view) : nullptr;
    Info info;
    if (!s || !u.host.info(view, info) || !s->tab.stop_pressed()) return;
    u.stopped_at = now_ms();
    u.stopped_title = info.title;
    // The others of the process are marked first: the end may be reported at once.
    if (void* group = g_object_get_data(view, kGroup))
        for (WebKitWebView* v : u.host.views()) {
            Info other;
            if (v != view && g_object_get_data(v, kGroup) == group && u.host.info(v, other)) state_of(v).tab.stopped_with_another();
        }
    // To the page now: a disabled button loses the keyboard, and "Load again" is to have it.
    if (has_keyboard() && u.host.focus_page) u.host.focus_page();
    sync();  // both buttons disabled
    engine().terminate(view);
}

// Puts the stopped page into the view, after the signal of the ended process is over.
inline void write_page(WebKitWebView* view) {
    struct Write { WebKitWebView* view; std::shared_ptr<std::atomic<bool>> flag; };
    g_idle_add(+[](gpointer data) -> gboolean {
        const std::unique_ptr<Write> w(static_cast<Write*>(data));
        if (!w->flag || !w->flag->load() || !alive() || !is_tab_view(w->view)) return 0;
        Ui& u = ui();
        State* s = peek(w->view);
        Info info;
        if (!s || !s->tab.stopped() || !u.host.info(w->view, info)) return 0;
        s->writing = true;
        u.host.apply_js(w->view);  // the button of this page works also where scripts are blocked
        gtk_perow_access::set_flag(w->view, "pw-perow-writing", true);
        const std::string html = perow_access::for_web_address(u.host.page(info, s->tab.together ? u.stopped_title : std::string()));
        webkit_web_view_load_alternate_html(w->view, html.c_str(), info.address.c_str(), info.address.c_str());
        return 0;
    }, new Write{view, app_alive_flag()});
}

}  // namespace detail

// ==================== WHAT THE WINDOW CALLS ====================
// Once, in build_window, after the other bars: packed at the end of `root_box`, directly above the page.
inline void build(GtkWidget* root_box, Host host) {
    detail::Ui& u = detail::ui();
    if (u.bar || !root_box || !detail::engine().ok()) return;
    u.host = std::move(host);
    u.bar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(u.bar, "hung-bar");
    u.content = gtk_box_new(GTK_ORIENTATION_VERTICAL, detail::px(detail::kGap));
    u.top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, detail::px(detail::kGap));
    GtkWidget* icon = gtk_icons::make("clock", false, detail::px(detail::kIcon));
    gtk_widget_set_name(icon, "hung-icon");
    GtkWidget* texts = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
    for (const auto& [slot, name] : {std::pair<GtkWidget**, const char*>{&u.title, "hung-title"}, {&u.line, "hung-line"}}) {
        *slot = gtk_label_new("");
        auto* label = reinterpret_cast<GtkLabel*>(*slot);
        gtk_widget_set_name(*slot, name);
        gtk_label_set_line_wrap(label, 1);
        gtk_label_set_line_wrap_mode(label, 2);  // PANGO_WRAP_WORD_CHAR
        gtk_label_set_xalign(label, 0.0f);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(texts), *slot, 0, 0, 0);
    }
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.top), icon, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.top), texts, 1, 1, 0);
    u.buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, detail::px(detail::kGap));
    for (const auto& [slot, css, pressed] : {std::tuple<GtkWidget**, const char*, void (*)(GtkButton*, gpointer)>{
                                                 &u.stop, "soft-btn", detail::stop_pressed},
                                             {&u.wait, "main-btn", detail::wait_pressed}}) {
        *slot = gtk_button_new_with_label("");
        GtkStyleContext* style = gtk_widget_get_style_context(*slot);
        gtk_style_context_add_class(style, "plain-btn");
        gtk_style_context_add_class(style, css);
        gtk_widget_set_valign(*slot, GTK_ALIGN_CENTER);
        g_signal_connect_data(*slot, "clicked", reinterpret_cast<GCallback>(pressed), nullptr, nullptr, 0);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.buttons), *slot, 0, 0, 0);
    }
    gtk_widget_set_name(u.stop, "hung-stop");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.top), u.buttons, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.content), u.top, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.bar), u.content, 0, 0, 0);
    // The width is known only here; the buttons move after the allocation, not inside it.
    horeyeus_signal_connect(u.bar, "size-allocate", reinterpret_cast<GCallback>(+[](GtkWidget*, GtkAllocation*, gpointer) {
        if (!detail::alive() || detail::ui().layout_queued) return;
        detail::ui().layout_queued = true;
        g_idle_add(+[](gpointer) -> gboolean {
            detail::ui().layout_queued = false;
            if (detail::alive()) detail::layout();
            return 0;
        }, nullptr);
    }), nullptr);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(root_box), u.bar, 0, 1, 0);
    gtk_widget_set_no_show_all(u.bar, 1);
    gtk_widget_hide(u.bar);
}

// Once for every view of a tab.
inline void attach(WebKitWebView* view) {
    if (!view || !detail::engine().ok()) return;
    horeyeus_signal_connect(view, "notify::is-web-process-responsive", reinterpret_cast<GCallback>(detail::responsive_changed), nullptr);
    horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(detail::load_changed), nullptr);
}

// A view made from a "related-view" shares the process of its opener.
inline void related(WebKitWebView* view, WebKitWebView* opener) {
    static intptr_t last = 0;
    void* group = g_object_get_data(opener, detail::kGroup);
    if (!group) {
        group = reinterpret_cast<void*>(++last);
        g_object_set_data(opener, detail::kGroup, group);
    }
    g_object_set_data(view, detail::kGroup, group);
}

// Another tab came to the front.
inline void front_changed() { detail::sync(); }

// The view shows, or is about to show, the stopped page.
inline bool shows_page(WebKitWebView* view) {
    detail::State* s = detail::peek(view);
    return s && s->tab.stopped();
}

// "Load again", reload, F5. True when the view showed the stopped page: its address is loaded again.
inline bool load_again(WebKitWebView* view) {
    detail::State* s = detail::alive() ? detail::peek(view) : nullptr;
    if (!s || !s->tab.load_again()) return false;
    struct Again { WebKitWebView* view; std::shared_ptr<std::atomic<bool>> flag; };
    g_idle_add(+[](gpointer data) -> gboolean {
        const std::unique_ptr<Again> a(static_cast<Again*>(data));
        if (a->flag && a->flag->load() && detail::alive() && detail::is_tab_view(a->view)) detail::ui().host.reload(a->view);
        return 0;
    }, new Again{view, app_alive_flag()});
    return true;
}

// The web process of a tab ended. True: it was stopped on purpose, and the stopped page comes. False: a crash.
inline bool process_ended(WebKitWebView* view, int reason) {
    detail::Ui& u = detail::ui();
    if (!u.bar || !detail::alive()) return false;
    detail::State* s = detail::peek(view);
    // A tab the numbers did not tell about: it ended by our word at the same time as the stopped one.
    if (reason == hung_page::kEndedByUs && u.stopped_at && detail::now_ms() - u.stopped_at < detail::kStopMs) {
        Info info;
        if (u.host.info(view, info)) {
            s = &detail::state_of(view);
            if (s->tab.state != hung_page::State::Stopped) s->tab.stopped_with_another();
        }
    }
    if (!s) return false;
    const bool stopped = s->tab.process_ended(reason);
    if (stopped) detail::write_page(view);
    detail::sync();
    return stopped;
}

// "Go to the question or camera bar": to "Wait", unless a question or the camera bar is there (they go first).
inline bool focus_bar() {
    detail::Ui& u = detail::ui();
    if (!u.bar || !gtk_widget_get_visible(u.bar)) return false;
    for (GtkWidget* other : {g_perm_bar, save_login_ui::prompt().bar, g_capture_bar})
        if (other && gtk_widget_get_visible(other)) return false;
    gtk_widget_grab_focus(u.wait);
    return true;
}

// Keys while the keyboard is on a button of the bar. true = the key is used up. Escape = "Wait".
inline bool bar_key(guint keyval, bool ctrl_or_alt) {
    constexpr guint kSpace = 0x20, kKeypadSpace = 0xff80;
    detail::Ui& u = detail::ui();
    if (ctrl_or_alt || !u.bar || !gtk_widget_get_visible(u.bar) || !detail::has_keyboard()) return false;
    GtkWidget* focus = detail::focused();
    if (keyval == GDK_KEY_Escape) {
        detail::wait_pressed(nullptr, nullptr);
        return true;
    }
    if (keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) {
        gtk_widget_grab_focus(focus == u.wait ? u.stop : u.wait);
        return true;
    }
    if (keyval != GDK_KEY_Return && keyval != GDK_KEY_KP_Enter && keyval != kSpace && keyval != kKeypadSpace) return false;
    gtk_button_clicked(reinterpret_cast<GtkButton*>(focus));
    return true;
}

}  // namespace horeyeus::gtk_hung_page
