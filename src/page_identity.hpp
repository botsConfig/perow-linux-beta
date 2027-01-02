#pragma once
// What a page learns about the user of PEROW. The account (being signed in included), the theme, the version and the
// switches are for perow:// pages and, in the top frame, for the project's own website over https, never in an isolated
// or Tor tab. A script that reaches any other page holds none of them. Text and string logic only, unit tested.

#include "config.hpp"
#include "extensions_manager.hpp"
#include "legacy_names.hpp"
#include "navigation.hpp"
#include "reskin_runtime.hpp"
#include "updater.hpp"

#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace horeyeus::page_identity {

// The user agent of every request names the product and its version, nothing the user chose.
inline std::string user_agent(const std::string& version) {
    return "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/605.1.15 (KHTML, like Gecko) " + user_agent_product(version);
}

// What any browser with this engine says, for requests that must not tell which browser asks (the block lists).
inline std::string plain_user_agent() {
    return "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Safari/605.1.15";
}

// The project's own website as location.origin writes it; "" when the account is not on an https address.
inline std::string project_origin(const std::string& api_origin) {
    const std::string url = api_origin.empty() ? std::string(kDefaultOrigin) : api_origin;
    const WebAddress u = parse_web_address(url);
    return u.valid && u.scheme == "https" ? url_origin_of(url) : std::string();
}

// Whether something may be run in a view. `shown` is the address of the page the view shows (committed), not of one still
// loading. `private_view`: an isolated or Tor tab, or Tor for the whole browser.
inline bool may_tell(const std::string& shown, const std::string& origin, bool private_view) {
    if (private_view) return false;
    if (shown.rfind("perow://", 0) == 0) return true;
    return !origin.empty() && url_origin_of(shown) == origin;
}

// The URL patterns of the user script that holds the account.
inline std::vector<std::string> allow_list(const std::string& origin) {
    std::vector<std::string> list{"perow://*/*"};
    if (!origin.empty()) list.push_back("https://" + parse_web_address(origin).host + "/*");
    return list;
}

// First statement of every script that holds any of it. An evaluate during a load lands in the page still shown, so the
// script asks the page itself and touches nothing unless the page qualifies.
inline std::string guard_js(const std::string& origin) {
    std::string guard = "var l=window.location;if(l.protocol!=='perow:'";
    if (!origin.empty())
        guard += "&&!(window.top===window&&l.protocol==='https:'&&l.origin===" + ExtensionsManager::js_string_literal(origin) + ")";
    return guard + ")return;";
}

inline std::string account_literal(const AccountSession& account) {
    if (!account.is_signed_in()) return "{signedIn:false,username:'',karma:0}";
    return "{signedIn:true,username:" + ExtensionsManager::js_string_literal(account.username) +
           ",karma:" + std::to_string(account.karma) + "}";
}

// For every page: the product and that there is a bridge.
inline std::string web_script() {
    return "window.__HOREYEUS_BROWSER__={product:'HorEYEuS',tier:'Unified',bridge:true};";
}

// The account, theme, version and switches. `announce`: tell the open page that the theme changed.
inline std::string own_script(const UserConfig& cfg, const AccountSession& account, bool announce) {
    const auto flag = [](bool on) { return std::string(on ? "true;" : "false;"); };
    std::string js = "(function(){try{" + guard_js(project_origin(account.api_origin));
    js += "window.__HOREYEUS_VIM_MODE__=" + flag(cfg.vim_mode_enabled);
    js += "window.__HOREYEUS_AUTO_FS_VIDEO__=" + flag(cfg.auto_fullscreen_videos);
    js += "window.__HOREYEUS_SMOOTH_MEDIA__=" + flag(cfg.smooth_media_playback);
    js += "window.__HOREYEUS_THEME__=" + ExtensionsManager::js_string_literal(cfg.theme_name()) + ";";
    js += "window.__HOREYEUS_ACCOUNT__=" + account_literal(account) + ";";
    js += "window.__HOREYEUS_BROWSER__=Object.assign(window.__HOREYEUS_BROWSER__||{},{product:'HorEYEuS',tier:'Unified',version:'" +
          std::string(updater::kHorEyeUsVersion) + "',theme:window.__HOREYEUS_THEME__,bridge:true});";
    if (announce)
        js += "window.dispatchEvent(new CustomEvent('horeyeus-theme-change',{detail:{theme:window.__HOREYEUS_THEME__}}));";
    // The reskin's colours: PEROW's own pages here, a website only through an active extension (rebuild_user_scripts).
    js += "if(l.protocol==='perow:'){" + reskin::build_skin_broadcast_js(cfg) + "}";
    return js + "}catch(_){}})();";
}

inline std::string sign_in_script(const AccountSession& account) {
    return "(function(){try{" + guard_js(project_origin(account.api_origin)) +
           "localStorage.setItem('horeyeus_comm_token'," + ExtensionsManager::js_string_literal(account.token) + ");"
           "window.__HOREYEUS_ACCOUNT__=" + account_literal(account) + ";"
           "window.dispatchEvent(new CustomEvent('horeyeus-account-change',{detail:window.__HOREYEUS_ACCOUNT__}));"
           "}catch(_){}})();";
}

// `api_origin` is the one of the account that was just signed out.
inline std::string sign_out_script(const std::string& api_origin) {
    return "(function(){try{" + guard_js(project_origin(api_origin)) +
           "localStorage.removeItem('horeyeus_comm_token');window.__HOREYEUS_ACCOUNT__=" + account_literal(AccountSession{}) +
           ";}catch(_){}})();";
}

// ==================== THE SWITCHES OF THE BOOT SCRIPT ====================
// The boot script runs on every website and needs three switches. They are values inside its own function. An open page
// gets a change as a DOM event, sent from a script world of the browser under a name a page cannot know.

inline const std::string& switch_event() {
    static const std::string name = [] {
        std::random_device rd;
        char buf[48];
        std::snprintf(buf, sizeof(buf), "perow-%08x%08x%08x%08x", rd(), rd(), rd(), rd());
        return std::string(buf);
    }();
    return name;
}

inline constexpr const char* kSwitchWorld = "perow_switches";

inline std::string boot_script(std::string boot, const UserConfig& cfg) {
    const auto flag = [](bool on) { return std::string(on ? "true" : "false"); };
    const auto put = [&boot](const std::string& mark, const std::string& value) {
        const size_t at = boot.find(mark);
        if (at != std::string::npos) boot.replace(at, mark.size(), value);
    };
    put("/*perow-switches*/null", "{vim:" + flag(cfg.vim_mode_enabled) + ",autoFs:" + flag(cfg.auto_fullscreen_videos) +
                                      ",smooth:" + flag(cfg.smooth_media_playback) + "}");
    put("/*perow-event*/''", "'" + switch_event() + "'");
    return boot;
}

inline std::string switches_changed_script(const UserConfig& cfg) {
    const int bits = (cfg.vim_mode_enabled ? 1 : 0) | (cfg.auto_fullscreen_videos ? 2 : 0) | (cfg.smooth_media_playback ? 4 : 0);
    return "document.dispatchEvent(new UIEvent('" + switch_event() + "',{detail:" + std::to_string(bits) + "}));";
}

}  // namespace horeyeus::page_identity
