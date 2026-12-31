// Reads RSS 2.0, RSS 1.0 and Atom, and finds the feed links of a web page. The input comes from strangers: every scan
// only moves forward, a DTD is skipped and never read (so no entity is ever defined or loaded), nesting is limited,
// and every string that comes out is valid UTF-8 on one line with a size limit. Standard library only.
#pragma once
#include "feeds_api.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace horeyeus::feeds {
namespace parse_detail {

inline constexpr std::size_t kMaxBody = 2 * 1024 * 1024;
inline constexpr std::size_t kMaxDepth = 64;
inline constexpr std::size_t kMaxEntries = 2000;  // far above what the store keeps
inline constexpr std::size_t kMaxUrl = 2048;
inline constexpr std::size_t kMaxId = 512;
inline constexpr std::size_t kMaxTitle = 300;      // characters
inline constexpr std::size_t kMaxFeedTitle = 200;  // characters
inline constexpr std::size_t kMaxText = 300;       // characters
inline constexpr std::size_t kMaxLinks = 20;

inline bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v'; }
inline bool is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool is_digit(char c) { return c >= '0' && c <= '9'; }

inline std::string lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

// ==================== characters ====================

inline void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// Length of the valid UTF-8 sequence at s[i] and its code point; 0 when the bytes there are not UTF-8.
inline std::size_t utf8_at(std::string_view s, std::size_t i, uint32_t& cp) {
    const auto c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) { cp = c; return 1; }
    std::size_t len = 0;
    uint32_t min = 0;
    if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; min = 0x80; }
    else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; min = 0x800; }
    else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; min = 0x10000; }
    else return 0;
    if (i + len > s.size()) return 0;
    for (std::size_t k = 1; k < len; ++k) {
        const auto cc = static_cast<unsigned char>(s[i + k]);
        if ((cc & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (cc & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return len;
}

// The bytes 0x80 to 0x9F of windows-1252, which pages that say "Latin-1" mean by them.
inline uint32_t from_1252(uint32_t c) {
    static constexpr uint16_t k[32] = {
        0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD,
        0x017D, 0xFFFD, 0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A,
        0x0153, 0xFFFD, 0x017E, 0x0178};
    return c >= 0x80 && c <= 0x9F ? k[c - 0x80] : c;
}

// The encoding named by an XML declaration at the start, lower-case; "" when none is named.
inline std::string declared_encoding(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size() && is_space(s[i])) ++i;
    if (s.substr(i, 5) != "<?xml") return "";
    const std::string head = lower(std::string(s.substr(i, 256)));
    const std::size_t end = head.find("?>");
    std::size_t p = head.find("encoding");
    if (p == std::string::npos || (end != std::string::npos && p > end)) return "";
    p += 8;
    while (p < head.size() && (is_space(head[p]) || head[p] == '=')) ++p;
    if (p >= head.size() || (head[p] != '"' && head[p] != '\'')) return "";
    const std::size_t q = head.find(head[p], p + 1);
    return q == std::string::npos ? "" : head.substr(p + 1, q - p - 1);
}

// The body as valid UTF-8. Latin-1 is converted when the file says so; in all other cases bytes that are not UTF-8
// become U+FFFD. UTF-16 is not supported and gives "".
inline std::string to_utf8(const std::string& body) {
    std::string_view s(body);
    if (s.substr(0, 2) == "\xFF\xFE" || s.substr(0, 2) == "\xFE\xFF") return "";
    bool latin = false;
    if (s.substr(0, 3) == "\xEF\xBB\xBF") s.remove_prefix(3);
    else {
        const std::string enc = declared_encoding(s);
        latin = enc == "iso-8859-1" || enc == "latin1" || enc == "latin-1" || enc == "windows-1252" || enc == "cp1252" ||
                enc == "us-ascii";
    }
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { out.push_back(s[i]); ++i; continue; }
        if (latin) { append_utf8(out, from_1252(c)); ++i; continue; }
        uint32_t cp = 0;
        const std::size_t len = utf8_at(s, i, cp);
        if (len == 0) { append_utf8(out, 0xFFFD); ++i; continue; }
        out.append(s.substr(i, len));
        i += len;
    }
    return out;
}

// The code point of a named or numeric character reference (without & and ;), or 0 when it is not one we know. Only
// these fixed names exist: what a DTD declares is never looked at.
inline uint32_t reference(std::string_view name) {
    if (name.empty()) return 0;
    if (name[0] == '#') {
        const bool hex = name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
        std::size_t i = hex ? 2 : 1;
        if (i >= name.size()) return 0;
        uint32_t cp = 0;
        for (; i < name.size(); ++i) {
            const char c = name[i];
            uint32_t d;
            if (is_digit(c)) d = static_cast<uint32_t>(c - '0');
            else if (hex && c >= 'a' && c <= 'f') d = static_cast<uint32_t>(c - 'a' + 10);
            else if (hex && c >= 'A' && c <= 'F') d = static_cast<uint32_t>(c - 'A' + 10);
            else return 0;
            cp = cp * (hex ? 16 : 10) + d;
            if (cp > 0x10FFFF) return 0xFFFD;
        }
        if (cp == 0 || (cp >= 0xD800 && cp <= 0xDFFF)) return 0xFFFD;
        return from_1252(cp);
    }
    static constexpr std::string_view latin[96] = {
        "nbsp", "iexcl", "cent", "pound", "curren", "yen", "brvbar", "sect", "uml", "copy", "ordf", "laquo", "not",
        "shy", "reg", "macr", "deg", "plusmn", "sup2", "sup3", "acute", "micro", "para", "middot", "cedil", "sup1",
        "ordm", "raquo", "frac14", "frac12", "frac34", "iquest", "Agrave", "Aacute", "Acirc", "Atilde", "Auml", "Aring",
        "AElig", "Ccedil", "Egrave", "Eacute", "Ecirc", "Euml", "Igrave", "Iacute", "Icirc", "Iuml", "ETH", "Ntilde",
        "Ograve", "Oacute", "Ocirc", "Otilde", "Ouml", "times", "Oslash", "Ugrave", "Uacute", "Ucirc", "Uuml", "Yacute",
        "THORN", "szlig", "agrave", "aacute", "acirc", "atilde", "auml", "aring", "aelig", "ccedil", "egrave", "eacute",
        "ecirc", "euml", "igrave", "iacute", "icirc", "iuml", "eth", "ntilde", "ograve", "oacute", "ocirc", "otilde",
        "ouml", "divide", "oslash", "ugrave", "uacute", "ucirc", "uuml", "yacute", "thorn", "yuml"};
    static constexpr std::pair<std::string_view, uint32_t> other[] = {
        {"amp", '&'},       {"lt", '<'},        {"gt", '>'},        {"quot", '"'},      {"apos", '\''},
        {"ndash", 0x2013},  {"mdash", 0x2014},  {"lsquo", 0x2018},  {"rsquo", 0x2019},  {"sbquo", 0x201A},
        {"ldquo", 0x201C},  {"rdquo", 0x201D},  {"bdquo", 0x201E},  {"bull", 0x2022},   {"hellip", 0x2026},
        {"euro", 0x20AC},   {"trade", 0x2122},  {"larr", 0x2190},   {"rarr", 0x2192},   {"OElig", 0x152},
        {"oelig", 0x153},   {"Scaron", 0x160},  {"scaron", 0x161},  {"prime", 0x2032}};
    for (const auto& [n, cp] : other) if (n == name) return cp;
    for (std::size_t i = 0; i < 96; ++i) if (latin[i] == name) return static_cast<uint32_t>(160 + i);
    return 0;
}

// Appends s with its character references decoded once; anything else that starts with & stays as written.
inline void decode_into(std::string& out, std::string_view s) {
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            std::size_t semi = i + 1;
            while (semi < s.size() && semi - i <= 12 && s[semi] != ';' && s[semi] != '&') ++semi;
            if (semi < s.size() && s[semi] == ';') {
                const uint32_t cp = reference(s.substr(i + 1, semi - i - 1));
                if (cp != 0) { append_utf8(out, cp); i = semi; continue; }
            }
        }
        out.push_back(s[i]);
    }
}

inline std::string decode(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    decode_into(out, s);
    return out;
}

// One line: runs of spaces and control characters become one space, none at either end. More than `max` characters
// are cut there and marked with an ellipsis.
inline std::string one_line(std::string_view s, std::size_t max) {
    std::string out;
    std::size_t chars = 0;
    bool gap = false;
    for (std::size_t i = 0; i < s.size();) {
        uint32_t cp = 0;
        std::size_t len = utf8_at(s, i, cp);
        if (len == 0) { len = 1; cp = 0xFFFD; }
        i += len;
        if (cp <= 0x20 || (cp >= 0x7F && cp <= 0xA0) || cp == 0x2028 || cp == 0x2029) {
            gap = !out.empty();
            continue;
        }
        if (turns_text(cp)) continue;  // a title never turns the text around it
        if (chars + (gap ? 2 : 1) > max) { out += "\xE2\x80\xA6"; return out; }
        if (gap) { out.push_back(' '); ++chars; gap = false; }
        append_utf8(out, cp);
        ++chars;
    }
    return out;
}

// ==================== addresses ====================

// Path, query or fragment with everything that may not stand in an address percent-encoded.
inline std::string encode_part(std::string_view s) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size());
    for (char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c <= 0x20 || c >= 0x7F || std::string_view("\"<>\\^`{|}").find(ch) != std::string_view::npos) {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        } else out.push_back(ch);
    }
    return out;
}

inline std::string remove_dots(std::string_view path) {  // path starts with '/'
    std::vector<std::string_view> parts;
    bool slash = false;
    for (std::size_t i = 1; i <= path.size();) {
        std::size_t e = path.find('/', i);
        const bool last = e == std::string_view::npos;
        if (last) e = path.size();
        const std::string_view seg = path.substr(i, e - i);
        if (seg == "..") { if (!parts.empty()) parts.pop_back(); slash = last; }
        else if (seg == ".") slash = last;
        else { parts.push_back(seg); slash = false; }
        if (last) break;
        i = e + 1;
    }
    std::string out;
    for (const auto& p : parts) { out.push_back('/'); out.append(p); }
    if (out.empty() || slash) out.push_back('/');
    return out;
}

inline std::size_t scheme_length(std::string_view s) {  // 0 when s does not start with "name:"
    if (s.empty() || !is_alpha(s[0])) return 0;
    for (std::size_t i = 1; i < s.size(); ++i) {
        if (s[i] == ':') return i;
        if (!is_alpha(s[i]) && !is_digit(s[i]) && s[i] != '+' && s[i] != '-' && s[i] != '.') return 0;
    }
    return 0;
}

// A host and port that every program reads the same way: no user name, backslash, percent sign or space.
inline bool authority_ok(std::string_view a) {
    for (char c : a)
        if (static_cast<unsigned char>(c) <= 0x20 || std::string_view("@\\%\"<>^`{|}").find(c) != std::string_view::npos)
            return false;
    std::size_t port = std::string_view::npos;
    if (!a.empty() && a[0] == '[') {
        const std::size_t close = a.find(']');
        if (close == std::string_view::npos || close < 2) return false;
        if (close + 1 < a.size()) {
            if (a[close + 1] != ':') return false;
            port = close + 2;
        }
    } else {
        const std::size_t colon = a.find(':');
        if (colon == 0 || a.empty()) return false;
        if (colon != std::string_view::npos) port = colon + 1;
    }
    if (port == std::string_view::npos) return true;
    if (a.size() - port > 5) return false;
    unsigned n = 0;
    for (std::size_t i = port; i < a.size(); ++i) {
        if (!is_digit(a[i])) return false;
        n = n * 10 + static_cast<unsigned>(a[i] - '0');
    }
    return n <= 65535;
}

// `ref` as an absolute http or https address, relative to `base`; "" for every other scheme and for broken input.
inline std::string resolve(const std::string& base, std::string_view ref) {
    while (!ref.empty() && static_cast<unsigned char>(ref.front()) <= 0x20) ref.remove_prefix(1);
    while (!ref.empty() && static_cast<unsigned char>(ref.back()) <= 0x20) ref.remove_suffix(1);
    if (ref.empty() || ref.size() > kMaxUrl) return "";
    std::string r;  // browsers drop tabs and line breaks inside an address, so "java\nscript:" is a scheme
    for (char c : ref) if (c != '\t' && c != '\r' && c != '\n') r.push_back(c);

    std::string abs;
    if (scheme_length(r) != 0) abs = r;
    else {
        const std::size_t n = scheme_length(base);
        if (n == 0 || base.compare(n, 3, "://") != 0) return "";
        const std::size_t auth_end = std::min(base.find_first_of("/?#", n + 3), base.size());
        const std::string origin = base.substr(0, auth_end);
        const std::size_t path_end = std::min(base.find_first_of("?#", auth_end), base.size());
        std::string path = base.substr(auth_end, path_end - auth_end);
        if (path.empty()) path = "/";
        const std::size_t query_end = std::min(base.find('#', path_end), base.size());
        if (r.compare(0, 2, "//") == 0) abs = base.substr(0, n + 1) + r;
        else if (r[0] == '/') abs = origin + r;
        else if (r[0] == '?') abs = origin + path + r;
        else if (r[0] == '#') abs = origin + path + base.substr(path_end, query_end - path_end) + r;
        else abs = origin + path.substr(0, path.rfind('/') + 1) + r;
    }

    const std::size_t n = scheme_length(abs);
    const std::string scheme = lower(abs.substr(0, n));
    if ((scheme != "http" && scheme != "https") || abs.compare(n, 3, "://") != 0) return "";
    std::string_view rest = std::string_view(abs).substr(n + 3);
    const std::size_t auth_end = std::min(rest.find_first_of("/?#"), rest.size());
    const std::string_view authority = rest.substr(0, auth_end);
    if (!authority_ok(authority)) return "";
    rest.remove_prefix(auth_end);
    const std::size_t hash = std::min(rest.find('#'), rest.size());
    const std::size_t query = std::min(rest.substr(0, hash).find('?'), hash);
    const std::string_view path = rest.substr(0, query);
    std::string out = scheme + "://" + std::string(authority);
    out += encode_part(path.empty() ? std::string("/") : remove_dots(path));
    out += encode_part(rest.substr(query, hash - query));
    if (hash < rest.size()) out += "#" + encode_part(rest.substr(hash + 1));
    return out.size() > kMaxUrl ? "" : out;
}

// ==================== markup ====================

struct Token {
    enum Kind { Text, CData, Open, Close, End, Broken };
    Kind kind = End;
    std::string_view text;  // Text and CData: the characters; every kind: nothing else
    std::string name;       // Open and Close
    std::vector<std::pair<std::string, std::string_view>> attrs;  // Open: name, value as written
    bool empty = false;     // Open: <x/>

    std::string_view attr(std::string_view n) const {
        for (const auto& a : attrs) if (a.first == n) return a.second;
        return {};
    }
};

// Splits XML (or, with `html`, a web page) into tokens. The position only moves forward; comments, declarations and
// the whole DTD are passed over. Broken: the input ends inside a construct.
class Reader {
public:
    Reader(std::string_view s, bool html) : s_(s), html_(html) {}

    std::size_t pos() const { return pos_; }
    std::size_t start() const { return start_; }  // of the last token
    void rewind(std::size_t to) { pos_ = to; }
    std::string_view slice(std::size_t from, std::size_t to) const { return s_.substr(from, to - from); }

    // Past the end tag of an element whose content is not markup (script, style); to the end when there is none.
    void skip_raw(const std::string& name) {
        const std::string want = lower(name);
        for (std::size_t i = s_.find("</", pos_); i != std::string_view::npos; i = s_.find("</", i + 2)) {
            if (lower(std::string(s_.substr(i + 2, want.size()))) != want) continue;
            const std::size_t gt = s_.find('>', i + 2);
            pos_ = gt == std::string_view::npos ? s_.size() : gt + 1;
            return;
        }
        pos_ = s_.size();
    }

    Token next() {
        Token t;
        const std::size_t n = s_.size();
        while (pos_ < n) {
            start_ = pos_;
            if (s_[pos_] != '<') {
                pos_ = std::min(s_.find('<', pos_), n);
                t.kind = Token::Text;
                t.text = s_.substr(start_, pos_ - start_);
                return t;
            }
            const char c = pos_ + 1 < n ? s_[pos_ + 1] : '\0';
            if (s_.compare(pos_, 4, "<!--") == 0) {
                if (!pass("-->", pos_ + (html_ ? 2 : 4))) return broken(t);
                continue;
            }
            if (s_.compare(pos_, 9, "<![CDATA[") == 0) {
                const std::size_t end = s_.find("]]>", pos_ + 9);
                if (end == std::string_view::npos) return broken(t);
                t.kind = Token::CData;
                t.text = s_.substr(pos_ + 9, end - pos_ - 9);
                pos_ = end + 3;
                return t;
            }
            if (c == '!') {
                if (!(html_ ? pass(">", pos_ + 2) : pass_declaration())) return broken(t);
                continue;
            }
            if (c == '?') {
                if (!pass(html_ ? ">" : "?>", pos_ + 2)) return broken(t);
                continue;
            }
            if (c == '/') return close_tag(t);
            if (name_start(c)) return open_tag(t);
            ++pos_;  // a lone "<" is text
            t.kind = Token::Text;
            t.text = s_.substr(start_, 1);
            return t;
        }
        start_ = n;
        t.kind = Token::End;
        return t;
    }

private:
    static bool name_start(char c) {
        return is_alpha(c) || c == '_' || c == ':' || static_cast<unsigned char>(c) >= 0x80;
    }
    static bool name_end(char c) { return is_space(c) || c == '/' || c == '>' || c == '<' || c == '='; }

    Token& broken(Token& t) {
        pos_ = s_.size();
        t.kind = Token::Broken;
        return t;
    }
    bool pass(std::string_view end, std::size_t from) {
        const std::size_t at = s_.find(end, from);
        if (at == std::string_view::npos) return false;
        pos_ = at + end.size();
        return true;
    }
    // <!DOCTYPE ...> with its [internal subset], which may hold quoted ">" and comments.
    bool pass_declaration() {
        int brackets = 0;
        for (std::size_t i = pos_ + 2; i < s_.size(); ++i) {
            const char c = s_[i];
            if (c == '"' || c == '\'') {
                i = s_.find(c, i + 1);
                if (i == std::string_view::npos) return false;
            } else if (s_.compare(i, 4, "<!--") == 0) {
                i = s_.find("-->", i + 4);
                if (i == std::string_view::npos) return false;
                i += 2;
            } else if (c == '[') ++brackets;
            else if (c == ']') { if (brackets > 0) --brackets; }
            else if (c == '>' && brackets == 0) { pos_ = i + 1; return true; }
        }
        return false;
    }
    std::string read_name() {
        const std::size_t from = pos_;
        while (pos_ < s_.size() && !name_end(s_[pos_])) ++pos_;
        const std::string name(s_.substr(from, std::min<std::size_t>(pos_ - from, 64)));
        return html_ ? lower(name) : name;
    }
    void skip_space() { while (pos_ < s_.size() && is_space(s_[pos_])) ++pos_; }

    Token& close_tag(Token& t) {
        pos_ += 2;
        t.name = read_name();
        while (pos_ < s_.size() && s_[pos_] != '>' && s_[pos_] != '<') ++pos_;
        if (pos_ >= s_.size()) return broken(t);
        if (s_[pos_] == '>') ++pos_;
        t.kind = Token::Close;
        return t;
    }
    Token& open_tag(Token& t) {
        ++pos_;
        t.name = read_name();
        t.kind = Token::Open;
        for (;;) {
            skip_space();
            if (pos_ >= s_.size()) return broken(t);
            const char c = s_[pos_];
            if (c == '>') { ++pos_; return t; }
            if (c == '<') return t;  // the ">" is missing
            if (c == '/') {
                ++pos_;
                if (pos_ < s_.size() && s_[pos_] == '>') { ++pos_; t.empty = true; return t; }
                continue;
            }
            const std::string name = read_name();
            if (name.empty()) { ++pos_; continue; }
            skip_space();
            std::string_view value;
            if (pos_ < s_.size() && s_[pos_] == '=') {
                ++pos_;
                skip_space();
                if (pos_ < s_.size() && (s_[pos_] == '"' || s_[pos_] == '\'')) {
                    const std::size_t end = s_.find(s_[pos_], pos_ + 1);
                    if (end == std::string_view::npos) return broken(t);
                    value = s_.substr(pos_ + 1, end - pos_ - 1);
                    pos_ = end + 1;
                } else {
                    const std::size_t from = pos_;
                    while (pos_ < s_.size() && !is_space(s_[pos_]) && s_[pos_] != '>' && s_[pos_] != '<') ++pos_;
                    value = s_.substr(from, pos_ - from);
                }
            }
            if (t.attrs.size() < 32) t.attrs.emplace_back(name, value);
        }
    }

    std::string_view s_;
    bool html_;
    std::size_t pos_ = 0, start_ = 0;
};

inline bool is_block(const std::string& name) {
    static constexpr std::string_view k[] = {"address", "article", "aside", "blockquote", "br", "caption", "dd", "div",
                                             "dl", "dt", "figcaption", "figure", "footer", "h1", "h2", "h3", "h4", "h5",
                                             "h6", "header", "hr", "li", "nav", "ol", "p", "pre", "section", "table",
                                             "td", "th", "tr", "ul"};
    const std::string low = lower(name);
    for (auto n : k) if (low == n) return true;
    return false;
}

inline bool is_code(const std::string& name) {  // elements whose content is never shown
    const std::string low = lower(name);
    return low == "script" || low == "style";
}

// HTML as plain text: tags and comments removed, scripts and style sheets with them, references decoded.
inline std::string html_to_text(std::string_view html) {
    Reader r(html, true);
    std::string out;
    for (;;) {
        const Token t = r.next();
        if (t.kind == Token::End || t.kind == Token::Broken) return out;
        if (t.kind == Token::Text) decode_into(out, t.text);
        else if (t.kind == Token::CData) out.append(t.text);
        else {
            if (is_block(t.name)) out.push_back(' ');
            if (t.kind == Token::Open && !t.empty && is_code(t.name)) r.skip_raw(t.name);
        }
    }
}

// The content of the element `open`, up to its end tag. With `keep_tags` the elements inside stay as written (the
// content is HTML); without, only their text stays. An end tag named in `ends` closes the element when its own is
// missing. false: the input ends inside it. `decode_cdata`: references in a CDATA part are decoded too.
inline bool content(Reader& r, const Token& open, bool keep_tags, const std::vector<std::string>& ends,
                    std::string& out, bool decode_cdata = false) {
    out.clear();
    if (open.empty) return true;
    std::size_t nested = 0;
    for (;;) {
        const Token t = r.next();
        switch (t.kind) {
            case Token::End:
            case Token::Broken: return false;
            case Token::Text: decode_into(out, t.text); continue;
            case Token::CData:
                if (decode_cdata) decode_into(out, t.text);
                else out.append(t.text);
                continue;
            case Token::Close:
                if (t.name == open.name) {
                    if (nested == 0) return true;
                    --nested;
                } else if (std::find(ends.begin(), ends.end(), t.name) != ends.end()) {
                    r.rewind(r.start());
                    return true;
                }
                break;
            case Token::Open:
                if (t.name == open.name && !t.empty) ++nested;
                break;
        }
        if (keep_tags) out.append(r.slice(r.start(), r.pos()));
        else {
            if (is_block(t.name)) out.push_back(' ');
            if (t.kind == Token::Open && !t.empty && is_code(t.name)) r.skip_raw(t.name);
        }
    }
}

// ==================== dates ====================

inline int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const int era = y / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<int64_t>(era) * 146097 + doe - 719468;
}

// Seconds since 1970 (UTC), or 0 when a field is out of range.
inline int64_t unix_time(int y, int mon, int day, int h, int min, int sec, int offset_min) {
    static constexpr int days[12] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (y < 1970 || y > 9999 || mon < 1 || mon > 12 || day < 1 || day > days[mon - 1]) return 0;
    if (mon == 2 && day == 29 && (y % 4 != 0 || (y % 100 == 0 && y % 400 != 0))) return 0;
    if (h < 0 || h > 23 || min < 0 || min > 59 || sec < 0 || sec > 60) return 0;
    const int64_t t = days_from_civil(y, mon, day) * 86400 + h * 3600 + min * 60 + sec - offset_min * 60;
    return t > 0 ? t : 0;
}

// Reads at most `max` digits at s[i]; -1 when there are fewer than `min`.
inline int number(std::string_view s, std::size_t& i, int min, int max) {
    int v = 0, n = 0;
    while (n < max && i < s.size() && is_digit(s[i])) { v = v * 10 + (s[i] - '0'); ++i; ++n; }
    return n < min ? -1 : v;
}

inline bool take(std::string_view s, std::size_t& i, char c) {
    if (i >= s.size() || s[i] != c) return false;
    ++i;
    return true;
}

// Minutes east of UTC for "Z", "GMT", "+0200", "+02:00" or a US zone name; 0 for anything else.
inline int zone_offset(std::string_view z) {
    if (z.empty()) return 0;
    if (z[0] == '+' || z[0] == '-') {
        std::size_t i = 1;
        const int h = number(z, i, 2, 2);
        take(z, i, ':');
        const int m = number(z, i, 2, 2);
        if (h < 0 || h > 23 || m > 59) return 0;
        const int v = h * 60 + (m < 0 ? 0 : m);
        return z[0] == '-' ? -v : v;
    }
    static constexpr std::pair<std::string_view, int> k[] = {{"est", -300}, {"edt", -240}, {"cst", -360},
                                                             {"cdt", -300}, {"mst", -420}, {"mdt", -360},
                                                             {"pst", -480}, {"pdt", -420}, {"cet", 60}, {"cest", 120}};
    const std::string low = lower(std::string(z.substr(0, 4)));
    for (const auto& [name, v] : k) if (low == name) return v;
    return 0;
}

// RFC 3339 ("2003-12-13T18:30:02+01:00", the date alone too) or RFC 822 ("Sat, 13 Dec 2003 18:30:02 GMT").
inline int64_t parse_date(std::string_view in) {
    while (!in.empty() && is_space(in.front())) in.remove_prefix(1);
    while (!in.empty() && is_space(in.back())) in.remove_suffix(1);
    if (in.size() < 8 || in.size() > 64) return 0;
    std::size_t i = 0;
    int h = 0, min = 0, sec = 0;
    if (in.size() >= 10 && in[4] == '-') {
        const int y = number(in, i, 4, 4);
        if (!take(in, i, '-')) return 0;
        const int mon = number(in, i, 2, 2);
        if (!take(in, i, '-')) return 0;
        const int day = number(in, i, 2, 2);
        if (i < in.size()) {
            if (!take(in, i, 'T') && !take(in, i, 't') && !take(in, i, ' ')) return 0;
            h = number(in, i, 2, 2);
            if (!take(in, i, ':')) return 0;
            min = number(in, i, 2, 2);
            if (take(in, i, ':')) sec = number(in, i, 2, 2);
            if (take(in, i, '.')) while (i < in.size() && is_digit(in[i])) ++i;
            while (i < in.size() && in[i] == ' ') ++i;
        }
        return unix_time(y, mon, day, h, min, sec, zone_offset(in.substr(i)));
    }
    if (const std::size_t comma = in.find(','); comma != std::string_view::npos) i = comma + 1;
    else while (i < in.size() && (is_alpha(in[i]) || in[i] == ' ')) ++i;
    const auto gap = [&] { while (i < in.size() && (in[i] == ' ' || in[i] == '-')) ++i; };
    gap();
    const int day = number(in, i, 1, 2);
    gap();
    static constexpr std::string_view months = "janfebmaraprmayjunjulaugsepoctnovdec";
    const std::string name = lower(std::string(in.substr(std::min(i, in.size()), 3)));
    const std::size_t at = name.size() == 3 ? months.find(name) : std::string_view::npos;
    if (at == std::string_view::npos || at % 3 != 0) return 0;
    while (i < in.size() && is_alpha(in[i])) ++i;
    gap();
    const std::size_t year_at = i;
    int y = number(in, i, 2, 4);
    if (y >= 0 && i - year_at == 2) y += y < 70 ? 2000 : 1900;
    while (i < in.size() && in[i] == ' ') ++i;
    if (i < in.size()) {
        h = number(in, i, 1, 2);
        if (!take(in, i, ':')) return 0;
        min = number(in, i, 2, 2);
        if (take(in, i, ':')) sec = number(in, i, 2, 2);
        while (i < in.size() && in[i] == ' ') ++i;
    }
    return unix_time(y, static_cast<int>(at / 3) + 1, day, h, min, sec, zone_offset(in.substr(std::min(i, in.size()))));
}

// ==================== feeds ====================

inline std::string hash_of(std::string_view s) {  // FNV-1a, for ids only
    uint64_t h = 1469598103934665603ULL;
    for (char c : s) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
    static constexpr char hex[] = "0123456789abcdef";
    std::string out = "h:";
    for (int i = 60; i >= 0; i -= 4) out.push_back(hex[(h >> i) & 15]);
    return out;
}

// What one item or entry gave so far.
struct Draft {
    std::string id, title, link, guid_link, summary, full;
    int link_rank = 0;
    int64_t time = 0, updated = 0;

    void finish(Parsed& out, std::unordered_set<std::string>& seen) {
        if (out.entries.size() >= kMaxEntries) return;
        Entry e;
        e.title = one_line(title, kMaxTitle);
        e.text = one_line(summary, kMaxText);
        if (e.text.empty()) e.text = one_line(full, kMaxText);
        e.link = link.empty() ? guid_link : link;
        e.time = time != 0 ? time : updated;
        if (e.title.empty()) e.title = e.text.empty() ? e.link : one_line(e.text, 80);
        if (e.title.empty()) return;
        e.id = one_line(id, std::string::npos);
        if (e.id.size() > kMaxId) e.id = hash_of(e.id);
        if (e.id.empty()) e.id = e.link.empty() || e.link.size() > kMaxId ? hash_of(e.link + "\n" + e.title + "\n" + e.text)
                                                                          : e.link;
        // Two different articles under one id each get their own; the same entry written twice appears once.
        const std::string both = hash_of(e.id + "\n" + e.title + "\n" + e.text);
        if (!seen.insert("=" + both).second) return;
        if (!seen.insert(e.id).second) e.id = both;
        out.entries.push_back(std::move(e));
    }
};

enum class Format { Rss, Rdf, Atom };

struct Level { std::string name, base; };

inline std::string level_base(const std::string& parent, const Token& t) {
    const std::string_view own = t.attr("xml:base");
    if (own.empty()) return parent;
    const std::string r = resolve(parent, decode(own));
    return r.empty() ? parent : r;
}

// An Atom <link>: how good it is as the address of the article (0: not at all).
inline int link_rank(const Token& t) {
    const std::string rel = lower(decode(t.attr("rel")));
    if (!rel.empty() && rel != "alternate" && rel != "http://www.iana.org/assignments/relation/alternate") return 0;
    const std::string type = lower(decode(t.attr("type")));
    return type.empty() || type.find("html") != std::string::npos ? 2 : 1;
}

// false: the input ends inside the element.
inline bool atom_field(Reader& r, const Token& t, const std::string& local, const std::string& base,
                       const std::vector<std::string>& ends, Draft* d, Parsed& out, int& site_rank) {
    if (local == "link") {
        const int rank = link_rank(t);
        const std::string url = rank > 0 ? resolve(base, decode(t.attr("href"))) : "";
        int& best = d ? d->link_rank : site_rank;
        if (!url.empty() && rank > best) {
            best = rank;
            (d ? d->link : out.site) = url;
        }
        std::string ignored;
        return content(r, t, false, ends, ignored);
    }
    const std::string type = lower(decode(t.attr("type")));
    const bool html = type == "html" || type == "text/html";
    std::string value;
    if (!content(r, t, html, ends, value)) return false;
    if (html) value = html_to_text(value);
    if (!d) {
        if (local == "title") out.title = one_line(value, kMaxFeedTitle);
        return true;
    }
    const bool readable = type.empty() || html || type == "text" || type == "xhtml" || type.compare(0, 5, "text/") == 0;
    if (local == "title") d->title = value;
    else if (local == "id") d->id = value;
    else if (local == "summary") d->summary = value;
    else if (local == "content") { if (readable) d->full = value; }
    else if (local == "published") d->time = parse_date(value);
    else if (local == "updated") d->updated = parse_date(value);
    return true;
}

inline bool rss_field(Reader& r, const Token& t, const std::string& base, const std::vector<std::string>& ends,
                      Draft* d, Parsed& out) {
    const bool html = t.name == "description" || t.name == "content:encoded";
    std::string value;
    // Every text is decoded once. The XML does it, except in a CDATA part of a title, which is done here.
    if (!content(r, t, html, ends, value, t.name == "title")) return false;
    if (html) value = html_to_text(value);
    if (!d) {
        if (t.name == "title") out.title = one_line(value, kMaxFeedTitle);
        else if (t.name == "link") out.site = resolve(base, value);
        return true;
    }
    if (t.name == "title") d->title = value;
    else if (t.name == "link") d->link = resolve(base, value);
    else if (t.name == "description") d->summary = value;
    else if (t.name == "content:encoded") d->full = value;
    else if (t.name == "pubDate") d->time = parse_date(value);
    else if (t.name == "dc:date") d->updated = parse_date(value);
    else if (t.name == "guid") {
        d->id = value;
        if (lower(decode(t.attr("isPermaLink"))) != "false") {
            const std::string one = one_line(value, kMaxUrl);
            if (lower(one.substr(0, 4)) == "http") d->guid_link = resolve(base, one);
        }
    }
    return true;
}

inline bool wanted(Format f, bool in_entry, const std::string& name) {
    if (name == "title" || name == "link") return true;
    if (!in_entry) return false;
    if (f == Format::Atom)
        return name == "id" || name == "summary" || name == "content" || name == "published" || name == "updated";
    return name == "description" || name == "content:encoded" || name == "pubDate" || name == "dc:date" || name == "guid";
}

inline Parsed parse_utf8(std::string_view text, const std::string& base_url) {
    Reader r(text, false);
    Parsed out;
    std::vector<Level> open;
    std::unordered_set<std::string> seen;
    Draft draft;
    std::size_t draft_level = 0;  // the depth of the open item or entry, 0: none
    Format format = Format::Rss;
    std::string prefix;  // of an Atom document ("" or "atom:")
    std::string entry_name = "item";
    std::vector<std::string> ends;  // end tags that close a field which lacks its own
    bool channel = false;
    int site_rank = 0;

    for (;;) {
        Token t = r.next();
        if (t.kind == Token::End || t.kind == Token::Broken) return {};  // cut off: the root was never closed
        if (t.kind == Token::Text || t.kind == Token::CData) continue;
        if (t.kind == Token::Close) {
            std::size_t i = open.size();
            while (i > 0 && open[i - 1].name != t.name) --i;
            if (i == 0) continue;  // an end tag without a start
            if (draft_level != 0 && i <= draft_level) {
                draft.finish(out, seen);
                draft_level = 0;
            }
            open.resize(i - 1);
            if (open.empty()) break;
            continue;
        }
        if (open.empty()) {
            const std::size_t colon = t.name.find(':');
            const std::string local = colon == std::string::npos ? t.name : t.name.substr(colon + 1);
            if (t.name == "rss") format = Format::Rss;
            else if (local == "RDF") format = Format::Rdf;
            else if (local == "feed") {
                format = Format::Atom;
                prefix = t.name.substr(0, t.name.size() - local.size());
                entry_name = prefix + "entry";
            } else return {};
            if (t.empty) return {};
            open.push_back({t.name, level_base(base_url, t)});
            ends = {t.name, entry_name, "channel"};
            continue;
        }
        if (t.name == entry_name) {
            if (draft_level != 0) {  // the item before this one was never closed
                draft.finish(out, seen);
                open.resize(draft_level - 1);
                draft_level = 0;
            }
            if (t.empty) continue;
            if (open.size() >= kMaxDepth) return {};
            draft = Draft{};
            if (format == Format::Rdf) draft.id = decode(t.attr("rdf:about"));
            open.push_back({t.name, level_base(open.back().base, t)});
            draft_level = open.size();
            continue;
        }
        const bool in_entry = draft_level != 0 && open.size() == draft_level;
        const bool in_meta = draft_level == 0 &&
                             (format == Format::Atom ? open.size() == 1 : open.back().name == "channel");
        if (in_entry || in_meta) {
            Draft* d = in_entry ? &draft : nullptr;
            if (format == Format::Atom) {
                if (t.name.compare(0, prefix.size(), prefix) == 0) {
                    const std::string local = t.name.substr(prefix.size());
                    if (wanted(format, in_entry, local)) {
                        if (!atom_field(r, t, local, level_base(open.back().base, t), ends, d, out, site_rank)) return {};
                        continue;
                    }
                }
            } else if (wanted(format, in_entry, t.name)) {
                if (!rss_field(r, t, level_base(open.back().base, t), ends, d, out)) return {};
                continue;
            }
        }
        if (t.name == "channel") channel = true;
        if (t.empty) continue;
        if (open.size() >= kMaxDepth) return {};
        open.push_back({t.name, level_base(open.back().base, t)});
    }
    if (format == Format::Rdf && !channel && out.entries.empty()) return {};  // some other RDF document
    out.ok = true;
    return out;
}

}  // namespace parse_detail

// ok is true only for a whole RSS or Atom document: a cut-off, too large or too deeply nested one gives nothing.
inline Parsed parse(const std::string& body, const std::string& base_url) {
    using namespace parse_detail;
    if (body.size() > kMaxBody) return {};
    return parse_utf8(to_utf8(body), base_url);
}

// The addresses of <link rel="alternate" type="application/rss+xml|atom+xml"> in a web page, in page order.
inline std::vector<std::string> find_feed_links(const std::string& html, const std::string& base_url) {
    using namespace parse_detail;
    std::vector<std::string> out;
    if (html.size() > kMaxBody) return out;
    const std::string text = to_utf8(html);
    Reader r(text, true);
    std::string base = base_url;
    bool base_seen = false;
    while (out.size() < kMaxLinks) {
        const Token t = r.next();
        if (t.kind == Token::End || t.kind == Token::Broken) break;
        if (t.kind != Token::Open) continue;
        if (!t.empty && (is_code(t.name) || t.name == "textarea" || t.name == "title")) {
            r.skip_raw(t.name);
        } else if (t.name == "base" && !base_seen && !t.attr("href").empty()) {
            base_seen = true;
            const std::string b = resolve(base_url, decode(t.attr("href")));
            if (!b.empty()) base = b;
        } else if (t.name == "link") {
            std::string type = lower(decode(t.attr("type")));
            type = one_line(std::string_view(type).substr(0, type.find(';')), 64);
            if (type != "application/rss+xml" && type != "application/atom+xml" && type != "application/rdf+xml") continue;
            const std::string rel = " " + one_line(lower(decode(t.attr("rel"))), 200) + " ";
            if (rel.find(" alternate ") == std::string::npos) continue;
            std::string url = resolve(base, decode(t.attr("href")));
            url = url.substr(0, url.find('#'));
            if (!url.empty() && std::find(out.begin(), out.end(), url) == out.end()) out.push_back(url);
        }
    }
    return out;
}

}  // namespace horeyeus::feeds
