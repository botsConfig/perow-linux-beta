#pragma once
// PEROW built-in page languages (by roman a. s. arco).
// Translates only the browser's own perow:// pages from static dictionaries (ui_i18n_data.hpp,
// generated data; its generator is not in this repository). Web pages are never touched and nothing is sent anywhere.
// English is the default: with ui_language=en a page is served unchanged (settings adds a picker).
// The texts the browser draws itself (menus, tooltips, bars, messages) use the same dictionaries through plain() and say().

#include "config.hpp"
#include "keybinds.hpp"
#include "ui_i18n_data.hpp"
#include "ui_i18n_fr_extra.hpp"
#include "ui_i18n_more_de.hpp"
#include "ui_i18n_more_es.hpp"
#include "ui_i18n_more_fr.hpp"
#include "ui_i18n_more_ru.hpp"
#include "ui_i18n_more_zh.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace horeyeus::ui_i18n {

// ==================== LANGUAGE LOOKUP AND TRANSLATION ====================
inline bool is_supported(const std::string& lang) {
    return lang == "en" || lang == "fr" || lang == "de" || lang == "ru" || lang == "es" || lang == "zh";
}

// "fr" from ".../?lang=fr" or "...&lang=fr#x"; "" when absent or unsupported.
inline std::string lang_from_uri(const std::string& uri) {
    size_t q = uri.find('?');
    if (q == std::string::npos) return "";
    size_t p = uri.find("lang=", q);
    while (p != std::string::npos && uri[p - 1] != '?' && uri[p - 1] != '&') p = uri.find("lang=", p + 5);
    if (p == std::string::npos) return "";
    std::string v = uri.substr(p + 5, 2);
    return is_supported(v) ? v : "";
}

// The hand-written additions of one language (ui_i18n_more_<lang>.hpp): pieces of entry lines, ending in nullptr.
inline const char* const* more_parts(const std::string& lang) {
    if (lang == "de") return ui_i18n_data::kMore_de;
    if (lang == "es") return ui_i18n_data::kMore_es;
    if (lang == "fr") return ui_i18n_data::kMore_fr;
    if (lang == "ru") return ui_i18n_data::kMore_ru;
    if (lang == "zh") return ui_i18n_data::kMore_zh;
    return nullptr;
}

// The script that adds them to the dictionary of that language; "" for English and unknown codes.
inline std::string more_script(const std::string& lang) {
    const char* const* parts = more_parts(lang);
    if (!parts) return "";
    return "<script>(function(){var x={" + ui_i18n_data::join(parts) +
           "};var p=window.__HOREYEUS_I18N__;if(p&&p.lang==='" + lang + "')Object.assign(p.d,x);})();</script>";
}

// Wraps a built-in page. with_picker adds the language selector (settings page), which switches by
// navigating to perow://settings/?lang=<code> — handled by the scheme handler, not the bridge.
inline std::string localize(const std::string& html, const std::string& lang_in, bool with_picker) {
    const std::string lang = is_supported(lang_in) ? lang_in : "en";
    if (lang == "en" && !with_picker) return html;
    std::string inject = "<script>window.__HOREYEUS_FORCE_LANG__=\"" + lang + "\";";
    inject += with_picker ? "window.__HOREYEUS_LANG_URL__=\"perow://settings/?lang=\";"
                          : "window.__HOREYEUS_NO_LANG_PICKER__=1;";
    inject += "</script>";
    if (lang != "en") {
        const char* const* parts = ui_i18n_data::dict_parts(lang);
        if (parts) inject += "<script>" + ui_i18n_data::join(parts) + "</script>";
        if (lang == "fr") inject += ui_i18n_data::kFrenchExtra;
        inject += more_script(lang);
    }
    inject += "<script>" + ui_i18n_data::join(ui_i18n_data::kRuntimeJs) + "</script>";
    // The runtime must run while the document is still loading, so place it early in <head>.
    size_t at = html.find("<head>");
    if (at != std::string::npos) return html.substr(0, at + 6) + inject + html.substr(at + 6);
    at = html.find("<title>");
    if (at != std::string::npos) return html.substr(0, at) + inject + html.substr(at);
    return inject + html;
}

// The scripts localize() adds, without their tags, for the browser to run itself after a load where a page's own
// scripts may not run (the JavaScript blocker, on an error page that stands at a website's address). "" for English.
inline std::string page_script(const std::string& lang) {
    std::string out = localize("", lang, false);
    for (const std::string tag : {"<script>", "</script>"})
        for (size_t at = out.find(tag); at != std::string::npos; at = out.find(tag, at)) out.replace(at, tag.size(), "\n;");
    return out;
}

// ==================== TEXTS THE BROWSER DRAWS ITSELF ====================
namespace detail {

// Keys and translations are written as in the pages: &lt; and &amp; stand for < and &.
inline std::string unescaped(std::string s) {
    for (const auto& [from, to] : {std::pair<const char*, char>{"&lt;", '<'}, {"&amp;", '&'}})
        for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + 1)) s.replace(at, std::char_traits<char>::length(from), 1, to);
    return s;
}

// A text cut at its <n/> placeholders: texts[0] <ids[0]/> texts[1] ... <ids[n-1]/> texts[n].
struct Parts { std::vector<std::string> texts; std::vector<int> ids; };

inline Parts cut(const std::string& s) {
    Parts p;
    size_t from = 0;
    for (size_t at = s.find('<'); at != std::string::npos; at = s.find('<', at + 1)) {
        size_t end = at + 1;
        int id = 0;
        while (end < s.size() && end < at + 4 && s[end] >= '0' && s[end] <= '9') id = id * 10 + (s[end++] - '0');
        if (end == at + 1 || s.compare(end, 2, "/>") != 0) continue;
        p.texts.push_back(unescaped(s.substr(from, at - from)));
        p.ids.push_back(id);
        from = end + 2;
    }
    p.texts.push_back(unescaped(s.substr(from)));
    return p;
}

struct Pattern {
    Parts from, to;
    size_t weight = 0;          // length of the fixed text: the most specific pattern wins
    bool numbers_only = false;  // next to no fixed text ("<1/> of <2/>"): only numbers are taken as values
};
struct Table { std::map<std::string, std::string> exact; std::vector<Pattern> patterns; };

// One "string" of a JS object; at stands on the opening quote and ends behind the closing one.
inline bool quoted(const std::string& s, size_t& at, std::string& out) {
    out.clear();
    if (at >= s.size() || s[at] != '"') return false;
    for (++at; at < s.size(); ++at) {
        char c = s[at];
        if (c == '"') { ++at; return true; }
        if (c == '\\' && at + 1 < s.size()) {
            c = s[++at];
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
        }
        out += c;
    }
    return false;
}

// True for a page pattern's key ({1}, {t1}): only the page runtime reads those.
inline bool page_pattern(const std::string& s) {
    for (size_t at = s.find('{'); at != std::string::npos; at = s.find('{', at + 1)) {
        size_t end = at + 1;
        if (end < s.size() && s[end] == 't') ++end;
        const size_t digits = end;
        while (end < s.size() && s[end] >= '0' && s[end] <= '9') ++end;
        if (end > digits && end < s.size() && s[end] == '}') return true;
    }
    return false;
}

// Reads the "key":"value" pairs that start at js[at] into the table; a key that is already there stays.
// with_patterns: only the kNative_ arrays may hold patterns, so that a page text with <1/> never becomes one. A page
// pattern of theirs ({1}) is left out altogether.
inline void add_pairs(Table& table, const std::string& js, size_t at, bool with_patterns) {
    std::string key, value;
    while (true) {
        while (at < js.size() && (js[at] == ',' || std::isspace(static_cast<unsigned char>(js[at])))) ++at;
        if (!quoted(js, at, key) || at >= js.size() || js[at] != ':' || !quoted(js, ++at, value)) return;
        if (!with_patterns && page_pattern(key)) continue;
        if (key.find('<') == std::string::npos) {
            table.exact.emplace(unescaped(key), unescaped(value));
            continue;
        }
        if (!with_patterns) continue;
        Pattern p{cut(key), cut(value)};
        std::string fixed;
        for (const auto& t : p.from.texts) fixed += t;
        size_t letters = 0;
        for (const char c : fixed) letters += std::isalpha(static_cast<unsigned char>(c)) ? 1 : 0;
        p.weight = fixed.size();
        p.numbers_only = letters < 3;
        if (!p.from.ids.empty()) table.patterns.push_back(std::move(p));
    }
}

// True when text is the pattern with something in every placeholder; values holds it, in the order of the key.
inline bool match(const Pattern& p, const std::string& text, std::vector<std::string>& values) {
    const std::vector<std::string>& fixed = p.from.texts;
    const std::string& head = fixed.front();
    const std::string& tail = fixed.back();
    if (text.size() < p.weight + p.from.ids.size() || text.compare(0, head.size(), head) != 0 ||
        text.compare(text.size() - tail.size(), tail.size(), tail) != 0) return false;
    const size_t end = text.size() - tail.size();
    size_t at = head.size();
    values.clear();
    for (size_t i = 1; i + 1 < fixed.size(); ++i) {
        const size_t next = fixed[i].empty() ? std::string::npos : text.find(fixed[i], at + 1);
        if (next == std::string::npos || next + fixed[i].size() >= end) return false;
        values.push_back(text.substr(at, next - at));
        at = next + fixed[i].size();
    }
    if (at >= end) return false;
    values.push_back(text.substr(at, end - at));
    if (p.numbers_only)
        for (const auto& v : values)
            if (v.find_first_not_of("0123456789") != std::string::npos) return false;
    return true;
}

inline std::string line_in(const Table& table, const std::string& line) {
    if (const auto found = table.exact.find(line); found != table.exact.end()) return found->second;
    const Pattern* best = nullptr;
    std::vector<std::string> values, best_values;
    for (const auto& p : table.patterns) {
        if ((best && p.weight <= best->weight) || !match(p, line, values)) continue;
        best = &p;
        best_values = values;
    }
    if (!best) return line;
    std::string out = best->to.texts.front();
    for (size_t i = 0; i < best->to.ids.size(); ++i) {
        for (size_t k = 0; k < best->from.ids.size(); ++k)
            if (best->from.ids[k] == best->to.ids[i]) { out += best_values[k]; break; }  // as it is, never looked at again
        out += best->to.texts[i + 1];
    }
    return out;
}

// Everything one language knows, built at first use. The first source that has a key wins, as in the pages.
inline const Table& table_of(const std::string& lang) {
    static std::mutex lock;
    static std::map<std::string, Table> tables;
    const std::lock_guard<std::mutex> held(lock);
    const auto found = tables.find(lang);
    if (found != tables.end()) return found->second;
    Table& t = tables[lang];
    const char* const* native = lang == "de" ? ui_i18n_data::kNative_de : lang == "es" ? ui_i18n_data::kNative_es
                              : lang == "fr" ? ui_i18n_data::kNative_fr : lang == "ru" ? ui_i18n_data::kNative_ru
                              : ui_i18n_data::kNative_zh;
    add_pairs(t, ui_i18n_data::join(native), 0, true);
    add_pairs(t, ui_i18n_data::join(more_parts(lang)), 0, false);
    if (lang == "fr") {
        const std::string extra = ui_i18n_data::kFrenchExtra;
        const size_t at = extra.find("var x={");
        if (at != std::string::npos) add_pairs(t, extra, at + 7, false);
    }
    const std::string dict = ui_i18n_data::join(ui_i18n_data::dict_parts(lang));
    const size_t at = dict.find("\"d\":{");
    if (at != std::string::npos) add_pairs(t, dict, at + 5, false);
    return t;
}

}  // namespace detail

// A text the browser draws itself, in the given language; the same text when it is English or unknown. Lines are
// looked up one by one. Only for texts PEROW wrote: never pass a page title, address, file or bookmark name alone
// (inside a listed pattern such a name is carried over unchanged).
inline std::string plain(const std::string& lang, const std::string& text) {
    if (lang == "en" || !is_supported(lang)) return text;
    const detail::Table& table = detail::table_of(lang);
    std::string out;
    for (size_t from = 0;;) {
        const size_t nl = text.find('\n', from);
        out += detail::line_in(table, text.substr(from, nl == std::string::npos ? std::string::npos : nl - from));
        if (nl == std::string::npos) return out;
        out += '\n';
        from = nl + 1;
    }
}

// The language setting of the window, so that say() follows every later change. Unset (no window): English.
inline const std::string*& ui_language_source() {
    static const std::string* source = nullptr;
    return source;
}
inline std::string say(const std::string& text) {
    return ui_language_source() ? plain(*ui_language_source(), text) : text;
}

// ==================== KEY NAMES ====================
// Only what is shown of a shortcut follows the language: what is stored, compared, sent or parsed stays English. A
// dictionary entry "key:Home" is the name of the Home key ("Home" alone is a page); a name without one stays.
inline std::string keys_in(const std::map<std::string, std::string>& names, const std::string& shown) {
    std::string out;
    for (const std::string& part : keybinds::shown_parts(shown)) {
        const auto found = names.find("key:" + part);
        out += (out.empty() ? "" : "+") + (found == names.end() || found->second.empty() ? part : found->second);
    }
    return out;
}
// "Ctrl+Shift+PgDn" as keybinds::display() writes it, with the key names of the language. For labels only.
inline std::string plain_keys(const std::string& lang, const std::string& shown) {
    if (lang == "en" || !is_supported(lang)) return shown;
    return keys_in(detail::table_of(lang).exact, shown);
}
inline std::string say_keys(const std::string& shown) {
    return ui_language_source() ? plain_keys(*ui_language_source(), shown) : shown;
}

// ==================== INSTALLER LANGUAGE SEED ====================
// Installer hand-off (<data_root>/language.seed, e.g. "fr"), read once then deleted
inline bool consume_language_seed(UserConfig& cfg, const std::string& data_root) {
    const std::filesystem::path p = std::filesystem::path(data_root) / "language.seed";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return false;
    std::string text;
    if (std::filesystem::file_size(p, ec) <= 64 && !ec) {
        std::ifstream in(p, std::ios::binary);
        std::getline(in, text);
    }
    while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.pop_back();
    std::filesystem::remove(p, ec);
    if (text.size() >= 2) text = text.substr(0, 2);
    for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (!is_supported(text)) return false;
    cfg.ui_language = text;
    return true;
}

} // namespace horeyeus::ui_i18n
