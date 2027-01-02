#pragma once
// A setting changed in another window of the same PEROW (by roman a. s. arco): what has to happen here for each key, which
// changes mean weaker protection, and the words for them. Pure: config.hpp includes this file, so this file must not
// include config.hpp.
//
// A new setting needs one line in table(); the tests fail until it has one. Without a line it still follows: the pages,
// the views and the page scripts are renewed.

#include <algorithm>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace horeyeus::settings_follow {

// ==================== WHAT A CHANGE NEEDS ====================
// Open Settings pages are loaded again after every change, so kNone still shows there.
enum Effect : unsigned {
    kNone = 0,
    kPages = 1u << 0,        // the built-in pages that show settings or home page data
    kAllPages = 1u << 1,     // every built-in page without a state of its own (language)
    kThemeCss = 1u << 2,
    kLayout = 1u << 3,       // toolbar and tab places, tab styles and labels
    kViews = 1u << 4,        // theme, user agent and switches of the open views
    kScripts = 1u << 5,      // page scripts, filter and style sheets
    kMedia = 1u << 6,        // engine switches of the open views
    kPopups = 1u << 7,
    kFilter = 1u << 8,       // the filter list is read again
    kBookmarksBar = 1u << 9,
    kTabs = 1u << 10,        // tab widths and close buttons
    kJs = 1u << 11,          // JavaScript blocker
    kButtons = 1u << 12,     // ISO, TOR, JS buttons, shield panel
    kScale = 1u << 13,
    kSpell = 1u << 14,
    kPasswords = 1u << 15,
    kVim = 1u << 16,
    kDark = 1u << 17,        // websites that are open
    kClosedTabs = 1u << 18,
    kDownloads = 1u << 19,
    kAi = 1u << 20,
};

inline constexpr unsigned kLook = kThemeCss | kLayout | kViews | kScripts | kPages | kButtons;
inline constexpr unsigned kUnknown = kScripts | kViews | kPages;

// Every config.ini key. beta_<option> keys of the layouts are covered by effects_for().
inline const std::map<std::string, unsigned>& table() {
    static const std::map<std::string, unsigned> t = {
        // look
        {"theme", kLook}, {"custom_theme_code", kLook}, {"theme_follows_reskin", kLook}, {"beta_preset", kLook},
        {"quiet_strip", kLook}, {"toolbar_buttons", kLayout | kPages},
        {"corner_style", kLook}, {"suggestion_animation_enabled", kThemeCss}, {"ui_scale", kScale | kButtons},
        {"ui_language", kAllPages}, {"linux_window_buttons", kNone},  // the buttons are built with the window
        // built-in pages
        {"page_font", kPages}, {"page_text_size", kPages}, {"page_animations", kPages}, {"brand_logo", kPages},
        {"home_show_greeting", kPages}, {"home_show_sites", kPages}, {"home_show_tools", kPages},
        {"home_show_driftline", kPages}, {"home_background", kPages}, {"home_background_image", kPages}, {"home_art", kPages},
        {"home_pins", kPages}, {"home_sites", kPages}, {"home_sites_count", kPages}, {"home_show_reading", kPages}, {"show_tips", kPages},
        {"hidden_home_cards", kPages}, {"hidden_top_sites", kPages}, {"release_seen", kPages},
        {"new_look_asked", kPages},
        {"engagement_badges_enabled", kPages}, {"search_engine", kPages}, {"custom_search_url", kPages},
        {"autofill_profile", kPages}, {"password_never_sites", kPages},
        // tabs, windows and bars
        {"bookmarks_bar_mode", kBookmarksBar}, {"bookmarks_bar_enabled", kBookmarksBar}, {"homepage", kBookmarksBar},
        {"new_tab_page", kBookmarksBar}, {"tab_min_size", kTabs}, {"tab_close_button", kTabs},
        {"tab_drag_mode", kNone}, {"tab_links_open", kNone}, {"tab_after_close", kNone}, {"confirm_close_tabs", kNone},
        {"ask_typed_text", kNone},
        {"restore_tabs", kClosedTabs}, {"startup_url", kNone}, {"startup_pages", kNone},
        {"unload_idle_tabs_minutes", kNone}, {"mouse_gestures", kNone},
        {"side_panel_open", kNone}, {"side_panel_section", kNone}, {"side_panel_width", kNone},
        {"sync_bookmarks", kNone}, {"sync_tabs", kNone}, {"sync_settings", kNone}, {"sync_auto", kNone},  // read at each sync
        // read where they are used
        {"download_dir", kNone}, {"ask_download_location", kNone}, {"remember_downloads", kDownloads},
        {"downloads_popup", kNone}, {"battery_less_drawing", kNone},
        {"history_keep", kNone}, {"search_keywords", kNone}, {"web_suggestions_enabled", kNone},
        {"email_links", kNone}, {"email_links_url", kNone}, {"autofill_enabled", kNone},
        {"auto_update_enabled", kNone}, {"update_manifest_url", kNone}, {"extensions_store_url", kNone},
        {"forum_url", kNone}, {"reader_size", kNone}, {"reader_width", kNone}, {"reader_font", kNone},
        {"reader_colors", kNone}, {"debug_logs_enabled", kNone},
        // engine and pages
        {"hardware_acceleration", kMedia}, {"smooth_scrolling", kMedia}, {"min_font_size", kMedia},
        {"smooth_media_playback", kMedia | kScripts}, {"auto_fullscreen_videos", kMedia | kScripts}, {"video_corner", kNone},
        {"default_zoom", kNone}, {"force_dark_web", kScripts | kDark}, {"vim_mode_enabled", kVim | kScripts | kViews},
        {"spell_check", kSpell}, {"spell_check_languages", kSpell}, {"allow_popups", kPopups},
        {"selection_bar", kNone}, {"selection_bar_never_sites", kNone},
        {"password_manager_enabled", kPasswords | kScripts | kPages},
        // privacy
        {"strip_tracking_params", kNone}, {"https_only", kNone}, {"https_only_sites", kNone}, {"copycat_warning", kScripts}, {"gpc_enabled", kMedia},
        {"adblock_enabled", kFilter}, {"filter_list_path", kFilter}, {"adblock_source", kFilter}, {"adblock_asked", kPages}, {"hide_cookie_banners", kScripts},
        {"strict_tracker_block_on_start", kButtons}, {"permission_defaults", kNone},
        {"clear_cookies_on_exit", kNone}, {"cookie_keep_sites", kNone},
        {"isolate_tabs", kButtons | kPages}, {"js_blocker_enabled", kJs | kButtons | kPages},
        {"tor_whole_browser", kNone}, {"tor_socks_port", kNone},
        // the AI page
        {"ai_mode", kAi}, {"ai_onboarded_version", kAi}, {"ai_autoopen_shown", kNone}, {"ai_local_model", kAi},
        {"ai_idle_unload_min", kAi},
        // reskin bookkeeping
        {"beta_reskins_installed", kPages}, {"beta_reskins_prompted", kNone}, {"beta_vote_consent", kPages},
        {"beta_vote_id", kNone}, {"beta_voted", kPages},
        // reading aids (their sheet follows the views)
        {"aid_contrast", kViews | kPages}, {"aid_spacing", kViews | kPages}, {"aid_links", kViews | kPages},
        {"aid_focus", kViews | kPages}, {"aid_motion", kViews | kPages}, {"aid_skip_sites", kViews | kPages},
    };
    return t;
}

inline unsigned effects_for(const std::string& key) {
    const auto it = table().find(key);
    if (it != table().end()) return it->second;
    if (key.rfind("beta_", 0) == 0) return kLook;
    return kUnknown;
}

inline unsigned effects_for(const std::vector<std::string>& keys) {
    unsigned out = kNone;
    for (const std::string& k : keys) out |= effects_for(k);
    return out;
}

// Whether an open tab at `uri` is loaded again. `any` = something changed (settings, shortcuts or site settings).
inline bool reloads(const std::string& uri, unsigned effects, bool any) {
    if (uri.rfind("perow://", 0) != 0) return false;
    const auto starts = [&uri](std::initializer_list<const char*> heads) {
        for (const char* h : heads)
            if (uri.rfind(h, 0) == 0) return true;
        return false;
    };
    // notes and AI keep what is typed and shown in the page; the others are about one moment of one tab
    if (starts({"perow://notes", "perow://ai", "perow://tor-blocked", "perow://qr"})) return false;
    if (any && starts({"perow://settings", "perow://extensions", "perow://site-settings"})) return true;
    if (effects & kAllPages) return true;
    return (effects & kPages) && starts({"perow://home", "perow://reskins", "perow://bookmarks", "perow://downloads",
                                          "perow://history", "perow://account", "perow://reading", "perow://passwords",
                                          "perow://highlights"});
}

// On these pages a focused text field waits even while it is empty: a form is being filled in.
inline bool waits_for_any_field(const std::string& uri) {
    return uri.rfind("perow://settings", 0) == 0 || uri.rfind("perow://extensions", 0) == 0 ||
           uri.rfind("perow://site-settings", 0) == 0 || uri.rfind("perow://passwords", 0) == 0;
}

// ==================== PAGE SCRIPTS ====================
namespace detail {
inline constexpr const char* kFieldJs =
    "function field(){var e=document.activeElement;if(!e)return null;"
    "if(e.tagName==='TEXTAREA'||e.isContentEditable)return e;"
    "if(e.tagName==='INPUT'&&/^(|text|search|url|email|password|number|tel)$/i.test(e.getAttribute('type')||''))return e;"
    "return null;}";
}

// For a built-in page: loads it again, but not while the user is typing in it; then when the field loses the focus.
// A "?lang=" in the address would set the old language again, so it is dropped.
inline std::string reload_unless_typing_script(bool any_field) {
    return std::string("(function(){") + detail::kFieldJs +
           "function go(){var e=field();if(e&&(" + (any_field ? "true" : "e.value||e.textContent") +
           ")){if(!window.__pwFollow){window.__pwFollow=1;e.addEventListener('blur',function(){window.__pwFollow=0;"
           "setTimeout(go,150);},{once:true});}return;}"
           "if(location.search.indexOf('lang=')>=0)location.replace(location.pathname);else location.reload();}"
           "go();})();";
}

// For a website: true while the focus is in a text field or in a frame, where it cannot be told.
inline std::string typing_script() {
    return std::string("(function(){") + detail::kFieldJs +
           "var a=document.activeElement;return !!(field()||(a&&a.tagName==='IFRAME'));})();";
}

// ==================== WEAKER PROTECTION ====================
// What to call it when `key` going from `before` to `after` (config.ini values) protects less; "" when it does not.
inline std::string weaker_name(const std::string& key, const std::string& before, const std::string& after) {
    const bool off = before == "1" && after == "0";
    const auto list = [](const std::string& s) {
        std::vector<std::string> out;
        std::istringstream in(s);
        for (std::string item; std::getline(in, item, ',');)
            if (!item.empty()) out.push_back(item);
        return out;
    };
    const auto lacks = [&](const std::string& have, const std::string& in) {  // an entry of `in` that `have` does not have
        const auto h = list(have);
        for (const auto& x : list(in))
            if (std::find(h.begin(), h.end(), x) == h.end()) return true;
        return false;
    };
    if (key == "adblock_enabled") return off ? "blocking off" : "";
    if (key == "filter_list_path") return !before.empty() && after.empty() ? "blocking off" : "";
    if (key == "strict_tracker_block_on_start") return off ? "blocking of cookies from other sites off" : "";
    if (key == "strip_tracking_params") return off ? "tracking parameter removal off" : "";
    if (key == "https_only") return off ? "secure connections only off" : "";
    if (key == "https_only_sites") return lacks(before, after) ? "a site without a secure connection allowed" : "";
    if (key == "gpc_enabled") return off ? "privacy signal off" : "";
    if (key == "isolate_tabs") return off ? "tab isolation off" : "";
    if (key == "js_blocker_enabled") return off ? "JavaScript blocker off" : "";
    if (key == "clear_cookies_on_exit") return off ? "deleting cookies when closing off" : "";
    if (key == "allow_popups") return before == "0" && after == "1" ? "pop-up windows allowed" : "";
    if (key == "permission_defaults") return lacks(after, before) ? "fewer permissions refused" : "";
    return "";
}

// "Changed in another window: JavaScript blocker off, blocking off"; `say` translates each part.
inline std::string weaker_notice(const std::vector<std::string>& names,
                                 const std::function<std::string(const std::string&)>& say) {
    std::string out;
    std::vector<std::string> seen;
    for (const std::string& n : names) {
        if (n.empty() || std::find(seen.begin(), seen.end(), n) != seen.end()) continue;
        seen.push_back(n);
        out += (out.empty() ? say("Changed in another window: ") : std::string(", ")) + say(n);
    }
    return out;
}

inline const char* tor_notice(bool on) {
    return on ? "Tor was turned on in another window." : "Tor was turned off in another window.";
}
inline const char* tor_button(bool on) { return on ? "Turn on here too" : "Turn off here too"; }

}  // namespace horeyeus::settings_follow
