#pragma once
// The rule of the address bar on macOS: which address it takes while the shown tab loads or changes its address. As on
// Linux the bar always says where the page is, unless the user has typed something into it. Pure logic, no system headers,
// so the unit tests run it on every system.

#include <string>

namespace horeyeus::mac_address {

// "scheme://host[:port]" of an address; empty when it names no such place (about:, data:, blob:, plain text).
inline std::string origin_prefix(const std::string& address) {
    const std::string::size_type at = address.find("://");
    if (at == std::string::npos || at == 0) return std::string();
    for (std::string::size_type i = 0; i < at; ++i) {  // only a scheme may stand before it
        const char c = address[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.'))
            return std::string();
    }
    return address.substr(0, address.find_first_of("/?#", at + 3));
}

// May the bar, which reads `shown`, take `now`?
//   typed     - the user has changed the bar's text and is still in the field: it stays.
//   committed - the page of `now` is the one on screen, or the browser chose the address itself. Otherwise a page is only
//               being loaded, or changes its own address: then `now` must be of the site the bar already names, so that a
//               page that is still on screen can never stand under another site's address.
inline bool bar_takes(const std::string& now, const std::string& shown, bool typed, bool committed) {
    if (typed || now.empty() || now == shown) return false;
    if (committed) return true;
    const std::string origin = origin_prefix(now);
    return !origin.empty() && origin == origin_prefix(shown);
}

}  // namespace horeyeus::mac_address
