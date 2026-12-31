// When a page's notification is shown. Pure C++, header-only.
#pragma once

#include "permission_defaults.hpp"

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

}  // namespace horeyeus
