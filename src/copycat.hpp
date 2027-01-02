#pragma once
// Warning on copycat websites: is the address of a page that asks for a password nearly the name of a site the user
// knows? Pure logic for all ports. The caller brings the known sites and says whether the page's site was visited on an
// earlier day; nothing here reads a file or the history, writes anything, logs or asks a service.
//
//   KnownSites known;                              // built once in the background, then only read
//   known.add(address, Source::Login);             // a web address or a bare host, in any order
//   known.add_built_in();
//   site_of(url)                                   // "" = never warned about; else the key for history and answers
//   check(url, known, used_before)                 // at most one warning; drop it when its site was answered for
//   title_text(w), line_text(w), kMixedLetters     // one sentence each, for ui_i18n::say(), then markup()

#include "did_you_mean.hpp"    // edit_distance, known_sites
#include "external_links.hpp"  // percent_decode
#include "find_seed.hpp"       // decode_utf8
#include "site_modes.hpp"      // base_domain
#include "text_util.hpp"       // escape_html, turns_text

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace horeyeus::copycat {

constexpr int kHistoryDays = 3;              // a site of the history is known from this many different days on
constexpr std::size_t kLetterRuleSigns = 6;  // shortest known name the one-letter rule speaks of
constexpr std::size_t kShownSigns = 40;      // longest name in the bar; a longer one loses its front

// In the order that counts when several known sites match.
enum class Source { Login, Bookmark, History, BuiltIn };
// Surest first: the same look, the whole name in front of another domain, one letter off.
enum class Rule { SameLook, NameInFront, OneLetter };

struct Warning {
    std::string known;  // the site the page looks like, as shown
    std::string here;   // the page, as shown: its base domain, for NameInFront the whole host
    std::string site;   // base domain of the page, ASCII: what "I know this site" keeps
    Rule rule = Rule::SameLook;
    Source source = Source::BuiltIn;
    bool used_before = false;
    bool mixed = false;  // `here` mixes alphabets in one word (the bar says so)
};

namespace detail {

// ==================== PUNYCODE (RFC 3492) ====================
inline std::uint32_t adapt(std::uint32_t delta, std::uint32_t points, bool first) {
    delta = first ? delta / 700 : delta / 2;
    delta += delta / points;
    std::uint32_t k = 0;
    for (; delta > 455; k += 36) delta /= 35;
    return k + 36 * delta / (delta + 38);
}

inline char digit(std::uint32_t d) { return static_cast<char>(d < 26 ? 'a' + d : '0' + d - 26); }

// What stands behind "xn--"; empty in `out` and false when it is not a valid label.
inline bool punycode_decode(const std::string& in, std::u32string& out) {
    out.clear();
    if (in.empty() || in.size() > 63) return false;
    const std::size_t dash = in.rfind('-');
    const std::size_t basic = dash == std::string::npos ? 0 : dash;
    for (std::size_t i = 0; i < basic; ++i) out.push_back(static_cast<unsigned char>(in[i]));
    std::uint32_t n = 128, i = 0, bias = 72;
    for (std::size_t at = basic ? basic + 1 : 0; at < in.size();) {
        const std::uint32_t old = i;
        std::uint32_t w = 1;
        for (std::uint32_t k = 36;; k += 36) {
            if (at >= in.size()) return false;
            const char c = in[at++];
            const std::uint32_t d = c >= 'a' && c <= 'z' ? static_cast<std::uint32_t>(c - 'a')
                                    : c >= '0' && c <= '9' ? static_cast<std::uint32_t>(c - '0' + 26) : 36u;
            if (d >= 36 || d > (0x7FFFFFFFu - i) / w) return false;
            i += d * w;
            const std::uint32_t t = k <= bias ? 1 : k >= bias + 26 ? 26 : k - bias;
            if (d < t) break;
            if (w > 0x7FFFFFFFu / (36 - t)) return false;
            w *= 36 - t;
        }
        const std::uint32_t points = static_cast<std::uint32_t>(out.size()) + 1;
        bias = adapt(i - old, points, old == 0);
        if (i / points > 0x10FFFFu - n) return false;
        n += i / points;
        i %= points;
        if (n >= 0xD800 && n <= 0xDFFF) return false;
        out.insert(out.begin() + i, static_cast<char32_t>(n));
        ++i;
    }
    return true;
}

// A label of at most 63 signs (so the numbers stay small) without the "xn--".
inline std::string punycode_encode(const std::u32string& in) {
    std::string out;
    for (const char32_t c : in)
        if (c < 128) out.push_back(static_cast<char>(c));
    const std::size_t basic = out.size();
    if (basic) out.push_back('-');
    std::uint32_t n = 128, delta = 0, bias = 72;
    for (std::size_t done = basic; done < in.size();) {
        std::uint32_t next = 0x10FFFF;
        for (const char32_t c : in)
            if (c >= n && c < next) next = c;
        delta += (next - n) * static_cast<std::uint32_t>(done + 1);
        n = next;
        for (const char32_t c : in) {
            if (c < n) ++delta;
            if (c != n) continue;
            std::uint32_t q = delta;
            for (std::uint32_t k = 36;; k += 36) {
                const std::uint32_t t = k <= bias ? 1 : k >= bias + 26 ? 26 : k - bias;
                if (q < t) break;
                out.push_back(digit(t + (q - t) % (36 - t)));
                q = (q - t) / (36 - t);
            }
            out.push_back(digit(q));
            bias = adapt(delta, static_cast<std::uint32_t>(done + 1), done == basic);
            delta = 0;
            ++done;
        }
        ++delta;
        ++n;
    }
    return out;
}

inline std::string utf8(const std::u32string& s) {
    std::string out;
    for (const char32_t c : s) {
        const int more = c < 0x80 ? 0 : c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
        static const unsigned char lead[] = {0, 0xC0, 0xE0, 0xF0};
        out.push_back(static_cast<char>(lead[more] | (c >> (6 * more))));
        for (int k = more - 1; k >= 0; --k) out.push_back(static_cast<char>(0x80 | ((c >> (6 * k)) & 0x3F)));
    }
    return out;
}

// ==================== HOSTS ====================
struct Host {
    std::string ascii;                   // "xn--..." labels joined by dots; empty: not a host name
    std::vector<std::u32string> labels;  // the same labels as the signs they stand for
};

// A sign that may be shown as itself; a label with any other one stays in its xn-- form.
inline bool showable(char32_t c) {
    if (c < 0x80) return std::isalnum(static_cast<int>(c)) || c == '-' || c == '_';
    return !(c <= 0xA0 || c == 0xAD || c == 0x34F || (c >= 0x2000 && c <= 0x206F) || c == 0x3000 || c == 0x3002 ||
             c == 0xFEFF || c == 0xFF0E || c == 0xFF61 || turns_text(c));
}

// `address` is a web address or a bare host. User name, port, path and a closing dot do not belong to the host.
inline Host parse_host(const std::string& address) {
    std::size_t start = 0;
    const std::size_t scheme = address.find("://");
    if (scheme != std::string::npos) {
        const std::string s = did_you_mean_detail::lower(address.substr(0, scheme));
        if (s != "http" && s != "https") return {};
        start = scheme + 3;
    }
    const std::size_t end = address.find_first_of("/?#", start);
    std::string host = address.substr(start, end == std::string::npos ? std::string::npos : end - start);
    const std::size_t at = host.rfind('@');
    if (at != std::string::npos) host.erase(0, at + 1);
    const std::size_t colon = host.find(':');
    if (colon != std::string::npos) host.erase(colon);
    if (host.size() > 1000) return {};
    host = did_you_mean_detail::lower(external_links::percent_decode(host));
    while (!host.empty() && host.back() == '.') host.pop_back();

    Host out;
    for (std::size_t from = 0; from <= host.size();) {
        std::size_t dot = host.find('.', from);
        if (dot == std::string::npos) dot = host.size();
        const std::string label = host.substr(from, dot - from);
        from = dot + 1;
        if (label.empty()) return {};
        std::u32string signs;
        bool ascii = true;
        for (std::size_t i = 0; i < label.size();) {
            std::uint32_t cp = 0;
            const std::size_t n = find_seed::decode_utf8(label, i, cp);
            if (n == 0 || (cp < 0x80 && !showable(cp))) return {};
            ascii = ascii && cp < 0x80;
            signs.push_back(cp);
            i += n;
        }
        if (signs.size() > 63) return {};
        const std::string encoded = ascii ? label : "xn--" + punycode_encode(signs);
        if (encoded.rfind("xn--", 0) == 0) {
            std::u32string decoded = signs;
            if (ascii && !punycode_decode(encoded.substr(4), decoded)) decoded.clear();
            // A real one stands for at least one sign outside ASCII.
            if (std::all_of(decoded.begin(), decoded.end(), showable) &&
                std::any_of(decoded.begin(), decoded.end(), [](char32_t c) { return c >= 0x80; })) signs = decoded;
            else signs.assign(encoded.begin(), encoded.end());
        }
        out.ascii += (out.ascii.empty() ? "" : ".") + encoded;
        out.labels.push_back(std::move(signs));
    }
    if (out.ascii.size() > 253) return {};
    return out;
}

// Never warned about, and never a site to compare with: no host name, an IP address, a name without a dot (localhost),
// a local network name or an onion name.
inline bool exempt(const Host& h) {
    if (h.labels.size() < 2) return true;
    if (h.ascii.find_first_not_of("0123456789.") == std::string::npos || is_ipv4_literal(h.ascii)) return true;
    return is_local_network_host(h.ascii) || h.labels.back() == U"onion";
}

// base_domain() of site_modes, which takes no '_'; what it returns is the end of the name it was given.
inline std::string site(const Host& h) {
    std::string plain = h.ascii;
    std::replace(plain.begin(), plain.end(), '_', 'a');
    return h.ascii.substr(h.ascii.size() - site_modes::base_domain(plain).size());
}

// ==================== LOOK AND LETTERS ====================
// Signs that look the same become one sign.
inline char32_t look_of(char32_t c) {
    static const std::pair<char32_t, char32_t> kSame[] = {
        {U'0', U'o'},      {U'1', U'l'},      {U'i', U'l'},
        // Cyrillic
        {U'\u0430', U'a'}, {U'\u0433', U'r'}, {U'\u0435', U'e'}, {U'\u043A', U'k'}, {U'\u043E', U'o'},
        {U'\u0440', U'p'}, {U'\u0441', U'c'}, {U'\u0443', U'y'}, {U'\u0445', U'x'}, {U'\u0455', U's'},
        {U'\u0456', U'l'}, {U'\u0458', U'j'}, {U'\u0475', U'v'}, {U'\u04AF', U'y'}, {U'\u04BB', U'h'},
        {U'\u04CF', U'l'}, {U'\u0501', U'd'}, {U'\u051B', U'q'}, {U'\u051D', U'w'},
        // Greek
        {U'\u03B1', U'a'}, {U'\u03B3', U'y'}, {U'\u03B9', U'l'}, {U'\u03BA', U'k'}, {U'\u03BD', U'v'},
        {U'\u03BF', U'o'}, {U'\u03C1', U'p'}, {U'\u03C5', U'u'}, {U'\u03C7', U'x'}, {U'\u03C9', U'w'},
        {U'\u03F2', U'c'}, {U'\u03F3', U'j'},
    };
    for (const auto& [from, to] : kSame)
        if (c == from) return to;
    return c;
}

// The name as the eye reads it: same-looking signs made one, then "rn" as "m" and "vv" as "w".
inline std::u32string look(const std::u32string& name) {
    std::u32string signs;
    for (const char32_t c : name) signs.push_back(look_of(c));
    std::u32string out;
    for (std::size_t i = 0; i < signs.size(); ++i) {
        const char32_t next = i + 1 < signs.size() ? signs[i + 1] : 0;
        if (signs[i] == U'r' && next == U'n') { out.push_back(U'm'); ++i; }
        else if (signs[i] == U'v' && next == U'v') { out.push_back(U'w'); ++i; }
        else out.push_back(signs[i]);
    }
    return out;
}

// One letter added, missing, swapped with its neighbour or other. The equal start and end are set aside first, so that
// most of thousands of names cost next to nothing; edit_distance() judges the two signs at most that are left.
inline bool one_letter_apart(const std::u32string& a, const std::u32string& b) {
    const std::size_t n = a.size(), m = b.size();
    if (n > m + 1 || m > n + 1) return false;
    std::size_t front = 0, back = 0;
    while (front < n && front < m && a[front] == b[front]) ++front;
    while (back < n - front && back < m - front && a[n - 1 - back] == b[m - 1 - back]) ++back;
    const std::size_t left_a = n - front - back, left_b = m - front - back;
    if (left_a > 2 || left_b > 2) return false;
    std::u32string seen;  // edit_distance() works on bytes: one for each different sign
    const auto bytes = [&seen](const std::u32string& part) {
        std::string out;
        for (const char32_t c : part) {
            std::size_t i = seen.find(c);
            if (i == std::u32string::npos) { i = seen.size(); seen.push_back(c); }
            out.push_back(static_cast<char>('a' + i));
        }
        return out;
    };
    const std::string x = bytes(a.substr(front, left_a));
    return edit_distance(x, bytes(b.substr(front, left_b)), 1) == 1;
}

// 0 for what belongs to no alphabet or to every one: digits, signs, Chinese and Japanese writing.
inline int alphabet(char32_t c) {
    const auto in = [c](char32_t from, char32_t to) { return c >= from && c <= to; };
    if (in(U'a', U'z') || (in(0xC0, 0x2AF) && c != 0xD7 && c != 0xF7) || in(0x1E00, 0x1EFF) || in(0x2C60, 0x2C7F) ||
        in(0xA720, 0xA7FF)) return 1;                                   // Latin
    if (in(0x370, 0x3FF) || in(0x1F00, 0x1FFF)) return 2;               // Greek
    if (in(0x400, 0x52F) || in(0x1C80, 0x1C8F) || in(0x2DE0, 0x2DFF) || in(0xA640, 0xA69F)) return 3;  // Cyrillic
    if (in(0x530, 0x58F)) return 4;                                     // Armenian
    if (in(0x13A0, 0x13FF) || in(0xAB70, 0xABBF)) return 5;             // Cherokee
    return 0;
}

// Two alphabets inside one word; words end at '-', '_' and between labels.
inline bool mixes(const std::vector<std::u32string>& labels, std::size_t first) {
    for (std::size_t i = first; i < labels.size(); ++i) {
        int seen = 0;
        for (const char32_t c : labels[i]) {
            if (c == U'-' || c == U'_') { seen = 0; continue; }
            const int a = alphabet(c);
            if (!a) continue;
            if (seen && seen != a) return true;
            seen = a;
        }
    }
    return false;
}

inline bool ascii_only(const std::u32string& s) {
    return std::all_of(s.begin(), s.end(), [](char32_t c) { return c < 0x80; });
}

// The labels from `first` on as the bar shows them, the front cut when too long. The xn-- form when they mix alphabets;
// with `plain` (the look-alike page) also for any letter outside ASCII, or a copy written in one other alphabet would
// read exactly like the name it copies.
inline std::string shown(const Host& h, std::size_t first, bool plain = false) {
    std::u32string s;
    bool xn = mixes(h.labels, first);
    for (std::size_t i = first; plain && !xn && i < h.labels.size(); ++i) xn = !ascii_only(h.labels[i]);
    if (xn) {
        std::size_t at = 0;
        for (std::size_t i = 0; i < first; ++i) at = h.ascii.find('.', at) + 1;
        s.assign(h.ascii.begin() + static_cast<std::ptrdiff_t>(at), h.ascii.end());
    } else {
        for (std::size_t i = first; i < h.labels.size(); ++i) {
            if (i > first) s.push_back(U'.');
            s += h.labels[i];
        }
    }
    if (s.size() > kShownSigns) s = U"\u2026" + s.substr(s.size() - (kShownSigns - 1));
    return utf8(s);
}

// "www-paypal-com" and "www.paypal.com" are written alike for the rule about a name in front.
inline std::string dotted(std::string s) {
    std::replace(s.begin(), s.end(), '-', '.');
    return s;
}

// A base domain cut into the name and what follows it.
struct Name {
    std::u32string name, ending, look;  // look: both, as the eye reads them
};

inline Name name_of(const Host& h, std::size_t first) {
    Name n;
    n.name = h.labels[first];
    for (std::size_t i = first + 1; i < h.labels.size(); ++i) n.ending += (i > first + 1 ? U"." : U"") + h.labels[i];
    n.look = look(n.name) + U"." + look(n.ending);
    return n;
}

}  // namespace detail

// The base domain of a web address or bare host, in ASCII; "" when it is never warned about. The history's "on how many
// days" and the answers "I know this site" are counted and kept by it.
inline std::string site_of(const std::string& address) {
    const detail::Host h = detail::parse_host(address);
    return detail::exempt(h) ? "" : detail::site(h);
}

// ==================== KNOWN SITES ====================
class KnownSites {
public:
    // A saved login, a bookmark or a site of the history (the caller passes only those of kHistoryDays days or more).
    void add(const std::string& address, Source source) {
        const detail::Host h = detail::parse_host(address);
        if (detail::exempt(h)) return;
        const std::string site = detail::site(h);
        const unsigned bit = 1u << static_cast<int>(source);
        const auto found = by_site_.find(site);
        if (found != by_site_.end()) {
            entries_[found->second].sources |= bit;
            return;
        }
        const std::size_t first = static_cast<std::size_t>(std::count(h.ascii.begin(), h.ascii.end() - site.size(), '.'));
        const std::size_t index = entries_.size();
        entries_.push_back({detail::name_of(h, first), {site, {h.labels.begin() + static_cast<std::ptrdiff_t>(first), h.labels.end()}}, bit});
        by_site_.emplace(site, index);
        by_look_.emplace(entries_[index].name.look, index);
        const std::string full = detail::dotted(site);
        by_full_.emplace(full, index);
        longest_full_ = (std::max)(longest_full_, full.size());
    }

    void add_built_in() {
        for (const auto& site : did_you_mean_detail::known_sites()) add(site, Source::BuiltIn);
    }

    std::size_t size() const { return entries_.size(); }

    // `site` (as site_of() writes it) is one of these: it is never warned about.
    bool knows(const std::string& site) const { return by_site_.count(site) != 0; }

private:
    struct Entry {
        detail::Name name;
        detail::Host base;  // the base domain itself
        unsigned sources;   // one bit per Source
    };
    std::vector<Entry> entries_;
    std::unordered_map<std::string, std::size_t> by_site_;
    std::unordered_multimap<std::u32string, std::size_t> by_look_;
    std::unordered_multimap<std::string, std::size_t> by_full_;
    std::size_t longest_full_ = 0;

    friend std::optional<Warning> check(const std::string& url, const KnownSites& known, bool used_before);
};

// ==================== THE CHECK ====================
// The warning for a page that shows a password field, if one is due. `used_before`: the history has the page's site
// (site_of) on a day before today. The caller shows at most one bar per page load and none for an answered site.
inline std::optional<Warning> check(const std::string& url, const KnownSites& known, bool used_before) {
    if (url.find("://") == std::string::npos) return std::nullopt;
    const detail::Host h = detail::parse_host(url);
    if (detail::exempt(h)) return std::nullopt;
    const std::string site = detail::site(h);
    if (known.by_site_.count(site)) return std::nullopt;
    const std::size_t first = static_cast<std::size_t>(std::count(h.ascii.begin(), h.ascii.end() - site.size(), '.'));
    const detail::Name page = detail::name_of(h, first);

    const KnownSites::Entry* best = nullptr;
    std::pair<Source, Rule> rank{};
    const auto offer = [&](const KnownSites::Entry& e, Rule rule) {
        int source = 0;
        while (!(e.sources & (1u << source))) ++source;
        const std::pair<Source, Rule> mine{static_cast<Source>(source), rule};
        if (best && !(mine < rank)) return;
        best = &e;
        rank = mine;
    };
    // The same name under another ending is not a copy.
    const auto other_ending_only = [&page](const detail::Name& n) {
        return n.name == page.name && detail::ascii_only(n.ending) && detail::ascii_only(page.ending);
    };

    const auto same = known.by_look_.equal_range(page.look);
    for (auto it = same.first; it != same.second; ++it)
        if (!other_ending_only(known.entries_[it->second].name)) offer(known.entries_[it->second], Rule::SameLook);

    // The full name of a saved login's or built-in site, whole words, in front of the page's own ending.
    const std::string full = detail::dotted(h.ascii);
    const std::size_t dot = site.find('.');
    const std::size_t ending_at = h.ascii.size() - (site.size() - dot - 1);
    const unsigned whose = 1u << static_cast<int>(Source::Login) | 1u << static_cast<int>(Source::BuiltIn);
    for (std::size_t from = 0; from < ending_at; from = full.find('.', from) + 1) {
        for (std::size_t to = full.find('.', from); to < ending_at && to - from <= known.longest_full_;
             to = full.find('.', to + 1)) {
            const auto found = known.by_full_.equal_range(full.substr(from, to - from));
            for (auto it = found.first; it != found.second; ++it)
                if (known.entries_[it->second].sources & whose) offer(known.entries_[it->second], Rule::NameInFront);
        }
    }

    if (!used_before) {
        for (const auto& e : known.entries_)
            if (e.name.name.size() >= kLetterRuleSigns && detail::one_letter_apart(page.name, e.name.name))
                offer(e, Rule::OneLetter);
    }

    if (!best) return std::nullopt;
    Warning w;
    w.known = detail::shown(best->base, 0);
    const std::size_t here = rank.second == Rule::NameInFront ? 0 : first;
    w.here = detail::shown(h, here, true);
    w.mixed = detail::mixes(h.labels, here);
    w.site = site;
    w.source = rank.first;
    w.rule = rank.second;
    w.used_before = used_before;
    return w;
}

// ==================== TEXTS ====================
// English sentences, each translated on its own with ui_i18n::say(); the names in them are carried over unchanged.
inline constexpr const char* kMixedLetters = "Its letters come from different alphabets.";

inline std::string title_text(const Warning& w) { return "This is not " + w.known + "."; }

inline std::string line_text(const Warning& w) {
    return "You are on " + w.here + (w.used_before ? "." : ", a site you have not used before.") +
           " Check the address before you type a password.";
}

// Pango markup of a sentence (translated or not): everything escaped, the two names monospace and 600 so that 1 and l,
// 0 and o can be told apart.
inline std::string markup(const std::string& said, const Warning& w) {
    std::string out;
    for (std::size_t from = 0;;) {
        std::size_t at = std::string::npos, length = 0;
        for (const std::string* name : {&w.known, &w.here}) {
            const std::size_t found = name->empty() ? std::string::npos : said.find(*name, from);
            if (found < at || (found == at && found != std::string::npos && name->size() > length)) {
                at = found;
                length = name->size();
            }
        }
        if (at == std::string::npos) return out + escape_html(said.substr(from));
        out += escape_html(said.substr(from, at - from)) + "<span font_family=\"monospace\" weight=\"600\">" +
               escape_html(said.substr(at, length)) + "</span>";
        from = at + length;
    }
}

}  // namespace horeyeus::copycat
