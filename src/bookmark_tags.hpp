#pragma once
// Tags of bookmarks: what counts as a tag, matching, counting, combining the changes of two windows, the label of
// an address suggestion and the HTML export. Pure: no files. by roman a. s. arco
//
// The stored form (PageBookmark::tags) is lower case, separated by ",", without spaces; "" = none.

#include "bookmarks.hpp"

#include <algorithm>
#include <ctime>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::bookmark_tags {

inline constexpr size_t kMaxTags = 10;            // per bookmark
inline constexpr size_t kMaxTagChars = 30;        // characters, not bytes
inline constexpr size_t kMaxInputBytes = 4096;    // what one edit may hand over
inline constexpr size_t kMaxSuggestBytes = 512;   // suggest_entries() skips a longer title
inline constexpr size_t kMaxSuggestTagBytes = 400;

// ==================== CHARACTERS ====================
// The code point at s[i], i moved behind it. False for broken UTF-8.
inline bool next_code(const std::string& s, size_t& i, char32_t& out) {
    const unsigned char a = static_cast<unsigned char>(s[i]);
    size_t more = 0;
    char32_t c = a, least = 0;
    if (a >= 0x80) {
        if ((a & 0xE0) == 0xC0) more = 1, c = a & 0x1F, least = 0x80;
        else if ((a & 0xF0) == 0xE0) more = 2, c = a & 0x0F, least = 0x800;
        else if ((a & 0xF8) == 0xF0) more = 3, c = a & 0x07, least = 0x10000;
        else return false;
    }
    if (s.size() - i <= more) return false;
    for (size_t k = 1; k <= more; ++k) {
        const unsigned char b = static_cast<unsigned char>(s[i + k]);
        if ((b & 0xC0) != 0x80) return false;
        c = (c << 6) | (b & 0x3F);
    }
    if (c < least || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) return false;
    i += more + 1;
    out = c;
    return true;
}

inline void put_code(std::string& out, char32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

inline bool is_separator(char32_t c) {
    return c == ' ' || c == ',' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v' || c == 0xA0 ||
           (c >= 0x2000 && c <= 0x200A) || c == 0x202F || c == 0x3000;
}

// Outside ASCII these are in no tag: the punctuation, symbol, emoji, invisible and private blocks. Everything else is part
// of a word.
inline constexpr char32_t kNoTagCodes[][2] = {
    {0x80, 0xBF},       {0xD7, 0xD7},     {0xF7, 0xF7},     {0x37E, 0x37E},   {0x387, 0x387},
    {0x55A, 0x55F},     {0x589, 0x58A},   {0x5BE, 0x5BE},   {0x5C0, 0x5C0},   {0x5C3, 0x5C3},
    {0x5C6, 0x5C6},     {0x5F3, 0x5F4},   {0x600, 0x60F},   {0x61B, 0x61F},   {0x66A, 0x66D},
    {0x6D4, 0x6D4},     {0x964, 0x965},   {0x970, 0x970},   {0xE3F, 0xE3F},   {0xE4F, 0xE4F},
    {0xE5A, 0xE5B},     {0x104A, 0x104F}, {0x10FB, 0x10FB}, {0x1361, 0x1368}, {0x1680, 0x1680},
    {0x17D4, 0x17DA},   {0x180E, 0x180E}, {0x2000, 0x2BFF}, {0x2E00, 0x2E7F}, {0x2FF0, 0x3004},
    {0x3008, 0x3020},   {0x3030, 0x3030}, {0x303D, 0x303F}, {0x30A0, 0x30A0}, {0x30FB, 0x30FB},
    {0xD800, 0xF8FF},   {0xFE00, 0xFE6F}, {0xFEFF, 0xFF0F}, {0xFF1A, 0xFF20}, {0xFF3B, 0xFF3E},
    {0xFF40, 0xFF40},   {0xFF5B, 0xFF65}, {0xFFE0, 0xFFFF}, {0x1D000, 0x1D3FF}, {0x1F000, 0x1FFFF},
    {0xE0000, 0x10FFFF}};

// Letters and digits of any language (with the marks their words are written with), '-' and '_'.
inline bool is_tag_code(char32_t c) {
    if (c < 0x80)
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    if (c == 0xAA || c == 0xB5 || c == 0xBA) return true;
    for (const auto& r : kNoTagCodes)
        if (c >= r[0] && c <= r[1]) return false;
    return true;
}

// The same rule for the bookmarks page, as a JavaScript pattern for one lower-case tag.
inline std::string tag_pattern_js() {
    std::ostringstream no;
    no << std::hex;
    for (const auto& r : kNoTagCodes) no << "\\u{" << static_cast<unsigned long>(r[0]) << "}-\\u{" << static_cast<unsigned long>(r[1]) << "}";
    return "/^(?:[a-z0-9_\\-\\u{aa}\\u{b5}\\u{ba}]|[^\\u{0}-\\u{7f}" + no.str() + "])+$/u";
}

// Lower case for the scripts that have two: Latin, Greek, Cyrillic, Armenian, Georgian and the full-width forms.
inline char32_t lower_code(char32_t c) {
    const auto in = [c](char32_t a, char32_t b) { return c >= a && c <= b; };
    const bool even = (c & 1) == 0;
    if (c < 0x80) return (c >= 'A' && c <= 'Z') ? c + 32 : c;
    if (in(0xC0, 0xDE) && c != 0xD7) return c + 32;
    if (c == 0x130) return 'i';
    if (c == 0x178) return 0xFF;
    if (c == 0x1E9E) return 0xDF;
    // pairs: the capital at an even place
    if (in(0x100, 0x137) || in(0x14A, 0x177) || in(0x1DE, 0x1EF) || in(0x1F8, 0x21F) || in(0x222, 0x233) ||
        in(0x1E00, 0x1E95) || in(0x1EA0, 0x1EFF) || in(0x1A0, 0x1A5) || in(0x3D8, 0x3EF) || in(0x460, 0x481) ||
        in(0x48A, 0x4BF) || in(0x4D0, 0x52F))
        return even ? c + 1 : c;
    // pairs: the capital at an odd place
    if (in(0x139, 0x148) || in(0x179, 0x17E) || in(0x1AF, 0x1B0) || in(0x1CD, 0x1DC) || in(0x4C1, 0x4CE))
        return even ? c : c + 1;
    if (c == 0x386) return 0x3AC;
    if (in(0x388, 0x38A)) return c + 37;
    if (c == 0x38C) return 0x3CC;
    if (in(0x38E, 0x38F)) return c + 63;
    if (in(0x391, 0x3AB) && c != 0x3A2) return c + 32;
    if (in(0x400, 0x40F)) return c + 80;
    if (in(0x410, 0x42F)) return c + 32;
    if (c == 0x4C0) return 0x4CF;
    if (in(0x531, 0x556)) return c + 48;
    if (in(0x1C90, 0x1CBA) || in(0x1CBD, 0x1CBF)) return c - 0xBC0;
    if (in(0xFF21, 0xFF3A)) return c + 32;
    return c;
}

// ==================== NORMALISING ====================
// One word without separators: lower case, leading '#' dropped. False when it is no tag; "#" alone gives "".
inline bool normalize_one(const std::string& word, std::string& out) {
    size_t i = 0;
    while (i < word.size() && word[i] == '#') ++i;
    std::string t;
    size_t chars = 0;
    while (i < word.size()) {
        char32_t c = 0;
        if (!next_code(word, i, c) || !is_tag_code(c) || ++chars > kMaxTagChars) return false;
        put_code(t, lower_code(c));
    }
    out = std::move(t);
    return true;
}

// The words of a typed or stored text: what stands between spaces and commas. A broken byte stays in its word, so
// the word is refused.
inline std::vector<std::string> words_of(const std::string& text) {
    std::vector<std::string> out;
    std::string word;
    for (size_t i = 0; i < text.size();) {
        const size_t at = i;
        char32_t c = 0;
        if (!next_code(text, i, c)) {
            word += text[at];
            i = at + 1;
        } else if (!is_separator(c)) {
            word.append(text, at, i - at);
        } else if (!word.empty()) {
            out.push_back(std::move(word));
            word.clear();
        }
    }
    if (!word.empty()) out.push_back(std::move(word));
    return out;
}

inline bool contains(const std::vector<std::string>& list, const std::string& tag) {
    return std::find(list.begin(), list.end(), tag) != list.end();
}

// A stored value, split.
inline std::vector<std::string> split(const std::string& stored) { return words_of(stored); }

inline std::string join(const std::vector<std::string>& tags) {
    std::string out;
    for (const auto& t : tags) {
        if (!out.empty()) out += ',';
        out += t;
    }
    return out;
}

// For what the user or a page gives: false (out untouched) when a word is no tag or there are more than kMaxTags.
inline bool normalize(const std::string& text, std::string& out) {
    if (text.size() > kMaxInputBytes) return false;
    std::vector<std::string> tags;
    for (const auto& word : words_of(text)) {
        std::string t;
        if (!normalize_one(word, t)) return false;
        if (t.empty() || contains(tags, t)) continue;
        if (tags.size() >= kMaxTags) return false;
        tags.push_back(std::move(t));
    }
    out = join(tags);
    return true;
}

// For what a file holds: words that are no tag are dropped, the first kMaxTags stay.
inline std::string clean(const std::string& text) {
    std::vector<std::string> tags;
    for (const auto& word : words_of(text)) {
        std::string t;
        if (tags.size() >= kMaxTags) break;
        if (normalize_one(word, t) && !t.empty() && !contains(tags, t)) tags.push_back(std::move(t));
    }
    return join(tags);
}

// ==================== EDITING AND MATCHING ====================
// `given` is in stored form. False (stored untouched) when the bookmark would get more than kMaxTags.
inline bool edit(std::string& stored, const std::string& given, TagMode mode) {
    std::vector<std::string> tags = mode == TagMode::Set ? std::vector<std::string>() : split(stored);
    for (const auto& t : split(given)) {
        if (mode == TagMode::Remove) tags.erase(std::remove(tags.begin(), tags.end(), t), tags.end());
        else if (!contains(tags, t)) tags.push_back(t);
    }
    if (tags.size() > kMaxTags) return false;
    stored = join(tags);
    return true;
}

// One search word: "#dinner" finds that tag only, "din" every tag that contains it.
inline bool matches(const std::string& stored, const std::string& word) {
    std::string want;
    if (!normalize_one(word, want) || want.empty()) return false;
    const bool exact = word[0] == '#';
    for (const auto& t : split(stored))
        if (exact ? t == want : t.find(want) != std::string::npos) return true;
    return false;
}

// Every tag in use with the number of bookmarks that have it: most used first, then by name.
inline std::vector<std::pair<std::string, size_t>> count(const std::vector<PageBookmark>& list) {
    std::map<std::string, size_t> seen;
    for (const auto& b : list)
        for (const auto& t : split(b.tags)) ++seen[t];
    std::vector<std::pair<std::string, size_t>> out(seen.begin(), seen.end());
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    return out;
}

// Two windows changed the tags that were `base`: what either added is there, what either removed is gone.
inline std::string merge(const std::string& base, const std::string& mine, const std::string& theirs) {
    const std::vector<std::string> was = split(base), here = split(mine), there = split(theirs);
    std::vector<std::string> out;
    for (const auto& t : here)
        if (!contains(was, t) || contains(there, t)) out.push_back(t);
    for (const auto& t : there)
        if (!contains(was, t) && !contains(out, t)) out.push_back(t);
    if (out.size() > kMaxTags) out.resize(kMaxTags);
    return join(out);
}

// ==================== SUGGESTIONS ====================
// What an address suggestion shows and is searched in: "Pancakes #dinner #kids". Without tags the title as it is.
// A title near the limit of suggest_entries() is cut, so the tags do not push the bookmark out of the list.
inline std::string suggest_title(const PageBookmark& b) {
    if (b.tags.empty() || b.title.size() > kMaxSuggestBytes) return b.title;
    std::string tags;
    for (const auto& t : split(b.tags))
        if (tags.size() + t.size() + 2 <= kMaxSuggestTagBytes) tags += " #" + t;
    std::string title = b.title.empty() ? b.url : b.title;
    size_t keep = kMaxSuggestBytes - tags.size();
    if (title.size() > keep) {
        while (keep > 0 && (static_cast<unsigned char>(title[keep]) & 0xC0) == 0x80) --keep;
        title.resize(keep);
    }
    return title + tags;
}

// ==================== HTML EXPORT ====================
inline std::string html_text(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

// "YYYY-MM-DD HH:MM" (local time) as seconds for ADD_DATE; "" when it is no date.
inline std::string add_date(const std::string& added_at) {
    std::tm when{};
    std::istringstream in(added_at);
    in >> std::get_time(&when, "%Y-%m-%d %H:%M");
    if (in.fail()) return std::string();
    when.tm_isdst = -1;
    const std::time_t t = std::mktime(&when);
    return t > 0 ? std::to_string(static_cast<long long>(t)) : std::string();
}

// The list in the HTML form every browser can import: folders as headings, the keyword in SHORTCUTURL and the tags in
// TAGS (the attributes of Firefox).
inline std::string export_html(const std::vector<PageBookmark>& list) {
    std::vector<std::string> folders = {""};  // top level first, then by first appearance
    std::map<std::string, std::string> links;
    for (const auto& b : list) {
        if (!b.folder.empty() && !links.count(b.folder)) folders.push_back(b.folder);
        std::string& out = links[b.folder];
        out += b.folder.empty() ? "    " : "        ";
        out += "<DT><A HREF=\"" + html_text(b.url) + "\"";
        const std::string date = add_date(b.added_at);
        if (!date.empty()) out += " ADD_DATE=\"" + date + "\"";
        if (!b.keyword.empty()) out += " SHORTCUTURL=\"" + html_text(b.keyword) + "\"";
        if (!b.tags.empty()) out += " TAGS=\"" + html_text(b.tags) + "\"";
        out += ">" + html_text(b.title) + "</A>\n";
    }
    std::string out =
        "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n"
        "<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n"
        "<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks</H1>\n<DL><p>\n";
    for (const auto& f : folders) {
        if (f.empty()) out += links[f];
        else out += "    <DT><H3>" + html_text(f) + "</H3>\n    <DL><p>\n" + links[f] + "    </DL><p>\n";
    }
    out += "</DL><p>\n";
    return out;
}

}  // namespace horeyeus::bookmark_tags
