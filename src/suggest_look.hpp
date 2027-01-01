// How a row of the address bar's list reads: title and address, the typed words in bold, and the search engines
// offered under the list. Pure C++, no GTK. Titles and addresses come from websites and are untrusted.
#pragma once

#include "suggest_look_api.hpp"

#include "navigation.hpp"
#include "search_keywords.hpp"
#include "suggest_scope.hpp"
#include "text_util.hpp"
#include "ui_tabs.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace horeyeus::suggest_look {
namespace detail {

inline constexpr size_t kTitleChars = 300;
inline constexpr size_t kAddressChars = 2048;
inline constexpr size_t kEngines = 5;
inline constexpr size_t kEngineNameChars = 20;
inline constexpr size_t kTypedBytes = 512;

// One line of valid UTF-8 without control and direction characters, at most `max_chars` characters.
inline std::string clean(const std::string& s, size_t max_chars) {
    std::string t;
    t.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s.compare(i, 2, "\xD8\x9C") == 0) { ++i; continue; }  // Arabic letter mark
        if (s.compare(i, 3, "\xE2\x80\xA8") == 0 || s.compare(i, 3, "\xE2\x80\xA9") == 0) {  // line, paragraph break
            t += ' ';
            i += 2;
            continue;
        }
        t += s[i];
    }
    return uitabs::plain_line(t, max_chars);
}

inline bool starts_with_nocase(const std::string& s, size_t at, const char* prefix) {
    for (size_t i = 0; prefix[i]; ++i)
        if (at + i >= s.size() || search_keywords_detail::lower(s[at + i]) != prefix[i]) return false;
    return true;
}

// The address as it stands in a row: without "https://", a user name and "www."; "http://" stays. Other
// addresses are left whole.
inline std::string shown_address(const std::string& url) {
    const bool https = starts_with_nocase(url, 0, "https://");
    if (!https && !starts_with_nocase(url, 0, "http://")) return url;
    const size_t start = https ? 8 : 7;
    size_t end = url.find_first_of("/?#\\", start);
    if (end == std::string::npos) end = url.size();
    std::string host = url.substr(start, end - start);
    const size_t at = host.rfind('@');
    if (at != std::string::npos) host.erase(0, at + 1);
    // "www.com" is the name of a website itself: the "www." goes only when a dotted name is left.
    if (starts_with_nocase(host, 0, "www.") && host.find('.', 4) != std::string::npos) host.erase(0, 4);
    return (https ? std::string() : url.substr(0, start)) + host + url.substr(end);
}

// Lower case of one code point: Latin, Greek and Cyrillic. Accents stay.
inline std::uint32_t fold(std::uint32_t c) {
    if (c < 0x80) return c >= 'A' && c <= 'Z' ? c + 32 : c;
    if (c >= 0xC0 && c <= 0xDE) return c == 0xD7 ? c : c + 32;
    if (c == 0x130) return 'i';
    if (c == 0x178) return 0xFF;
    if (c == 0x1E9E) return 0xDF;
    const bool even = (c & 1) == 0;
    if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return even ? c + 1 : c;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return even ? c : c + 1;
    if (c == 0x386) return 0x3AC;
    if (c >= 0x388 && c <= 0x38A) return c + 37;
    if (c == 0x38C) return 0x3CC;
    if (c == 0x38E || c == 0x38F) return c + 63;
    if (c >= 0x391 && c <= 0x3AB && c != 0x3A2) return c + 32;
    if (c == 0x3C2) return 0x3C3;  // final sigma
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF)) return even ? c + 1 : c;
    return c;
}

// The folded code points of valid UTF-8, and in `starts` the byte at which each one begins.
inline std::u32string folded(const std::string& s, std::vector<size_t>* starts = nullptr) {
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
        const size_t n = uitabs::detail::utf8_len_at(s, i);
        if (n == 0) { ++i; continue; }
        std::uint32_t cp = static_cast<unsigned char>(s[i]);
        if (n > 1) cp &= 0x7Fu >> n;
        for (size_t k = 1; k < n; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        if (starts) starts->push_back(i);
        out += static_cast<char32_t>(fold(cp));
        i += n;
    }
    return out;
}

// An address (also a typed "?w"), which Enter opens and no search engine should get.
inline bool is_address(const std::string& t, const UserConfig& cfg) {
    if (t.find_first_of(" \t\r\n\f\v") == std::string::npos) {
        if (t.find("://") != std::string::npos) return true;
        for (const char* scheme : {"http:", "https:", "perow:", "prowseir:", "horeyeus:", "file:", "about:", "go:",
                                   "goudp:", "data:", "javascript:", "view-source:", "mailto:"})
            if (starts_with_nocase(t, 0, scheme)) return true;
    }
    return normalize_browser_input(t, cfg) != cfg.search_url_for(url_encode(t));
}

}  // namespace detail

// Pages and bookmarks have two parts, every other row its one text in `title`. Without a title only `address`
// is filled. The tooltip is the full address.
inline Text text(const Suggestion& row, const std::string& known_title) {
    Text out;
    if (row.kind != SuggestKind::Page && row.kind != SuggestKind::Bookmark) {
        out.title = detail::clean(row.label, detail::kTitleChars);
        return out;
    }
    out.tooltip = detail::clean(row.value, detail::kAddressChars);
    out.address = detail::shown_address(out.tooltip);
    // A row without a title has its address as the label, cut short for a very long one.
    const bool untitled = row.label.empty() || row.label == row.value ||
                          row.label == suggest_scope::detail::clipped(row.value, 300) ||
                          row.label == suggest_scope::detail::clipped(row.value, 512);
    const std::string title = detail::clean(untitled ? known_title : row.label, detail::kTitleChars);
    if (title != out.tooltip && title != out.address) out.title = title;
    return out;
}

// A long title in a narrow row is cut, not dropped: it goes only when not even this many of its characters fit.
inline constexpr int kLeastTitleChars = 6;

// How many characters wide a title stands that asks for `full` pixels and gets `left` beside the address's host;
// `char_width` is that of its font. 0: the row shows the address alone.
inline int title_chars(int full, int left, double char_width) {
    if (full <= left) return static_cast<int>(std::ceil(full / char_width));
    const int fit = left > 0 ? static_cast<int>(left / char_width) : 0;
    return fit >= kLeastTitleChars ? fit : 0;
}

// Pango markup of `plain`: everything escaped, every typed word in <b>, in any case. Words that overlap or
// touch give one <b>.
inline std::string markup(const std::string& plain, const std::string& typed) {
    const std::string line = detail::clean(plain, detail::kAddressChars);
    std::vector<size_t> starts;
    const std::u32string hay = detail::folded(line, &starts);
    std::vector<bool> bold(hay.size(), false);
    const std::u32string words = detail::folded(detail::clean(typed.substr(0, detail::kTypedBytes), detail::kTypedBytes));
    for (size_t from = 0; from < words.size();) {
        size_t to = words.find(U' ', from);
        if (to == std::u32string::npos) to = words.size();
        const std::u32string word = words.substr(from, to - from);
        from = to + 1;
        if (word.empty()) continue;
        for (size_t at = hay.find(word); at != std::u32string::npos; at = hay.find(word, at + 1))
            for (size_t k = 0; k < word.size(); ++k) bold[at + k] = true;
    }
    std::string out;
    bool open = false;
    for (size_t i = 0; i < hay.size(); ++i) {
        if (bold[i] != open) {
            open = bold[i];
            out += open ? "<b>" : "</b>";
        }
        const size_t end = i + 1 < starts.size() ? starts[i + 1] : line.size();
        out += escape_html(line.substr(starts[i], end - starts[i]));
    }
    if (open) out += "</b>";
    return out;
}

// The buttons of "Search with": the first search keywords of the user, each with the value that searches for the
// typed text there. None for an empty text, an address, a scope or a typed keyword.
inline std::vector<Engine> engines(const UserConfig& cfg, const std::string& typed) {
    std::vector<Engine> out;
    const std::string t = trim_space(typed);
    if (t.empty() || suggest_scope::recognise(typed, cfg.search_keywords) || detail::is_address(t, cfg)) return out;
    const std::vector<SearchKeyword> list = parse_keywords(cfg.search_keywords);
    if (expand_keyword(list, t)) return out;
    for (const SearchKeyword& kw : list) {
        const std::string value = kw.key + " " + t;
        if (!expand_keyword(list, value)) continue;  // a button must do what it says
        std::string name = detail::clean(kw.name.empty() ? kw.key : kw.name, detail::kTitleChars);
        std::vector<size_t> starts;
        detail::folded(name, &starts);
        if (starts.size() > detail::kEngineNameChars)
            name = trim_space(name.substr(0, starts[detail::kEngineNameChars])) + "\xE2\x80\xA6";
        out.push_back({name, value});
        if (out.size() == detail::kEngines) break;
    }
    return out;
}

}  // namespace horeyeus::suggest_look
