#pragma once
// The address a pop-up window shows (by roman a. s. arco).
//
// A pop-up has no address bar, only one line with the address. That line must name the page the window really holds:
//  * a page that has arrived (the view "committed" to it) is always shown, with or without a title;
//  * between two pages only a move inside the same site part is shown (pushState, #links). An address on another host is
//    then one that was only asked for: it may never answer, and the old page would stand under a false name.
#include <cctype>
#include <string>

namespace horeyeus::popup_address {

// "https://shop.example:8443" of a full address, in small letters. Empty when it has no such part (about:blank).
inline std::string origin(const std::string& uri) {
    const size_t scheme = uri.find("://");
    if (scheme == std::string::npos || scheme == 0) return {};
    std::string out = uri.substr(0, uri.find_first_of("/?#\\", scheme + 3));
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// The address to show after a change. `now` = the one shown (empty: no page has arrived yet), `uri` = what the view reports.
inline std::string shown(const std::string& now, const std::string& uri, bool arrived) {
    if (uri.empty()) return now;
    if (arrived) return uri;
    const std::string from = origin(now);
    return !from.empty() && from == origin(uri) ? uri : now;
}

}  // namespace horeyeus::popup_address
