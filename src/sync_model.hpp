#pragma once
// What goes between two devices (by roman a. s. arco): bookmarks and tabs as records and back, which tabs and settings
// may leave, the many-deletions rule and the texts for every answer. Pure: no files, no clock, no window.
//
// Everything that arrives from another device is treated as hostile: only web addresses, every text limited, and a
// setting only when config.ini would read it as exactly that value.

#include "bookmark_tags.hpp"
#include "bookmarks.hpp"
#include "passkeys.hpp"  // Json, json_parse, json_quote, sanitize_utf8
#include "sync_view.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::sync_model {

inline constexpr size_t kMaxAddressBytes = 4096;
inline constexpr size_t kMaxTitleCharacters = 300;
inline constexpr size_t kMaxTabs = 200;
inline constexpr size_t kMaxSettingBytes = 200;

// ==================== ADDRESSES AND TEXTS ====================
// http or https with a host, no control characters or spaces, valid UTF-8, at most kMaxAddressBytes. Not with a
// user name or password in it (https://name:password@host/): those stay on this device.
inline bool web_address(const std::string& url) {
    if (url.size() > kMaxAddressBytes) return false;
    for (size_t i = 0; i < url.size();) {
        char32_t c = 0;
        if (!bookmark_tags::next_code(url, i, c)) return false;
        if (c <= 0x20 || (c >= 0x7F && c <= 0xA0) || c == 0x2028 || c == 0x2029) return false;
    }
    std::string scheme = url.substr(0, 8);
    for (char& c : scheme)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    size_t rest = 0;
    if (scheme.rfind("https://", 0) == 0) rest = 8;
    else if (scheme.rfind("http://", 0) == 0) rest = 7;
    else return false;
    const size_t end = url.find_first_of("/?#\\", rest);
    std::string host = url.substr(rest, end == std::string::npos ? std::string::npos : end - rest);
    if (host.find('@') != std::string::npos) return false;
    if (!host.empty() && host[0] == '[') return host.find(']') != std::string::npos && host.find(']') > 1;
    return !host.empty() && host[0] != ':';
}

// Valid UTF-8, control characters turned into spaces, trimmed, at most `characters` characters.
inline std::string limited(const std::string& text, size_t characters) {
    const std::string valid = passkeys::sanitize_utf8(text);
    std::string out;
    size_t count = 0;
    for (size_t i = 0; i < valid.size() && count < characters;) {
        char32_t c = 0;
        const size_t at = i;
        if (!bookmark_tags::next_code(valid, i, c)) break;  // cannot happen: the text is valid
        if (c < 0x20 || (c >= 0x7F && c <= 0x9F) || c == 0x2028 || c == 0x2029) c = ' ';
        if (c == ' ' && out.empty()) continue;
        if (c == ' ') out += ' ';
        else out.append(valid, at, i - at);
        ++count;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// ==================== BOOKMARKS ====================
namespace detail {

inline std::string folder_of(const std::string& text) {
    std::string t = limited(text, BookmarkManager::kMaxFolderBytes);
    if (t.size() > BookmarkManager::kMaxFolderBytes) {
        size_t cut = BookmarkManager::kMaxFolderBytes;
        while (cut > 0 && (static_cast<unsigned char>(t[cut]) & 0xC0) == 0x80) --cut;
        t.resize(cut);
    }
    while (!t.empty() && t.back() == ' ') t.pop_back();
    std::string out;
    return BookmarkManager::normalize_folder_name(t, out) ? out : std::string();
}

// "YYYY-MM-DD HH:MM" or nothing.
inline std::string added_of(const std::string& text) {
    static const char kShape[] = "0000-00-00 00:00";
    if (text.size() != sizeof(kShape) - 1) return std::string();
    for (size_t i = 0; i < text.size(); ++i) {
        const bool digit = text[i] >= '0' && text[i] <= '9';
        if (kShape[i] == '0' ? !digit : text[i] != kShape[i]) return std::string();
    }
    return text;
}

// A bookmark as the other device gets it. Taking it over and listing it again gives the same.
inline PageBookmark clean(const PageBookmark& b) {
    PageBookmark out;
    out.url = b.url;
    out.title = limited(b.title, kMaxTitleCharacters);
    out.added_at = added_of(b.added_at);
    out.folder = folder_of(b.folder);
    std::string keyword;
    if (b.keyword.size() <= BookmarkManager::kMaxKeywordChars && BookmarkManager::normalize_keyword(b.keyword, keyword))
        out.keyword = keyword;
    // The tag rules of the bookmark list itself (bookmark_tags::kMaxTags), so a list read from disk says the same.
    out.tags = bookmark_tags::clean(b.tags.substr(0, bookmark_tags::kMaxInputBytes));
    return out;
}

inline void add_member(std::string& out, const char* key, const std::string& value) {
    if (value.empty()) return;
    if (out.size() > 1) out += ',';
    out += passkeys::json_quote(key) + ":" + passkeys::json_quote(value);
}

// The records of an array that are objects with a text id, each id once (the first).
inline std::vector<std::pair<std::string, const passkeys::Json*>> records_of(const passkeys::Json& records) {
    std::vector<std::pair<std::string, const passkeys::Json*>> out;
    if (!records.is_array()) return out;
    std::set<std::string> seen;
    for (const auto& r : records.items) {
        const passkeys::Json* id = r.find("id");
        if (id && id->is_string() && seen.insert(id->string).second) out.emplace_back(id->string, &r);
    }
    return out;
}

}  // namespace detail

// The data object of one bookmark. The same bookmark always gives the same text.
inline std::string bookmark_data(const PageBookmark& bookmark) {
    const PageBookmark b = detail::clean(bookmark);
    std::string out = "{";
    detail::add_member(out, "title", b.title);
    detail::add_member(out, "added", b.added_at);
    detail::add_member(out, "folder", b.folder);
    detail::add_member(out, "keyword", b.keyword);
    detail::add_member(out, "tags", b.tags);
    return out + "}";
}

// [{"id":address,"data":{...}}] of the web bookmarks; an address listed twice goes once, the first.
inline std::string bookmark_items(const std::vector<PageBookmark>& list) {
    std::set<std::string> seen;
    std::string out = "[";
    for (const auto& b : list) {
        if (!web_address(b.url) || !seen.insert(b.url).second) continue;
        if (out.size() > 1) out += ',';
        out += "{\"id\":" + passkeys::json_quote(b.url) + ",\"data\":" + bookmark_data(b) + "}";
    }
    return out + "]";
}

// A record of another device as a bookmark. False (out untouched) without a web address or data.
inline bool bookmark_from(const passkeys::Json& record, PageBookmark& out) {
    const passkeys::Json* id = record.find("id");
    const passkeys::Json* data = record.find("data");
    if (!id || !id->is_string() || !web_address(id->string) || !data || !data->is_object()) return false;
    PageBookmark b;
    b.url = id->string;
    b.title = data->get_string("title");
    b.added_at = data->get_string("added");
    b.folder = data->get_string("folder");
    b.keyword = data->get_string("keyword");
    b.tags = data->get_string("tags");
    out = detail::clean(b);
    return true;
}

struct Changes {
    std::vector<PageBookmark> put;
    std::vector<std::string> gone;
};

// `records` = the array of a "pending" event, `now` = the list here, `listed` = address -> bookmark_data as last sent.
// What was changed, added or removed here since then is left alone: it goes out first.
inline Changes take_bookmarks(const passkeys::Json& records, const std::vector<PageBookmark>& now,
                              const std::map<std::string, std::string>& listed) {
    std::map<std::string, const PageBookmark*> here;
    for (const auto& b : now) here.emplace(b.url, &b);

    Changes out;
    std::set<std::string> gone;
    for (const auto& [url, record] : detail::records_of(records)) {
        if (!web_address(url)) continue;
        const auto mine = here.find(url);
        const auto was = listed.find(url);
        const std::string current = mine == here.end() ? std::string() : bookmark_data(*mine->second);
        if (mine == here.end() ? was != listed.end() : was == listed.end() || was->second != current) continue;
        if (record->get_bool("deleted")) {
            if (mine != here.end()) {
                out.gone.push_back(url);
                gone.insert(url);
            }
            continue;
        }
        PageBookmark b;
        if (!bookmark_from(*record, b)) continue;
        if (mine != here.end() && bookmark_data(b) == current) continue;  // keeps what is only local as it is
        out.put.push_back(std::move(b));
    }

    // A keyword two bookmarks claim stays with the smaller address, so both devices decide the same. A bookmark that
    // is never synced keeps its own.
    std::set<std::string> put_urls;
    for (const auto& b : out.put) put_urls.insert(b.url);
    std::map<std::string, std::string> owner, local_only;  // keyword -> address
    const auto claim = [&owner](const PageBookmark& b) {
        if (b.keyword.empty()) return;
        const auto at = owner.emplace(b.keyword, b.url);
        if (!at.second && b.url < at.first->second) at.first->second = b.url;
    };
    for (const auto& b : now) {
        if (gone.count(b.url) || put_urls.count(b.url)) continue;
        if (!web_address(b.url) && !b.keyword.empty()) local_only.emplace(b.keyword, b.url);
        else claim(b);
    }
    for (const auto& b : out.put) claim(b);
    std::vector<PageBookmark> put;
    for (auto& b : out.put) {
        if (!b.keyword.empty() && (local_only.count(b.keyword) || owner[b.keyword] != b.url)) {
            b.keyword.clear();
            const auto mine = here.find(b.url);
            if (mine != here.end() && bookmark_data(b) == bookmark_data(*mine->second)) continue;
        }
        put.push_back(std::move(b));
    }
    out.put = std::move(put);
    return out;
}

// More than 20 and more than 20 % of the web bookmarks here would go: the user is asked first.
inline bool too_many(size_t gone, size_t have) {
    return gone > 20 && static_cast<uint64_t>(gone) * 100 > static_cast<uint64_t>(have) * 20;
}

// ==================== OPEN TABS ====================
struct TabIn {
    std::string url, title;
    bool isolated = false, tor = false, driftline = false;
};

// [{"url":...,"title":...}] of the tabs the other devices may see.
inline std::string tabs_json(const std::vector<TabIn>& tabs, bool tor_everywhere) {
    std::string out = "[";
    size_t count = 0;
    for (const auto& t : tabs) {
        if (tor_everywhere || count >= kMaxTabs) break;
        if (t.isolated || t.tor || t.driftline || !web_address(t.url)) continue;
        if (count++) out += ',';
        out += "{\"url\":" + passkeys::json_quote(t.url) +
               ",\"title\":" + passkeys::json_quote(limited(t.title, kMaxTitleCharacters)) + "}";
    }
    return out + "]";
}

// The tabs of another device from its record {"id","time","data":{"tabs":[...]}}. The name stays empty.
inline sync_view::OtherTabs tabs_from(const passkeys::Json& record) {
    sync_view::OtherTabs out;
    out.id = record.get_string("id");
    const double time = record.get_number("time");
    if (std::isfinite(time) && time > 0 && time < 9e15) out.time_ms = static_cast<int64_t>(time);
    const passkeys::Json* data = record.find("data");
    const passkeys::Json* tabs = data ? data->find("tabs") : nullptr;
    if (record.get_bool("deleted") || !tabs || !tabs->is_array()) return out;
    for (const auto& t : tabs->items) {
        if (out.tabs.size() >= kMaxTabs) break;
        const std::string url = t.get_string("url");
        if (web_address(url)) out.tabs.push_back({url, limited(t.get_string("title"), kMaxTitleCharacters)});
    }
    return out;
}

// ==================== SETTINGS ====================
// The only settings that ever leave the device.
inline const std::vector<std::string>& synced_settings() {
    static const std::vector<std::string> keys = {
        "theme", "page_font", "page_text_size", "page_animations", "home_show_greeting", "home_show_sites",
        "home_show_reading", "show_tips", "search_engine", "default_zoom", "min_font_size", "smooth_scrolling",
        "reader_size", "reader_width", "reader_font", "reader_colors"};
    return keys;
}

// Every other key of settings_follow::table(), written out: a new setting has to be put in one of the two lists.
inline const std::set<std::string>& kept_settings() {
    static const std::set<std::string> keys = {
        "custom_theme_code", "theme_follows_reskin", "beta_preset", "quiet_strip", "toolbar_buttons", "corner_style",
        "suggestion_animation_enabled", "ui_scale", "ui_language", "linux_window_buttons", "brand_logo",
        "home_show_tools", "home_show_driftline", "home_background", "home_background_image", "home_art", "home_pins",
        "home_sites", "home_sites_count", "hidden_home_cards", "hidden_top_sites", "release_seen", "new_look_asked",
        "engagement_badges_enabled", "custom_search_url", "autofill_profile", "password_never_sites",
        "bookmarks_bar_mode", "bookmarks_bar_enabled", "homepage", "new_tab_page", "tab_min_size", "tab_close_button",
        "tab_drag_mode", "tab_links_open", "tab_after_close", "confirm_close_tabs", "ask_typed_text", "restore_tabs",
        "startup_url", "startup_pages", "unload_idle_tabs_minutes", "mouse_gestures", "side_panel_open",
        "side_panel_section", "side_panel_width", "sync_bookmarks", "sync_tabs", "sync_settings", "sync_auto",
        "download_dir", "ask_download_location", "remember_downloads", "downloads_popup", "battery_less_drawing",
        "history_keep", "search_keywords", "web_suggestions_enabled", "email_links", "email_links_url",
        "autofill_enabled", "auto_update_enabled", "update_manifest_url", "extensions_store_url", "forum_url",
        "debug_logs_enabled", "hardware_acceleration", "smooth_media_playback", "auto_fullscreen_videos",
        "video_corner", "force_dark_web", "vim_mode_enabled", "spell_check", "spell_check_languages", "allow_popups",
        "selection_bar", "selection_bar_never_sites", "password_manager_enabled", "strip_tracking_params", "https_only",
        "https_only_sites", "copycat_warning", "gpc_enabled", "adblock_enabled", "filter_list_path", "adblock_source",
        "adblock_asked", "hide_cookie_banners", "strict_tracker_block_on_start", "permission_defaults",
        "clear_cookies_on_exit", "cookie_keep_sites", "isolate_tabs", "js_blocker_enabled", "tor_whole_browser",
        "tor_socks_port", "ai_mode", "ai_onboarded_version", "ai_autoopen_shown", "ai_local_model",
        "ai_idle_unload_min", "beta_reskins_installed", "beta_reskins_prompted", "beta_vote_consent", "beta_vote_id",
        "beta_voted", "aid_contrast", "aid_spacing", "aid_links", "aid_focus", "aid_motion", "aid_skip_sites",
    };
    return keys;
}

namespace detail {

// True when `key` may be synced and config.ini reads `value` as exactly this value.
inline bool setting_ok(const std::string& key, const std::string& value) {
    bool synced = false;
    for (const auto& k : synced_settings()) synced = synced || k == key;
    if (!synced || value.size() > kMaxSettingBytes) return false;
    for (char c : value)  // a line break would make a second line of config.ini out of one value
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) return false;
    if (key == "theme") {  // built-in themes only: a theme line can also carry a whole shared theme
        bool built_in = false;
        for (const auto& theme : UserConfig::all_themes()) built_in = built_in || theme.first == value;
        if (!built_in) return false;
    }
    if (key == "search_engine" && value != "ddg" && value != "wikipedia" && value != "scholar" && value != "brave" &&
        value != "startpage")
        return false;
    UserConfig fresh;
    fresh.import_config_text(key + "=" + value + "\n");
    std::istringstream in(fresh.export_config_text());
    const std::string wanted = key + "=" + value;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == wanted) return true;
    }
    return false;
}

}  // namespace detail

// [{"id":key,"data":{"value":v}}] for the allowed keys that differ from the default or were listed before.
inline std::string setting_items(const std::map<std::string, std::string>& values,
                                 const std::map<std::string, std::string>& defaults,
                                 const std::set<std::string>& listed_before, std::set<std::string>& listed_now) {
    std::set<std::string> now;
    std::string out = "[";
    for (const auto& key : synced_settings()) {
        const auto value = values.find(key);
        if (value == values.end()) continue;
        const auto standard = defaults.find(key);
        const bool before = listed_before.count(key) != 0;
        if (!before && standard != defaults.end() && standard->second == value->second) continue;
        if (!detail::setting_ok(key, value->second)) {
            if (before) now.insert(key);  // an own theme or engine: sent again once it is a built-in one
            continue;
        }
        now.insert(key);
        if (out.size() > 1) out += ',';
        out += "{\"id\":" + passkeys::json_quote(key) + ",\"data\":{\"value\":" + passkeys::json_quote(value->second) + "}}";
    }
    listed_now = std::move(now);  // last: it may be the same set as listed_before
    return out + "]";
}

inline std::vector<std::pair<std::string, std::string>> take_settings(const passkeys::Json& records) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& [key, record] : detail::records_of(records)) {
        const passkeys::Json* data = record->find("data");
        const passkeys::Json* value = data ? data->find("value") : nullptr;
        if (record->get_bool("deleted") || !value || !value->is_string()) continue;
        if (detail::setting_ok(key, value->string)) out.emplace_back(key, value->string);
    }
    return out;
}

// ==================== TEXTS ====================
namespace detail {

// The answers that mean the same everywhere.
inline std::string common_error(const std::string& code) {
    if (code.empty()) return std::string();
    if (code == "clock")
        return "The clocks of the two devices differ by more than 10 minutes. Set the time on both, then try again.";
    if (code == "newer-format") return "The PEROW on the other device is newer. Update this one first.";
    if (code == "no-network") return "This device is not connected to a network.";
    if (code == "busy") return "The other device is busy. Try again in a moment.";
    return "This did not work. Try again.";
}

}  // namespace detail

// A sync with the device `name` failed. The name goes in raw: the page escapes.
inline std::string sync_error_text(const std::string& code, const std::string& name) {
    if (code == "not-found") return std::string();  // the row says it
    if (code == "refused")
        return "\xE2\x80\x9C" + name +
               "\xE2\x80\x9D does not know this device any more. Connect the two again. The clocks of both must be right.";
    return detail::common_error(code);
}

// "Type a code" failed.
inline std::string join_error_text(const std::string& code) {
    if (code == "wrong-code") return "This code is not right.";
    if (code == "code-burnt") return "This code cannot be used any more. Show a new one on the other device.";
    if (code == "expired") return "This code is too old. Show a new one on the other device.";
    if (code == "not-found") return "No device found. Is the code still shown there, and are both in the same network?";
    if (code == "refused") return "This is the code of this device. Type the one the other device shows.";
    return detail::common_error(code);
}

// "Show a code" failed.
inline std::string show_error_text(const std::string& code) {
    if (code == "code-burnt") return "The connection was not finished. Show a new code.";
    if (code == "expired") return "This code is too old.";
    return detail::common_error(code);
}

}  // namespace horeyeus::sync_model
