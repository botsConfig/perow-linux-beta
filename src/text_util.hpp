// Small text helpers shared by all ports: HTML escaping and whitespace trimming. Standard library only.
#pragma once

#include <cstddef>
#include <string>

namespace horeyeus {

// & < > " ' as character references, so the text can be put into HTML text or a quoted attribute. Every other byte
// (UTF-8, control characters, NUL) is kept as it is.
inline std::string escape_html(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

// Without leading and trailing space, tab, CR, LF, form feed and vertical tab. The set is fixed: it does not follow
// the locale as std::isspace does.
inline std::string trim_space(const std::string& s) {
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v'; };
    std::size_t b = 0, e = s.size();
    while (b < e && space(s[b])) ++b;
    while (e > b && space(s[e - 1])) --e;
    return s.substr(b, e - b);
}

// The characters that turn the reading direction around or break a line: U+061C, U+200E, U+200F, U+2028 to U+202E and
// U+2066 to U+2069.
inline bool turns_text(unsigned long c) {
    return c == 0x061C || c == 0x200E || c == 0x200F || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069);
}

// For a name that is shown: without those and without control characters (C0, DEL, C1). Every other byte stays.
inline std::string without_turning(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (const char ch : s) {
        out.push_back(ch);
        const std::size_t n = out.size();
        const auto last = [&out, n](std::size_t back) { return static_cast<unsigned char>(out[n - back]); };
        const unsigned char c = last(1);
        std::size_t drop = 0;
        if (c < 0x20 || c == 0x7F) drop = 1;
        else if (n >= 2 && ((last(2) == 0xC2 && c >= 0x80 && c <= 0x9F) || (last(2) == 0xD8 && c == 0x9C))) drop = 2;
        else if (n >= 3 && last(3) == 0xE2 &&
                 ((last(2) == 0x80 && (c == 0x8E || c == 0x8F || (c >= 0xA8 && c <= 0xAE))) ||
                  (last(2) == 0x81 && c >= 0xA6 && c <= 0xA9))) drop = 3;
        out.resize(n - drop);
    }
    return out;
}

}  // namespace horeyeus
