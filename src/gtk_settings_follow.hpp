#pragma once
// A setting changed in another window of the same PEROW counts in this one (by roman a. s. arco). Every window is a
// process: the data folder is watched (the files are written by renaming), and looked at again when the window gets the
// focus. settings_follow.hpp says what a change needs. Included by browser_ui.cpp only, after the other gtk_ headers.

#include "app_window.hpp"
#include "browser_ui.hpp"
#include "changed_settings.hpp"
#include "gtk_user_scripts.hpp"
#include "gtk_webkit_abi.hpp"
#include "settings_follow.hpp"
#include "ui_i18n.hpp"

#include <dlfcn.h>
#include <sys/stat.h>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace horeyeus::gtk_settings_follow {

// What the window lends. The functions reach the parts of the window that are not public.
struct Host {
    BrowserApp* app = nullptr;
    UserConfig* config = nullptr;
    keybinds::Keymap* keys = nullptr;
    site_modes::Rules* rules = nullptr;
    SitePrefs* sites = nullptr;
    std::filesystem::path sites_file;
    GtkWidget* window = nullptr;
    std::function<std::vector<BrowserTab*>()> tabs;
    std::function<void(unsigned effects)> parts;              // the effects only the window can do
    std::function<void(BrowserTab*, bool zoom)> site_changed;  // zoom, user agent, pop-ups, autoplay of one open tab
};

// Told when another window changed a sync_ key (gtk_sync.hpp).
inline std::function<void()> on_sync_keys;

namespace detail {

struct Stamp {
    unsigned long long inode = 0, size = 0;
    long long seconds = 0, nanos = 0;
    bool operator==(const Stamp&) const = default;
};

struct State {
    Host host;
    void* monitor = nullptr;
    guint timer = 0;
    bool focus_due = false;
    bool stopped = false;
    bool weaker_waits = false;            // a weaker value of another window waits for the focus
    std::optional<bool> tor_elsewhere;    // another window has Tor on (or off), unlike this one
    bool tor_told = false;
    std::map<std::string, Stamp> stamps;  // file -> as last read
    std::vector<std::string> banner_hosts;  // sites with blocking off when the views were last set to them
};

inline State* g_state = nullptr;

// True when the file is another one than the last time; `filled` when it holds anything.
inline bool changed(const std::filesystem::path& file, bool* filled = nullptr) {
    struct stat st {};
    if (::stat(file.c_str(), &st) != 0) return false;  // missing: nothing changes
    const Stamp now{static_cast<unsigned long long>(st.st_ino), static_cast<unsigned long long>(st.st_size),
                    static_cast<long long>(st.st_mtim.tv_sec), static_cast<long long>(st.st_mtim.tv_nsec)};
    if (filled) *filled = st.st_size > 0;
    Stamp& was = g_state->stamps[file.string()];
    if (was == now) return false;
    was = now;
    return true;
}

// Per-site settings another window stored. True when something is different now.
// They count at once: without waiting for the focus and without a toast, also an Allow or "blocking off" that protects
// less (weaker values of config.ini wait, see check()). Each one is the owner's own click for that one site a moment
// ago, and a page of the site here has to behave as the window said in which the click was made.
inline bool follow_sites(unsigned& effects) {
    State& s = *g_state;
    Host& h = s.host;
    bool filled = false;
    if (!h.sites || h.sites_file.empty() || !changed(h.sites_file, &filled)) return false;
    if (!filled) h.sites->save_file(h.sites_file);  // emptied from outside: this window's copy goes back
    const SitePrefs before = *h.sites;
    h.sites->refresh(h.sites_file);  // what is pending here stays
    const std::vector<std::string> off = h.sites->blocking_off_hosts();
    if (off != s.banner_hosts) {
        s.banner_hosts = off;
        effects |= settings_follow::kScripts;  // the cookie banner sheet and the filter of the open views
    }
    if (*h.sites == before) return false;
    for (BrowserTab* t : h.tabs()) {
        if (!t->web_view || t->udp || t->isolated || t->tor_enabled || h.config->tor_whole_browser) continue;
        const std::string host = SitePrefs::host_of(t->uri);
        if (host.empty()) continue;
        h.site_changed(t, h.sites->zoom(host) != before.zoom(host));
        for (const char* kind : {"camera", "microphone"})  // Block ends what runs
            if (before.permission(host, kind) != Perm::Block && h.sites->permission(host, kind) == Perm::Block)
                capture_block(host, kind, "block");
    }
    return true;
}

inline void reload_pages(unsigned effects, bool any) {
    for (BrowserTab* t : g_state->host.tabs()) {
        if (!t->web_view || t->udp || tab_extra(t->web_view).sleeping) continue;  // an unloaded tab loads fresh
        if (!settings_follow::reloads(t->uri, effects, any)) continue;
        const std::string js = settings_follow::reload_unless_typing_script(settings_follow::waits_for_any_field(t->uri));
        webkit_web_view_evaluate_javascript(t->web_view, js.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
    }
}

// The same calls the settings page makes.
inline void apply(unsigned effects) {
    using namespace settings_follow;
    Host& h = g_state->host;
    BrowserApp* app = h.app;
    if (effects & kThemeCss) app->apply_theme_css();
    if (effects & kLayout) app->apply_beta_layout();
    if (effects & kScripts) app->rebuild_user_scripts();
    if (effects & kViews) app->sync_theme_to_webviews();
    if (effects & kMedia) app->sync_media_settings_to_webviews();
    if (effects & kPopups) app->sync_popup_setting_to_webviews();
    if (effects & kBookmarksBar) app->apply_bookmarks_bar();
    if (effects & kTabs) app->fit_tabs_to_window();
    if (effects & kScale) app->set_window_scale(h.config->ui_scale, false);
    if (effects & kButtons) {
        app->apply_strict_cookies();
        app->update_privacy_control_buttons();
        app->update_privacy_badge();
    }
    if (effects & kAi) {
        app->apply_ai_settings();
        app->refresh_ai_panel_if_stale();
    }
    if (effects & kClosedTabs) closed_tabs_save();
    if ((effects & kDownloads) && download_log::on_switched()) download_log::on_switched()(h.config->remember_downloads);
    h.parts(effects);
}

inline void check() {
    State& s = *g_state;
    Host& h = s.host;
    UserConfig& cfg = *h.config;
    const bool focused = s.focus_due || gtk_window_is_active(reinterpret_cast<GtkWindow*>(h.window));
    s.focus_due = false;
    unsigned effects = settings_follow::kNone;
    bool any = false, filled = false;
    std::vector<std::string> weaker, taken;

    const std::filesystem::path config_file = cfg.config_path();
    const bool config_written = changed(config_file);
    if (config_written || (focused && s.weaker_waits)) {
        auto before = changed_settings::config_values(cfg);
        const UserConfig::TakenOver got = cfg.take_over(focused);
        auto after = changed_settings::config_values(cfg);
        bool tor_held = false;
        s.weaker_waits = false;
        for (const std::string& key : got.held) {
            if (key == "tor_whole_browser") tor_held = true;
            else if (key != "tor_socks_port") s.weaker_waits = true;
        }
        if (!tor_held) {
            s.tor_elsewhere.reset();
            s.tor_told = false;
        } else if (s.tor_elsewhere != !cfg.tor_whole_browser) {
            s.tor_elsewhere = !cfg.tor_whole_browser;
            s.tor_told = false;
        }
        for (const std::string& key : got.taken)
            weaker.push_back(settings_follow::weaker_name(key, before[key], after[key]));
        effects |= settings_follow::effects_for(got.taken);
        taken.assign(got.taken.begin(), got.taken.end());
        any = !got.taken.empty();
    }

    if (on_sync_keys && std::any_of(taken.begin(), taken.end(), [](const std::string& k) { return k.rfind("sync_", 0) == 0; }))
        on_sync_keys();

    const std::string root = UserConfig::data_root_dir();
    if (changed(keybinds::Keymap::path(root), &filled)) {
        const std::string before = h.keys->serialize();
        if (filled) h.keys->load(root);
        else h.keys->save(root);  // emptied from outside, as above
        if (h.keys->serialize() != before) any = true;
    }
    if (changed(site_modes::Rules::path(root), &filled)) {
        const std::string before = h.rules->serialize();
        if (filled) h.rules->load(root);
        else h.rules->save(root);
        if (h.rules->serialize() != before) any = true;
    }
    if (follow_sites(effects)) any = true;
    // User scripts another window switched or removed: WebKit is handed them anew, for the next page load.
    if (changed(gtk_user_scripts::changed_mark(root))) effects |= settings_follow::kScripts;

    if (any || effects) {
        apply(effects);
        reload_pages(effects, any);
    }

    const auto say = [](const std::string& text) { return ui_i18n::say(text); };
    std::string notice = settings_follow::weaker_notice(weaker, say);
    // Tor is never switched from another window: the question is asked where the user is looking.
    if (s.tor_elsewhere && !s.tor_told && focused) {
        const bool on = *s.tor_elsewhere;
        s.tor_told = true;
        notice += (notice.empty() ? "" : ". ") + say(settings_follow::tor_notice(on));
        BrowserApp* app = h.app;
        UserConfig* config = h.config;
        if (app_window::active()) app->show_status_toast(notice, 12000);  // an app window has no switch: no button
        else app->show_status_toast_action(notice, settings_follow::tor_button(on), [app, config, on]() {
            if (config->tor_whole_browser != on) app->toggle_tor_whole_browser();
        }, 12000);
    } else if (!notice.empty()) {
        h.app->show_status_toast(notice, 9000);
    }
}

// One look, `wait` ms from now; changes that come while one is pending are part of it.
inline void schedule(guint wait) {
    if (!g_state || g_state->stopped || g_state->timer) return;
    g_state->timer = g_timeout_add(wait, +[](gpointer) -> gboolean {
        g_state->timer = 0;
        if (!g_state->stopped && app_alive_flag() && app_alive_flag()->load()) check();
        return 0;
    }, nullptr);
}

}  // namespace detail

// What a change of these config keys needs, for values that came from another device.
inline void apply_keys(const std::vector<std::string>& keys) {
    if (!detail::g_state || detail::g_state->stopped || keys.empty()) return;
    const unsigned effects = settings_follow::effects_for(keys);
    detail::apply(effects);
    detail::reload_pages(effects, true);
}

// Once, after the window is made.
inline void start(Host host) {
    static detail::State state;
    state.host = std::move(host);
    state.stopped = false;
    detail::g_state = &state;
    if (state.host.sites) state.banner_hosts = state.host.sites->blocking_off_hosts();

    using MonitorFn = void* (*)(GFile*, int, GCancellable*, GError**);
    static const auto monitor_of = reinterpret_cast<MonitorFn>(dlsym(RTLD_DEFAULT, "g_file_monitor_directory"));
    if (monitor_of) {
        GFile* folder = g_file_new_for_path(UserConfig::data_root_dir().c_str());
        state.monitor = monitor_of(folder, 0, nullptr, nullptr);
        g_object_unref(folder);
    }
    if (state.monitor)
        g_signal_connect_data(state.monitor, "changed", reinterpret_cast<GCallback>(+[](void*, void*, void*, int, gpointer) {
            detail::schedule(300);
        }), nullptr, nullptr, 0);
    g_signal_connect_data(state.host.window, "focus-in-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        if (detail::g_state && !detail::g_state->stopped) {
            detail::g_state->focus_due = true;
            detail::schedule(0);
        }
        return 0;
    }), nullptr, nullptr, 0);
}

// When the window goes away: no timer and no watch may run afterwards.
inline void stop() {
    detail::State* s = detail::g_state;
    if (!s) return;
    s->stopped = true;
    if (s->timer) g_source_remove(s->timer);
    s->timer = 0;
    if (s->monitor) g_object_unref(s->monitor);
    s->monitor = nullptr;
}

}  // namespace horeyeus::gtk_settings_follow
