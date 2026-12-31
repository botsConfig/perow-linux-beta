// When a page's notification is shown. Pure C++, header-only.
#pragma once

#include "permission_defaults.hpp"
#include "platform.hpp"

#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

namespace horeyeus {

// stored: the site's saved choice. allowed_now: Allow was clicked for this page and not saved. never_by_default: "Never
// ask me" is set for notifications.
inline bool notice_allowed(Perm stored, bool allowed_now, bool never_by_default) {
    if (stored == Perm::Block) return false;
    if (stored == Perm::Allow) return true;  // the site's own Allow counts more than "Never"
    return allowed_now && !never_by_default;
}

// Ends the one-time Allows (a set of (view, host) pairs) of every host `named` picks.
template <class Once, class Named>
void notice_end_once(Once& once, Named named) {
    for (auto it = once.begin(); it != once.end();)
        it = named(it->second) ? once.erase(it) : std::next(it);
}

// True when the text of a settings file refuses notifications for every site: the choice may come from another window.
inline bool notice_never_in(const std::string& config_text) {
    static const std::string key = "permission_defaults=";
    std::istringstream in(config_text);
    std::string line;
    while (std::getline(in, line))
        if (line.rfind(key, 0) == 0 && permission_defaults::blocked(line.substr(key.size()), "notifications")) return true;
    return false;
}

// notice_never_in() of the settings file at `path`. A page may send many notifications, so the file is read again only
// when it is another one. `read` says whether it was read now.
inline bool notice_never_file(const std::string& path, bool* read = nullptr) {
    static std::string last_path;
    static platform::FileStamp seen;
    static bool never = false;
    const platform::FileStamp stamp = platform::file_stamp(path);  // before the read
    const bool again = path != last_path || !(stamp == seen);
    if (again) {
        std::ifstream in(path);
        std::ostringstream text;
        text << in.rdbuf();
        never = notice_never_in(text.str());
        last_path = path;
        seen = stamp;
    }
    if (read) *read = again;
    return never;
}

}  // namespace horeyeus
