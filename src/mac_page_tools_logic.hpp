#pragma once
// The macOS page tools, the parts without a window (by roman a. s. arco): which address a view really shows, the bytes of a
// picture a page carries in its address, and where the things that float over a page stand. Pure logic; see mac_page_tools.hpp.

#include "platform.hpp"  // base64_decode

#include <algorithm>
#include <cctype>
#include <string>

namespace horeyeus::pt_logic {

// WKWebView reports the address it is going to while a load is under way. What is stored or painted belongs to the page that
// is shown: the committed address then, and the view's own one (pushState included) when nothing is loading.
inline std::string shown_address(bool loading, const std::string& url, const std::string& committed) {
    return loading ? committed : url;
}

// "data:image/...[;base64],..." taken apart. False when it is no such address or holds nothing.
inline bool data_picture(const std::string& url, std::string& mime, std::string& bytes) {
    mime.clear();
    bytes.clear();
    const size_t comma = url.find(',');
    if (comma == std::string::npos || url.size() < 5) return false;
    std::string head = url.substr(5, comma - 5);
    for (char& c : head) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    mime = head.substr(0, head.find(';'));
    const std::string payload = url.substr(comma + 1);
    if (head.find(";base64") != std::string::npos) {
        bytes = platform::base64_decode(payload);
        return !bytes.empty();
    }
    auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (size_t i = 0; i < payload.size(); ++i) {
        if (payload[i] == '%' && i + 2 < payload.size() && hex(payload[i + 1]) >= 0 && hex(payload[i + 2]) >= 0) {
            bytes.push_back(static_cast<char>(hex(payload[i + 1]) * 16 + hex(payload[i + 2])));
            i += 2;
        } else {
            bytes.push_back(payload[i]);
        }
    }
    return !bytes.empty();
}

// Screen coordinates of macOS: y grows upwards, (x, y) is the lower left corner.
struct Box { double x = 0, y = 0, w = 0, h = 0; };

// Where the bar at the selected text stands: over the place the button was released, under it when the page has no room
// above, never outside the page. Opened with the keyboard it stands at the top of the page, in the middle.
inline Box bar_spot(const Box& page, double at_x, double at_y, double width, double height, bool keyboard) {
    constexpr double kGap = 12, kTop = 8;
    Box out{0, 0, width, height};
    const double wanted_x = keyboard ? page.x + (page.w - width) / 2 : at_x - width / 2;
    out.x = std::clamp(wanted_x, page.x, std::max(page.x, page.x + page.w - width));
    if (keyboard) {
        out.y = page.y + page.h - kTop - height;
    } else {
        out.y = at_y + kGap;
        if (out.y + height > page.y + page.h) out.y = at_y - kGap - height;
    }
    out.y = std::clamp(out.y, page.y, std::max(page.y, page.y + page.h - height));
    return out;
}

// The list of all matches: as high as its lines need, at most 40 percent of the window, never less than its two rows of
// controls and a few lines.
inline double list_height(double controls, double lines, double window) {
    return std::min(controls + lines, std::max(controls + 60, window * 2 / 5));
}

}  // namespace horeyeus::pt_logic
