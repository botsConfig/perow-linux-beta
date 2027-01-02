#pragma once
// "Forget this site" and the chosen lists (by roman a. s. arco): the sites whose cookies stay, the sites that may open
// over http, and the sites without a password question or a selection bar. Forgetting a site takes it off all four.
// No platform calls. The names of sites are never logged.

#include "config.hpp"
#include "kept_cookies.hpp"
#include "privacy_manager.hpp"
#include "save_later.hpp"
#include "site_modes.hpp"

#include <string>

namespace horeyeus::forget_lists {

// The four lists as config.ini holds them: hosts, comma separated.
struct Lists {
    std::string cookie_keep_sites, https_only_sites, password_never_sites, selection_bar_never_sites;
};

namespace detail {

// A host without its port and closing dot, in lower case.
inline std::string bare_host(std::string h) {
    const size_t colon = h.rfind(':');
    if (colon != std::string::npos && (h[0] == '[' ? colon > 0 && h[colon - 1] == ']' : h.find(':') == colon)) h.erase(colon);
    return site_modes::normalize_host(h);
}

// True when `entry` is the domain or one of its subdomains. `domain` is a base domain.
inline bool belongs(const std::string& entry, const std::string& domain) {
    const std::string h = bare_host(entry);
    if (h.empty() || domain.empty()) return false;
    return h == domain || (h.size() > domain.size() && h[h.size() - domain.size() - 1] == '.' &&
                           h.compare(h.size() - domain.size(), domain.size(), domain) == 0);
}

inline std::string left_of(const std::string& list, const std::string& domain) {
    std::string out;
    for (size_t at = 0; at < list.size();) {
        size_t end = list.find(',', at);
        if (end == std::string::npos) end = list.size();
        const std::string entry = list.substr(at, end - at);
        if (!entry.empty() && !belongs(entry, domain)) out += (out.empty() ? "" : ",") + entry;
        at = end + 1;
    }
    return out;
}

}  // namespace detail

// The lists without `site`, the rest of its base domain (site_modes::base_domain) included, as its cookies go too.
inline Lists without(const Lists& lists, const std::string& site) {
    const std::string domain = site_modes::base_domain(detail::bare_host(site));
    if (domain.empty()) return lists;
    return {detail::left_of(lists.cookie_keep_sites, domain), detail::left_of(lists.https_only_sites, domain),
            detail::left_of(lists.password_never_sites, domain), detail::left_of(lists.selection_bar_never_sites, domain)};
}

// Takes the site off the four lists, here and in config.ini, and off saved_sites.txt, the stored copy of the cookie
// list. The stored cookies are dropped before this, as that looks the site up on the list.
inline void forget(UserConfig& cfg, PrivacyManager& pm, const std::string& config_path, const std::string& site) {
    const std::string domain = site_modes::base_domain(detail::bare_host(site));
    if (domain.empty()) return;
    // What another window added is only in the file: the lists are taken over from there first, unless this window's
    // own are still waiting to be written.
    if (!save_later::waiting("config:" + config_path)) {
        if (const auto text = kept_cookies::read_text(config_path); text && !text->empty()) {
            UserConfig disk;
            disk.import_config_text(*text);
            cfg.cookie_keep_sites = disk.cookie_keep_sites;
            cfg.https_only_sites = disk.https_only_sites;
            cfg.password_never_sites = disk.password_never_sites;
            cfg.selection_bar_never_sites = disk.selection_bar_never_sites;
            for (const char* key : {"cookie_keep_sites", "https_only_sites", "password_never_sites", "selection_bar_never_sites"})
                cfg.adopt(key);
        }
    }
    const Lists left = without({cfg.cookie_keep_sites, cfg.https_only_sites, cfg.password_never_sites, cfg.selection_bar_never_sites}, domain);
    if (left.cookie_keep_sites != cfg.cookie_keep_sites || left.https_only_sites != cfg.https_only_sites ||
        left.password_never_sites != cfg.password_never_sites || left.selection_bar_never_sites != cfg.selection_bar_never_sites) {
        cfg.cookie_keep_sites = left.cookie_keep_sites;
        cfg.https_only_sites = left.https_only_sites;
        cfg.password_never_sites = left.password_never_sites;
        cfg.selection_bar_never_sites = left.selection_bar_never_sites;
        cfg.save(config_path);
    }
    cfg.refresh_good_copy(config_path);  // always: another window may have taken the site off already
    pm.refresh_saved_sites();
    for (const std::string& entry : pm.saved_sites()) {
        const bool whole = entry.rfind("*.", 0) == 0;
        const std::string host = whole ? entry.substr(2) : entry;
        if (!detail::belongs(host, domain)) continue;
        if (whole) pm.remove_saved_domain(host);
        else pm.remove_saved_site(host);
    }
}

}  // namespace horeyeus::forget_lists
