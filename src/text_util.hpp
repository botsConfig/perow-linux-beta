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

}  // namespace horeyeus
