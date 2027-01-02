#pragma once
// The last good copy of config.ini (by roman a. s. arco): the rules that need no settings object. The reading and
// writing is in UserConfig (config.hpp). No platform calls.

#include <map>
#include <set>
#include <sstream>
#include <string>

namespace horeyeus::good_copy {

inline constexpr const char* kSuffix = ".good";  // config.ini.good, beside config.ini

// Lines every profile gets by itself: they say nothing about what the user chose.
inline bool bookkeeping(const std::string& key) {
    for (const char* k : {"release_seen", "bridge_token", "beta_vote_id", "beta_voted", "beta_vote_consent",
                          "beta_reskins_prompted", "beta_reskins_installed", "new_look_asked"})
        if (key == k) return true;
    return false;
}

// A file that differs from the defaults in less than a quarter as many settings as the copy was probably reset without
// anybody asking: the copy stays. A copy with fewer than 4 says too little to judge.
inline bool keep_old_copy(size_t new_changed, size_t copy_changed) {
    return copy_changed >= 4 && new_changed * 4 < copy_changed;
}

inline std::map<std::string, std::string> values(const std::string& text) {
    std::map<std::string, std::string> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq != std::string::npos) out[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return out;
}

// The entries of one value: a list of sites, a list of lines (saved as "\n"), or the value as a whole.
inline std::set<std::string> entries(const std::string& key, const std::string& value) {
    std::string sep;
    if (key == "cookie_keep_sites" || key == "https_only_sites" || key == "password_never_sites" ||
        key == "selection_bar_never_sites" || key == "aid_skip_sites") sep = ",";
    else if (key == "home_pins" || key == "hidden_top_sites" || key == "search_keywords" || key == "startup_pages") sep = "\\n";
    std::set<std::string> out;
    for (size_t at = 0; at < value.size();) {
        size_t end = sep.empty() ? std::string::npos : value.find(sep, at);
        if (end == std::string::npos) end = value.size();
        if (end > at) out.insert(value.substr(at, end - at));
        at = end + sep.size();
        if (sep.empty()) break;
    }
    return out;
}

// True when something private that config.ini held before and does not hold now is still in the copy.
inline bool copy_has_removed(const std::string& before, const std::string& now, const std::string& copy) {
    const auto was = values(before), is = values(now), kept = values(copy);
    const auto of = [](const std::map<std::string, std::string>& m, const char* key) {
        const auto it = m.find(key);
        return it == m.end() ? std::set<std::string>() : entries(key, it->second);
    };
    for (const char* key : {"autofill_profile", "cookie_keep_sites", "https_only_sites", "password_never_sites",
                            "selection_bar_never_sites", "aid_skip_sites", "home_pins", "hidden_top_sites",
                            "search_keywords", "startup_url", "startup_pages", "custom_search_url", "email_links_url",
                            "download_dir", "filter_list_path"}) {
        const auto old = of(was, key), cur = of(is, key), in_copy = of(kept, key);
        for (const auto& e : old)
            if (!cur.count(e) && in_copy.count(e)) return true;
    }
    return false;
}

}  // namespace horeyeus::good_copy
