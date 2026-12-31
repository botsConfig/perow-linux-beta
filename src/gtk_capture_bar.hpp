#pragma once
// Camera, microphone and screen in use: the bar of the Linux window, and the keyboard way into it, into the permission
// bar, the save-password bar and a toast's button (by roman a. s. arco). Included by browser_ui.cpp only.

#include "app_alive.hpp"
#include "capture_state.hpp"
#include "gtk_permission_prompts.hpp"
#include "gtk_save_login.hpp"
#include "gtk_webkit_abi.hpp"
#include "site_prefs.hpp"
#include "ui_i18n.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include <dlfcn.h>

namespace horeyeus {

struct CaptureTab {
    WebKitWebView* view;
    bool isolated;
    bool front;
};

// What the bar asks of the browser window. Views are asked for anew each time: none is kept here.
struct CaptureHooks {
    GtkWindow* window = nullptr;
    std::function<std::vector<CaptureTab>()> tabs;   // the web tabs of the window (never goudp://)
    std::function<void(WebKitWebView*)> show_tab;    // selects the tab of this view
    std::function<void(WebKitWebView*)> relabel;     // writes the title of its tab again
    std::function<void()> focus_page;                // the keyboard goes back to the page in front
    std::function<GtkWidget*()> toast_bar;           // the toast, its button inside
};

inline CaptureHooks g_capture_hooks;
inline GtkWidget* g_capture_bar = nullptr;
inline GtkWidget* g_capture_lbl = nullptr;
inline GtkWidget* g_capture_show = nullptr;
inline GtkWidget* g_capture_pause = nullptr;
inline GtkWidget* g_capture_stop = nullptr;
inline guint g_capture_timer = 0;
inline bool g_capture_queued = false;   // a refresh waits in the main loop
inline unsigned g_capture_starts = 0;   // counts the uses that began: the order between pages
inline std::string g_capture_question;  // the question the keyboard was put on
inline uint64_t g_capture_save_question = 0;  // the same for the save-password bar: the number of its question

// The engine's device calls (camera, microphone, screen). Without them there is no bar.
struct CaptureApi {
    int (*get[3])(WebKitWebView*) = {nullptr, nullptr, nullptr};
    void (*set[3])(WebKitWebView*, int) = {nullptr, nullptr, nullptr};
    bool ok = false;
};

inline const CaptureApi& capture_api() {
    static const CaptureApi api = [] {
        CaptureApi a;
        const char* device[3] = {"camera", "microphone", "display"};
        a.ok = true;
        for (int i = 0; i < 3; ++i) {
            const std::string tail = std::string(device[i]) + "_capture_state";
            a.get[i] = reinterpret_cast<int (*)(WebKitWebView*)>(dlsym(RTLD_DEFAULT, ("webkit_web_view_get_" + tail).c_str()));
            a.set[i] = reinterpret_cast<void (*)(WebKitWebView*, int)>(dlsym(RTLD_DEFAULT, ("webkit_web_view_set_" + tail).c_str()));
            a.ok = a.ok && a.get[i] && a.set[i];
        }
        return a;
    }();
    return api;
}

inline bool capture_app_alive() { return app_alive_flag() && app_alive_flag()->load(); }

inline capture_state::Use capture_read(WebKitWebView* view) {
    capture_state::Use u;
    const CaptureApi& api = capture_api();
    if (!view || !api.ok) return u;
    u.camera = api.get[0](view);
    u.microphone = api.get[1](view);
    u.display = api.get[2](view);
    return u;
}

// What stands before the title of this view's tab.
inline std::string capture_tab_prefix(WebKitWebView* view) { return ui_i18n::say(capture_state::tab_prefix(capture_read(view))); }

// Every page that uses a device now; views[i] belongs to the i-th use. Tab titles follow on the way.
inline std::vector<capture_state::Use> capture_collect(std::vector<WebKitWebView*>& views) {
    std::vector<capture_state::Use> uses;
    if (!g_capture_hooks.tabs) return uses;
    for (const CaptureTab& t : g_capture_hooks.tabs()) {
        capture_state::Use u = capture_read(t.view);
        const std::string prefix = capture_state::tab_prefix(u);
        const intptr_t mark = prefix.empty() ? 0 : u.camera == capture_state::kActive ? 1 : 2;
        if (reinterpret_cast<intptr_t>(g_object_get_data(t.view, "pw-capture-prefix")) != mark) {
            g_object_set_data(t.view, "pw-capture-prefix", reinterpret_cast<gpointer>(mark));
            g_capture_hooks.relabel(t.view);
        }
        if (!capture_state::in_use(u)) {
            g_object_set_data(t.view, "pw-capture-order", nullptr);
            continue;
        }
        auto order = static_cast<unsigned>(reinterpret_cast<uintptr_t>(g_object_get_data(t.view, "pw-capture-order")));
        if (!order) {
            order = ++g_capture_starts;
            g_object_set_data(t.view, "pw-capture-order", reinterpret_cast<gpointer>(static_cast<uintptr_t>(order)));
        }
        const gchar* uri = webkit_web_view_get_uri(t.view);
        u.host = uri ? SitePrefs::host_of(uri) : std::string();
        if (u.host.empty()) u.host = ui_i18n::say("this page");
        u.front = t.front;
        u.isolated = t.isolated;
        u.order = order;
        uses.push_back(std::move(u));
        views.push_back(t.view);
    }
    return uses;
}

inline bool capture_focus_in(GtkWidget* bar) {
    if (!bar || !g_capture_hooks.window) return false;
    GtkWidget* focus = gtk_window_get_focus(g_capture_hooks.window);
    return focus && gtk_widget_get_parent(focus) == bar;
}

// The toast is about to lose the button that has the keyboard: the page gets it first.
inline void capture_leave(GtkWidget* bar) {
    if (capture_focus_in(bar) && g_capture_hooks.focus_page) g_capture_hooks.focus_page();
}

// A button the keyboard was put on. If it goes while it has the keyboard (answered, replaced, its tab closed), the
// page gets it. Later, in the main loop: a closing tab is still being taken down when its question goes.
inline void capture_follow(GtkWidget* button) {
    if (g_object_get_data(button, "pw-follow")) return;
    g_object_set_data(button, "pw-follow", button);
    g_signal_connect_data(button, "unmap", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) {
        if (!capture_app_alive()) return;
        g_idle_add(+[](gpointer) -> gboolean {
            if (!capture_app_alive() || !g_capture_hooks.window) return 0;
            GtkWidget* focus = gtk_window_get_focus(g_capture_hooks.window);
            if (!focus || !gtk_widget_is_visible(focus)) g_capture_hooks.focus_page();
            return 0;
        }, nullptr);
    }), nullptr, nullptr, 0);
}

// The time of a toast. It does not go while its button has the keyboard; `source` holds the running timer.
inline void capture_toast_timer(GtkWidget* bar, guint* source, int duration_ms) {
    if (*source) g_source_remove(*source);
    const int ms = duration_ms > 1 ? duration_ms : 1;
    g_object_set_data(bar, "pw-toast-source", source);
    g_object_set_data(bar, "pw-toast-ms", reinterpret_cast<gpointer>(static_cast<intptr_t>(ms)));
    *source = g_timeout_add(static_cast<guint>(ms), +[](gpointer data) -> gboolean {
        auto* toast = static_cast<GtkWidget*>(data);
        if (capture_focus_in(toast)) return 1;
        if (auto* running = static_cast<guint*>(g_object_get_data(toast, "pw-toast-source"))) *running = 0;
        gtk_widget_hide(toast);
        return 0;
    }, bar);
}

// "focus-out-event" of the toast's button: the keyboard left, so the toast gets its usual time again.
inline gboolean capture_toast_left(GtkWidget* button, void*, gpointer) {
    GtkWidget* bar = capture_app_alive() ? gtk_widget_get_parent(button) : nullptr;
    if (!bar || !gtk_widget_get_visible(bar)) return 0;
    if (auto* source = static_cast<guint*>(g_object_get_data(bar, "pw-toast-source")))
        capture_toast_timer(bar, source, static_cast<int>(reinterpret_cast<intptr_t>(g_object_get_data(bar, "pw-toast-ms"))));
    return 0;
}

// Brings the bar and the tab titles up to date. true = a device is in use.
inline bool capture_refresh() {
    if (!capture_app_alive()) return false;
    std::vector<WebKitWebView*> views;
    const std::vector<capture_state::Use> uses = capture_collect(views);
    const capture_state::Use* s = capture_state::shown(uses);
    if (!s) {
        if (g_capture_bar && gtk_widget_get_visible(g_capture_bar)) {
            const bool had_focus = capture_focus_in(g_capture_bar);
            gtk_widget_hide(g_capture_bar);
            if (had_focus) g_capture_hooks.focus_page();
        }
        return false;
    }
    if (!g_capture_timer)  // a closed tab or a page that was left may send no signal
        g_capture_timer = g_timeout_add(500, +[](gpointer) -> gboolean {
            if (capture_refresh()) return 1;
            g_capture_timer = 0;
            return 0;
        }, nullptr);
    if (!g_capture_bar) return true;
    const std::string text = ui_i18n::say(capture_state::sentence(*s)) + ui_i18n::say(capture_state::isolated_part(*s)) +
                             ui_i18n::say(capture_state::others_part(*s, uses.size() - 1));
    auto* label = reinterpret_cast<GtkLabel*>(g_capture_lbl);
    if (text != gtk_label_get_text(label)) gtk_label_set_text(label, text.c_str());
    const char* pause = capture_state::paused(*s) ? "Continue" : "Pause";
    if (g_object_get_data(g_capture_pause, "pw-label") != pause) {
        g_object_set_data(g_capture_pause, "pw-label", const_cast<char*>(pause));
        gtk_button_set_label(reinterpret_cast<GtkButton*>(g_capture_pause), ui_i18n::say(pause).c_str());
    }
    if (!gtk_widget_get_visible(g_capture_bar)) {
        gtk_widget_set_no_show_all(g_capture_bar, 0);
        gtk_widget_show_all(g_capture_bar);
        gtk_widget_set_no_show_all(g_capture_bar, 1);
    }
    if (s->front) gtk_widget_hide(g_capture_show);
    else gtk_widget_show(g_capture_show);
    return true;
}

// One button of the bar, for the use the bar shows now.
inline void capture_press(GtkWidget* button) {
    if (!capture_app_alive()) return;
    std::vector<WebKitWebView*> views;
    const std::vector<capture_state::Use> uses = capture_collect(views);
    const capture_state::Use* s = capture_state::shown(uses);
    if (s) {
        WebKitWebView* view = views[static_cast<size_t>(s - uses.data())];
        const int states[3] = {s->camera, s->microphone, s->display};
        const int to = button == g_capture_stop ? capture_state::kNone
                       : capture_state::paused(*s) ? capture_state::kActive : capture_state::kMuted;
        if (button == g_capture_show) g_capture_hooks.show_tab(view);
        else
            for (int i = 0; i < 3; ++i)
                if (states[i] != capture_state::kNone) capture_api().set[i](view, to);
    }
    capture_refresh();
}

// Builds the bar once and puts it under the permission bar (or where that one will come, under `after`).
inline void capture_ensure_bar(GtkWidget* root_box, GtkWidget* after) {
    if (g_capture_bar || !root_box || !capture_api().ok) return;
    g_capture_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_name(g_capture_bar, "site-bar");
    GtkWidget* dot = gtk_label_new("\xE2\x97\x8F");
    gtk_widget_set_name(dot, "capture-dot");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_capture_bar), dot, 0, 0, 0);
    g_capture_lbl = gtk_label_new("");
    gtk_widget_set_name(g_capture_lbl, "site-bar-lbl");
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(g_capture_lbl), 0.0f);
    gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(g_capture_lbl), 3);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_capture_bar), g_capture_lbl, 1, 1, 0);
    for (const auto& [slot, name] : {std::pair<GtkWidget**, const char*>{&g_capture_show, "Show tab"},
                                     {&g_capture_pause, "Pause"}, {&g_capture_stop, "Stop"}}) {
        GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(name).c_str());
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "plain-btn");
        g_signal_connect_data(b, "clicked", reinterpret_cast<GCallback>(+[](GtkButton* pressed, gpointer) {
            capture_press(reinterpret_cast<GtkWidget*>(pressed));
        }), nullptr, nullptr, 0);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_capture_bar), b, 0, 0, 0);
        *slot = b;
    }
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(root_box), g_capture_bar, 0, 1, 0);
    GtkWidget* above = g_perm_bar ? g_perm_bar : after;
    gint pos = 0, i = 0;
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(root_box));
    for (GList* it = kids; it; it = it->next) {
        if (it->data == g_capture_bar) continue;
        ++i;
        if (it->data == above) pos = i;
    }
    g_list_free(kids);
    gtk_box_reorder_child(reinterpret_cast<GtkBox*>(root_box), g_capture_bar, pos);
    gtk_widget_set_no_show_all(g_capture_bar, 1);
    gtk_widget_hide(g_capture_bar);
}

// Called once for every web view of a tab.
inline void capture_watch(WebKitWebView* view) {
    if (!view) return;
    const char* mock = std::getenv("PEROW_MOCK_CAPTURE");  // test help: a test picture instead of a real camera
    if (mock && std::strcmp(mock, "1") == 0) {
        const auto set_mock = reinterpret_cast<void (*)(WebKitSettings*, gboolean)>(
            dlsym(RTLD_DEFAULT, "webkit_settings_set_enable_mock_capture_devices"));
        if (set_mock) set_mock(webkit_web_view_get_settings(view), 1);
    }
    if (!capture_api().ok) return;
    for (const char* signal : {"notify::camera-capture-state", "notify::microphone-capture-state",
                               "notify::display-capture-state"}) {
        // The signal can come while a tab is being taken down: the work waits for the main loop.
        g_signal_connect_data(view, signal, reinterpret_cast<GCallback>(+[](GObject*, void*, gpointer) {
            if (g_capture_queued || !capture_app_alive()) return;
            g_capture_queued = true;
            g_idle_add(+[](gpointer) -> gboolean {
                g_capture_queued = false;
                capture_refresh();
                return 0;
            }, nullptr);
        }), nullptr, nullptr, 0);
    }
}

// "Block" chosen for the camera or the microphone of a host ends a running use there.
inline void capture_block(const std::string& host, const std::string& kind, const std::string& value) {
    if (value != "block" || (kind != "camera" && kind != "microphone") || host.empty()) return;
    if (!capture_api().ok || !g_capture_hooks.tabs) return;
    const int i = kind == "camera" ? 0 : 1;
    for (const CaptureTab& t : g_capture_hooks.tabs()) {
        const gchar* uri = webkit_web_view_get_uri(t.view);
        if (uri && SitePrefs::host_of(uri) == host && capture_api().get[i](t.view) != capture_state::kNone)
            capture_api().set[i](t.view, capture_state::kNone);
    }
    capture_refresh();
}

// The buttons of a bar, in their order (only what can take the keyboard now).
inline std::vector<GtkWidget*> capture_bar_stops(GtkWidget* bar) {
    std::vector<GtkWidget*> stops;
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(bar));
    for (GList* it = kids; it; it = it->next) {
        auto* w = static_cast<GtkWidget*>(it->data);
        if (gtk_widget_get_visible(w) && gtk_widget_get_can_focus(w)) stops.push_back(w);
    }
    g_list_free(kids);
    return stops;
}

// The action "Go to the question or camera bar": the permission bar, the save-password bar, the camera bar, then a
// toast with a button (capture_state::first_stop). false = none of them is there. Only this action moves the keyboard.
inline bool capture_focus_bar() {
    capture_refresh();
    GtkWidget* const bars[4] = {g_perm_bar, save_login_ui::prompt().bar, g_capture_bar,
                                g_capture_hooks.toast_bar ? g_capture_hooks.toast_bar() : nullptr};
    std::vector<GtkWidget*> stops[4];
    for (int i = 0; i < 4; ++i)
        if (bars[i] && gtk_widget_get_visible(bars[i])) stops[i] = capture_bar_stops(bars[i]);
    const capture_state::KeyStop first =
        capture_state::first_stop(!stops[0].empty(), !stops[1].empty(), !stops[2].empty(), !stops[3].empty());
    if (first == capture_state::KeyStop::None) return false;
    const int i = static_cast<int>(first);
    if (first == capture_state::KeyStop::Permission) g_capture_question = gtk_label_get_text(reinterpret_cast<GtkLabel*>(g_perm_lbl));
    if (first == capture_state::KeyStop::SaveLogin) g_capture_save_question = save_login_ui::prompt().waiting.number;
    for (GtkWidget* button : stops[i]) capture_follow(button);
    gtk_widget_grab_focus(stops[i].front());
    return true;
}

// Keys while the keyboard is in one of these bars or on the toast's button. true = the key is used up.
inline bool capture_bar_key(guint keyval, bool ctrl_or_alt, bool shift) {
    constexpr guint kSpace = 0x20, kKeypadSpace = 0xff80;
    if (ctrl_or_alt || !g_capture_hooks.window) return false;
    GtkWidget* focus = gtk_window_get_focus(g_capture_hooks.window);
    GtkWidget* bar = focus ? gtk_widget_get_parent(focus) : nullptr;
    GtkWidget* const save = save_login_ui::prompt().bar;
    GtkWidget* const toast = g_capture_hooks.toast_bar ? g_capture_hooks.toast_bar() : nullptr;
    if (!bar || (bar != g_perm_bar && bar != g_capture_bar && bar != save && bar != toast)) return false;
    if (keyval == GDK_KEY_Escape) {  // only leaves: nothing is answered
        g_capture_hooks.focus_page();
        return true;
    }
    if (keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) {
        const std::vector<GtkWidget*> stops = capture_bar_stops(bar);
        const bool back = shift || keyval == GDK_KEY_ISO_Left_Tab;
        for (size_t i = 0; i < stops.size(); ++i)
            if (stops[i] == focus) {
                GtkWidget* next = stops[(i + (back ? stops.size() - 1 : 1)) % stops.size()];
                capture_follow(next);
                gtk_widget_grab_focus(next);
                break;
            }
        return true;
    }
    if (keyval != GDK_KEY_Return && keyval != GDK_KEY_KP_Enter && keyval != kSpace && keyval != kKeypadSpace) return false;
    if (bar == toast) {  // the page first: what the button does may take the keyboard itself
        g_capture_hooks.focus_page();
        gtk_button_clicked(reinterpret_cast<GtkButton*>(focus));
        return true;
    }
    const bool answers = bar == save || (bar == g_perm_bar && focus != g_perm_remember);
    // Another question took the place of the one the keyboard was put on: this key press was not meant for it.
    const bool other = bar == save ? g_capture_save_question != save_login_ui::prompt().waiting.number
                                   : answers && g_capture_question != gtk_label_get_text(reinterpret_cast<GtkLabel*>(g_perm_lbl));
    if (other) {
        g_capture_hooks.focus_page();
        return true;
    }
    gtk_button_clicked(reinterpret_cast<GtkButton*>(focus));
    // After an answer the next press must not answer the next question.
    if (answers) g_capture_hooks.focus_page();
    return true;
}

// The question is also the accessible name of the permission bar, for screen readers.
inline void capture_announce_questions() {
    if (!g_perm_lbl || g_object_get_data(g_perm_lbl, "pw-announce")) return;
    g_object_set_data(g_perm_lbl, "pw-announce", g_perm_lbl);
    g_signal_connect_data(g_perm_lbl, "notify::label", reinterpret_cast<GCallback>(+[](GObject*, void*, gpointer) {
        static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
        static const auto set_name = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
        if (!accessible || !set_name || !g_perm_bar || !g_perm_lbl) return;
        if (gpointer a = accessible(g_perm_bar)) set_name(a, gtk_label_get_text(reinterpret_cast<GtkLabel*>(g_perm_lbl)));
    }), nullptr, nullptr, 0);
}

}  // namespace horeyeus
