#pragma once
// The warning on copycat websites, the GTK side (by roman a. s. arco). Included by browser_ui.cpp only.
//
// The watcher of the sign-in list (gtk_sign_in.hpp) says when a page shows a password field. The known sites come from
// the window (Host), the history part in the background. The bar stands directly above the page, blocks nothing and
// takes no focus. It belongs to the page in front and goes when that tab shows another page.

#include "app_alive.hpp"
#include "gtk_bar_stack.hpp"
#include "app_window.hpp"
#include "copycat_store.hpp"
#include "gtk_capture_bar.hpp"
#include "gtk_committed_uri.hpp"
#include "gtk_icons.hpp"
#include "gtk_page_question.hpp"  // set_accessible
#include "gtk_permission_prompts.hpp"
#include "gtk_save_login.hpp"
#include "gtk_sign_in_api.hpp"
#include "gtk_theme_css.hpp"  // animations_enabled
#include "gtk_webkit_abi.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

extern "C" void gtk_label_set_markup(GtkLabel* label, const gchar* str);

namespace horeyeus::gtk_copycat {

// What the window gives this file. All calls run on the GTK thread.
struct Host {
    const UserConfig* config = nullptr;
    // A view that is a tab's page; `private_tab`: isolated or Tor. False for any other view.
    std::function<bool(WebKitWebView*, bool& private_tab)> tab_of;
    std::function<WebKitWebView*()> front;               // the page of the tab in front
    std::function<std::vector<WebKitWebView*>()> views;  // every tab's page
    std::function<std::vector<copycat::Visit>()> history;
    std::function<std::vector<std::string>()> bookmarks;
    std::function<std::vector<std::string>()> logins;  // hosts of the saved logins; none while locked
    std::function<void(WebKitWebView*)> leave;         // back, or the start page
    std::function<void(const std::string& text, std::function<void()> undo)> answered;  // the toast with "Undo"
    std::function<void()> focus_page;
};

namespace detail {

inline constexpr const char* kState = "pw-copycat";  // on a view: its State
inline constexpr std::chrono::minutes kIndexAge{10};
inline constexpr int kGap = 8, kIcon = 20, kPadSides = 24, kNarrow = 480;  // px at scale 1

struct State {
    bool done = false;     // this page load has had its warning or an answer
    bool pending = false;  // a password field was seen before the lists were there
    bool private_tab = false;
    unsigned long long page = 0;  // counts the pages this view showed
    std::optional<copycat::Warning> warning;
};

struct Ui {
    Host host;
    GtkWidget *bar = nullptr, *content = nullptr, *top = nullptr, *title = nullptr, *line = nullptr;
    GtkWidget *buttons = nullptr, *know = nullptr, *leave = nullptr;
    WebKitWebView* shown = nullptr;  // only compared, never followed
    unsigned long long shown_page = 0;
    int mode = 0;  // the buttons: 0 beside the text, 1 in a row of their own, 2 under each other
    bool layout_queued = false;
    guint fade = 0;
    double opacity = 1.0;
    std::shared_ptr<copycat::Index> index;
    std::chrono::steady_clock::time_point built{};
    bool building = false;
    copycat::Fresh fresh;
};
inline Ui& ui() {
    static Ui u;
    return u;
}

inline bool alive() { return app_alive_flag() && app_alive_flag()->load(); }
inline bool on() { return alive() && ui().bar && ui().host.config && ui().host.config->copycat_warning && !app_window::active(); }
inline std::string data_dir() { return UserConfig::data_root_dir(); }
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

inline GtkWidget* focused() {
    GtkWidget* top = ui().bar ? gtk_widget_get_toplevel(ui().bar) : nullptr;
    return top && g_type_check_instance_is_a(top, gtk_window_get_type())
               ? gtk_window_get_focus(reinterpret_cast<GtkWindow*>(top)) : nullptr;
}
inline bool has_keyboard() {
    GtkWidget* f = focused();
    return f && (f == ui().know || f == ui().leave);
}

// ==================== WHERE THE BUTTONS STAND ====================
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
    gint min = 0, know = 0, leave = 0, title = 0, line = 0;
    gtk_widget_get_preferred_width(u.know, &min, &know);
    gtk_widget_get_preferred_width(u.leave, &min, &leave);
    gtk_widget_get_preferred_width(u.title, &min, &title);
    gtk_widget_get_preferred_width(u.line, &min, &line);
    const int row = know + px(kGap) + leave, inner = width - px(kPadSides);
    const int beside = px(kIcon) + px(kGap) + std::max(title, line) + px(kGap) + row;
    set_mode(width < px(kNarrow) || inner < row ? 2 : beside > inner ? 1 : 0);
}

// ==================== SHOWING AND HIDING ====================
inline void stop_fade() {
    if (ui().fade) g_source_remove(ui().fade);
    ui().fade = 0;
}

// 120 ms on the content only: the bar itself comes at once, the page moves down by its height. None with reduced motion.
inline void fade_in() {
    stop_fade();
    ui().opacity = animations_enabled() ? 0.0 : 1.0;
    gtk_widget_set_opacity(ui().content, ui().opacity);
    if (ui().opacity >= 1.0) return;
    ui().fade = g_timeout_add(20, +[](gpointer) -> gboolean {
        if (!alive()) return 0;
        Ui& u = ui();
        u.opacity = std::min(1.0, u.opacity + 1.0 / 6);
        gtk_widget_set_opacity(u.content, u.opacity);
        if (u.opacity < 1.0) return 1;
        u.fade = 0;
        return 0;
    }, nullptr);
}

inline void hide() {
    Ui& u = ui();
    u.shown = nullptr;
    if (!u.bar || !gtk_widget_get_visible(u.bar)) return;
    const bool had = has_keyboard();
    stop_fade();
    gtk_widget_hide(u.bar);
    if (had && u.host.focus_page) u.host.focus_page();
}

inline void show(WebKitWebView* view, const State& s) {
    Ui& u = ui();
    if (!s.warning) return;
    if (u.shown == view && u.shown_page == s.page && gtk_widget_get_visible(u.bar)) return;
    const copycat::Warning& w = *s.warning;
    const std::string first = ui_i18n::say(copycat::title_text(w));
    std::string second = ui_i18n::say(copycat::line_text(w));
    if (w.mixed) second += " " + ui_i18n::say(copycat::kMixedLetters);
    gtk_label_set_markup(reinterpret_cast<GtkLabel*>(u.title), copycat::markup(first, w).c_str());
    gtk_label_set_markup(reinterpret_cast<GtkLabel*>(u.line), copycat::markup(second, w).c_str());
    gtk_button_set_label(reinterpret_cast<GtkButton*>(u.know), ui_i18n::say("I know this site").c_str());
    gtk_button_set_label(reinterpret_cast<GtkButton*>(u.leave), ui_i18n::say("Leave this page").c_str());
    // Read once, as an alert; set before the bar shows.
    page_question_gtk::set_accessible(u.bar, ui_i18n::say("Warning") + ": " + first + " " + second, true);
    page_question_gtk::set_accessible(u.know, ui_i18n::say("I know this site") + " " + w.here, false);
    u.shown = view;
    u.shown_page = s.page;
    gtk_widget_set_no_show_all(u.bar, 0);
    gtk_widget_show_all(u.bar);
    gtk_widget_set_no_show_all(u.bar, 1);
    layout();
    fade_in();
}

// The state the bar shows now, if it is still the page in front.
inline State* shown_state() {
    Ui& u = ui();
    WebKitWebView* view = u.host.front ? u.host.front() : nullptr;
    State* s = view && view == u.shown ? peek(view) : nullptr;
    return s && s->warning && s->page == u.shown_page ? s : nullptr;
}

// ==================== THE CHECK ====================
inline void evaluate(WebKitWebView* view, State& s) {
    Ui& u = ui();
    s.pending = false;
    const std::string url = committed_uri(view);  // the page shown, not the address still loading
    const std::string site = copycat::site_of(url);
    if (site.empty()) return;
    if (copycat::answers().answered(data_dir(), site)) return;
    copycat::refresh(u.fresh, u.host.bookmarks(), u.host.logins());
    std::optional<copycat::Warning> w =
        copycat::choose(url, u.fresh.sites, *u.index, copycat::local_day(static_cast<std::int64_t>(std::time(nullptr))));
    if (!w) return;
    s.done = true;
    s.warning = std::move(w);
    if (u.host.front() == view) show(view, s);
}

// The history is copied here and read in a thread; the answer comes back through the main loop.
inline void build_index() {
    Ui& u = ui();
    if (u.building || !u.host.history) return;
    u.building = true;
    struct Built {
        std::shared_ptr<std::atomic<bool>> flag;
        std::shared_ptr<copycat::Index> index;
    };
    std::thread([flag = app_alive_flag(), history = u.host.history()]() {
        auto* built = new Built{flag, std::make_shared<copycat::Index>(copycat::build_index(history))};
        g_idle_add(+[](gpointer data) -> gboolean {
            const std::unique_ptr<Built> b(static_cast<Built*>(data));
            if (!b->flag || !b->flag->load() || !alive()) return 0;
            Ui& u = ui();
            u.index = b->index;
            u.built = std::chrono::steady_clock::now();
            u.building = false;
            if (!on()) return 0;
            for (WebKitWebView* view : u.host.views()) {  // those that waited, looked up now
                State* s = peek(view);
                if (s && s->pending && !s->done) evaluate(view, *s);
            }
            return 0;
        }, built);
    }).detach();
}

inline void field_seen(WebKitWebView* view) {
    Ui& u = ui();
    bool private_tab = false;
    if (!on() || !view || !u.host.tab_of(view, private_tab)) return;
    State& s = state_of(view);
    if (s.done) return;  // one warning for each page load
    s.private_tab = private_tab;
    if (!u.index) {
        s.pending = true;
        build_index();
        return;
    }
    evaluate(view, s);
    if (std::chrono::steady_clock::now() - u.built >= kIndexAge) build_index();  // for the next page
}

// ==================== ANSWERS ====================
inline void leave_pressed(GtkButton*, gpointer) {
    if (!alive()) return;
    State* s = shown_state();
    WebKitWebView* view = ui().shown;
    if (!s) {
        hide();
        return;
    }
    s->warning.reset();
    hide();
    ui().host.focus_page();
    ui().host.leave(view);
}

inline void know_pressed(GtkButton*, gpointer) {
    if (!alive()) return;
    State* s = shown_state();
    WebKitWebView* view = ui().shown;
    if (!s) {
        hide();
        return;
    }
    const copycat::Warning w = *s->warning;
    const bool private_tab = s->private_tab;
    const unsigned long long page = s->page;
    copycat::answers().remember(data_dir(), w.site, private_tab);
    s->warning.reset();
    hide();
    ui().host.focus_page();
    // The page is named as the bar named it; where the bar showed the whole host, it is the site that is remembered.
    std::string name = w.here;
    if (w.rule == copycat::Rule::NameInFront) {
        name = w.site;
        if (name.size() > copycat::kShownSigns) name = "\xe2\x80\xa6" + name.substr(name.size() - (copycat::kShownSigns - 1));
    }
    const std::string text = private_tab ? "No more warnings about " + name + " until you close PEROW."
                                         : "PEROW does not warn about " + name + " any more.";
    ui().host.answered(text, [view, page, w, private_tab]() {
        if (!alive()) return;
        copycat::answers().forget(data_dir(), w.site, private_tab);
        for (WebKitWebView* v : ui().host.views()) {  // the tab may be gone
            State* s = v == view ? peek(v) : nullptr;
            if (!s || s->page != page) continue;
            s->warning = w;
            if (on() && ui().host.front() == v) show(v, *s);
        }
    });
}

}  // namespace detail

// ==================== WHAT THE WINDOW CALLS ====================
// Once, in build_window: the bar is packed at the end of `root_box`, which is directly above the page.
inline void build(GtkWidget* root_box, Host host) {
    detail::Ui& u = detail::ui();
    if (u.bar || !root_box) return;
    u.host = std::move(host);
    u.bar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(u.bar, "copycat-bar");
    u.content = gtk_box_new(GTK_ORIENTATION_VERTICAL, detail::px(detail::kGap));
    u.top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, detail::px(detail::kGap));
    GtkWidget* icon = gtk_icons::make("warning", false, detail::px(detail::kIcon));
    gtk_widget_set_name(icon, "copycat-icon");
    GtkWidget* texts = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
    for (const auto& [slot, name] : {std::pair<GtkWidget**, const char*>{&u.title, "copycat-title"}, {&u.line, "copycat-line"}}) {
        *slot = gtk_label_new("");
        auto* label = reinterpret_cast<GtkLabel*>(*slot);
        gtk_widget_set_name(*slot, name);
        gtk_label_set_line_wrap(label, 1);
        gtk_label_set_line_wrap_mode(label, 2);  // PANGO_WRAP_WORD_CHAR: a long name never widens the window
        gtk_label_set_xalign(label, 0.0f);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(texts), *slot, 0, 0, 0);
    }
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.top), icon, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.top), texts, 1, 1, 0);
    u.buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, detail::px(detail::kGap));
    for (const auto& [slot, css, pressed] : {std::tuple<GtkWidget**, const char*, void (*)(GtkButton*, gpointer)>{
                                                 &u.know, "soft-btn", detail::know_pressed},
                                             {&u.leave, "main-btn", detail::leave_pressed}}) {
        *slot = gtk_button_new_with_label("");
        GtkStyleContext* style = gtk_widget_get_style_context(*slot);
        gtk_style_context_add_class(style, "plain-btn");
        gtk_style_context_add_class(style, css);
        gtk_widget_set_valign(*slot, GTK_ALIGN_CENTER);
        g_signal_connect_data(*slot, "clicked", reinterpret_cast<GCallback>(pressed), nullptr, nullptr, 0);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(u.buttons), *slot, 0, 0, 0);
    }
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
    gtk_widget_set_no_show_all(u.bar, 1);
    gtk_widget_hide(u.bar);
    bar_stack::add(bar_stack::kCopycat, u.bar);
    gtk_sign_in::field_hook() = detail::field_seen;
    // Shortly after the start, so that the first sign-in page does not wait.
    g_timeout_add(2000, +[](gpointer) -> gboolean {
        if (detail::on() && !detail::ui().index) detail::build_index();
        return 0;
    }, nullptr);
}

// The view committed to another page: the bar of the old one goes, and the new one may be warned about once.
inline void page_changed(WebKitWebView* view) {
    if (detail::State* s = detail::peek(view)) {
        ++s->page;
        s->done = s->pending = false;
        s->warning.reset();
    }
    if (detail::ui().shown == view) detail::hide();
}

// Another tab came to the front, or the setting changed: the bar belongs to the page in front.
inline void front_changed() {
    detail::Ui& u = detail::ui();
    if (!u.bar || !u.host.front) return;
    WebKitWebView* view = u.host.front();
    detail::State* s = detail::peek(view);
    if (!detail::on() || !s || !s->warning || copycat::answers().answered(detail::data_dir(), s->warning->site)) {
        detail::hide();
        return;
    }
    if (u.shown != view) detail::hide();
    detail::show(view, *s);
}

// "Go to the question or camera bar": to "Leave this page", unless a question or the camera bar is there (they go first).
inline bool focus_bar() {
    detail::Ui& u = detail::ui();
    if (!u.bar || !gtk_widget_get_visible(u.bar)) return false;
    for (GtkWidget* other : {g_perm_bar, save_login_ui::prompt().bar, g_capture_bar})
        if (other && gtk_widget_get_visible(other)) return false;
    gtk_widget_grab_focus(u.leave);
    return true;
}

// Keys while the keyboard is on a button of the bar. true = the key is used up. Escape only goes back to the page.
inline bool bar_key(guint keyval, bool ctrl_or_alt) {
    constexpr guint kSpace = 0x20, kKeypadSpace = 0xff80;
    detail::Ui& u = detail::ui();
    if (ctrl_or_alt || !u.bar || !gtk_widget_get_visible(u.bar) || !detail::has_keyboard()) return false;
    GtkWidget* focus = detail::focused();
    if (keyval == GDK_KEY_Escape) {
        u.host.focus_page();
        return true;
    }
    if (keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) {
        gtk_widget_grab_focus(focus == u.leave ? u.know : u.leave);
        return true;
    }
    if (keyval != GDK_KEY_Return && keyval != GDK_KEY_KP_Enter && keyval != kSpace && keyval != kKeypadSpace) return false;
    gtk_button_clicked(reinterpret_cast<GtkButton*>(focus));
    return true;
}

}  // namespace horeyeus::gtk_copycat
