#pragma once
// Two rules of the macOS window: where the divider of split screen stands, and what the reader's script answered.
// Pure logic, no system headers, so the unit tests run it on every system.

#include <algorithm>
#include <cmath>
#include <string>

namespace horeyeus::mac_view {

// Neither half of split screen is narrower than this; in a window without room for two of them both get half.
inline constexpr double kLeastHalf = 240;

// Width of the left half of `total` points with a divider between the halves. `share` is the part of the room the left
// half was given (0.5: equal halves). Anything that is no share counts as 0.5.
inline double split_left_width(double total, double divider, double share) {
    const double room = std::max(0.0, total - std::max(0.0, divider));
    if (!(share > 0.0 && share < 1.0)) share = 0.5;
    const double least = std::min(kLeastHalf, std::floor(room / 2));
    return std::clamp(std::floor(room * share), least, std::max(least, room - least));
}

// The share a divider at `left` points stands for.
inline double split_share(double left, double total, double divider) {
    const double room = total - std::max(0.0, divider);
    return room > 0 ? std::clamp(left / room, 0.0, 1.0) : 0.5;
}

// The answer of reader_extract_js (content_scripts.hpp): true when the reader opened, "closed" when it was open and
// closed again, false when the page has no article.
enum class Reader { Opened, Closed, NoArticle };
inline Reader reader_answer(const std::string& answer) {
    if (answer == "true") return Reader::Opened;
    if (answer == "closed") return Reader::Closed;
    return Reader::NoArticle;
}

}  // namespace horeyeus::mac_view
