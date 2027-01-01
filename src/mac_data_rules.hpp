#pragma once
// Saved data and history on macOS (by roman a. s. arco): what needs no Apple class, so the tests run it anywhere.
// The side that talks to WebKit is mac_data.hpp; the same rules as on Windows (win_kept.hpp).

#include "history_select.hpp"
#include "kept_cookies.hpp"
#include "privacy_manager.hpp"
#include "site_modes.hpp"

#include <optional>
#include <set>
#include <string>

namespace horeyeus::mac_data {

// ==================== "STAY SIGNED IN": WHERE IT CAN BE SWITCHED ====================
// Why the switch cannot be used for a tab, "" when it can. `host` is "" for a built-in page.
inline std::string refusal(bool tor, bool isolated, const std::string& host) {
    if (tor) return "Nothing is kept while Tor is on.";
    if (isolated) return "Isolated tabs always forget your sign-ins.";
    if (host.empty()) return "Open a website first, then choose Stay signed in.";
    return {};
}

struct MenuRow {
    std::string label;
    bool enabled = false;
};

inline MenuRow menu_row(bool tor, bool isolated, const std::string& host) {
    if (tor) return {"Stay signed in (not while Tor is on)", false};
    if (isolated) return {"Stay signed in (not in isolated tabs)", false};
    if (host.empty()) return {"Stay signed in (open a website first)", false};
    return {"Stay signed in on " + site_modes::base_domain(host), true};
}

struct SiteChoice {
    std::string site;  // a base domain
    bool on = false;
};

// "site_save:<host>" and "site_remove:<host>" of Settings -> Privacy.
inline std::optional<SiteChoice> site_choice(const std::string& msg) {
    const bool on = msg.rfind("site_save:", 0) == 0;
    if (!on && msg.rfind("site_remove:", 0) != 0) return std::nullopt;
    std::string host = msg.substr(on ? 10 : 12);
    host.erase(0, host.find_first_not_of(" \t\r\n"));
    host.erase(host.find_last_not_of(" \t\r\n") + 1);
    const std::string site = host.empty() ? std::string() : site_modes::base_domain(host);
    if (site.empty()) return std::nullopt;
    return SiteChoice{site, on};
}

// ==================== PAGE STORAGE ====================
// What the page holds, "" when it is not that host's page. `host` comes from PrivacyManager::extract_site_host, which
// lets only letters, digits, dots and dashes through.
inline std::string read_storage_script(const std::string& host) {
    return "(function(){try{return location.hostname==='" + host +
           "'?JSON.stringify(localStorage||{}):'';}catch(_){return '';}})()";
}

// The first characters of the document-start script below: how it is found again among a view's scripts.
inline constexpr const char* kScriptMark = "/*perow-kept-storage*/";

// Puts the stored page storage of `hosts` back into their own pages; "" when there is nothing to put back.
inline std::string restore_script(const PrivacyManager& pm, const std::set<std::string>& hosts) {
    std::string js;
    for (const std::string& host : hosts) js += pm.build_site_storage_restore_script(host);
    return js.empty() ? js : kScriptMark + js;
}

// Drops the hosts under `site` ("": every host) that still wait for their storage. True when one went.
inline bool forget_pending(std::set<std::string>& hosts, const std::string& site) {
    bool gone = false;
    for (auto it = hosts.begin(); it != hosts.end();) {
        if (site.empty() || !kept_cookies::site_for(*it, {site}).empty()) {
            it = hosts.erase(it);
            gone = true;
        } else {
            ++it;
        }
    }
    return gone;
}

// ==================== HISTORY: SEVERAL PAGES OR ONE SITE ====================
// "history-remove-many:" and "history-remove-site:". Nothing for a message of another form (nothing is removed);
// else whether the history could be written.
inline std::optional<bool> remove_history(PrivacyManager& pm, const std::string& msg) {
    if (msg.rfind("history-remove-many:", 0) == 0) {
        const auto urls = history_select::parse_urls(msg.substr(20));
        if (!urls) return std::nullopt;
        return pm.remove_history_entries(std::set<std::string>(urls->begin(), urls->end()));
    }
    if (msg.rfind("history-remove-site:", 0) == 0) {
        const auto host = history_select::parse_host(msg.substr(20));
        if (!host) return std::nullopt;
        pm.remove_history_for_host(*host);
        return !pm.last_removal_failed();
    }
    return std::nullopt;
}

}  // namespace horeyeus::mac_data
