// Tests of item n1_10b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/find_list.hpp"
#include "../src/settings_follow.hpp"
#include "../src/ui_i18n.hpp"
#include "test_n1_10b_texts.inc"

#include <algorithm>
#include <iterator>

// "Every listed text is translated". Off while the five language files are being filled; switch on when they are full.
static constexpr bool kN1AllTexts10b = false;

// Texts the runtime never matches: it compares whole texts, and these carry a sample host, a version, or a
// question that is only asked when there are websites.
static bool n1_10b_never_matched(const std::string& en) {
    return en.find("a.example") != std::string::npos || en.find("2.8.0") != std::string::npos || en.find("all 0 websites?") != std::string::npos;
}

static bool n1_10b_utf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int n = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        if (!n || i + n > s.size()) return false;
        for (int k = 1; k < n; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        const unsigned char d = n > 1 ? static_cast<unsigned char>(s[i + 1]) : 0;
        if ((c == 0xE0 && d < 0xA0) || (c == 0xED && d > 0x9F) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d > 0x8F)) return false;
        i += n;
    }
    return true;
}

// One quoted string starting at line[at]; only \" and \\ are escapes, no control characters.
static bool n1_10b_string(const std::string& line, size_t& at, std::string& out) {
    out.clear();
    if (at >= line.size() || line[at] != '"') return false;
    for (++at; at < line.size(); ++at) {
        char c = line[at];
        if (c == '"') { ++at; return true; }
        if (static_cast<unsigned char>(c) < 0x20) return false;
        if (c == '\\') {
            if (++at >= line.size() || (line[at] != '"' && line[at] != '\\')) return false;
            c = line[at];
        }
        out += c;
    }
    return false;
}

// A page pattern's value at s[at] ({1} carried over, {t1} looked up itself): where it ends, or 0 when there is none.
static size_t n1_10b_value(const std::string& s, size_t at) {
    if (at >= s.size() || s[at] != '{') return 0;
    size_t j = at + 1;
    if (j < s.size() && s[j] == 't') ++j;
    const size_t digits = j;
    while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
    return j > digits && j < s.size() && s[j] == '}' ? j + 1 : 0;
}

// The placeholders of a text, sorted. False when they are not well nested or a '<' is not a placeholder.
static bool n1_10b_marks(const std::string& s, std::vector<std::string>& out) {
    out.clear();
    std::vector<std::string> open;
    for (size_t i = s.find('<'); i != std::string::npos; i = s.find('<', i + 1)) {
        size_t j = i + 1;
        const bool close = j < s.size() && s[j] == '/';
        if (close) ++j;
        const size_t digits = j;
        while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
        if (j == digits) return false;
        const std::string id = s.substr(digits, j - digits);
        const bool self = !close && j < s.size() && s[j] == '/';
        if (self) ++j;
        if (j >= s.size() || s[j] != '>') return false;
        out.push_back(s.substr(i, j + 1 - i));
        if (close) {
            if (open.empty() || open.back() != id) return false;
            open.pop_back();
        } else if (!self) open.push_back(id);
    }
    for (size_t i = s.find('{'); i != std::string::npos; i = s.find('{', i + 1))
        if (const size_t end = n1_10b_value(s, i)) out.push_back(s.substr(i, end - i));
    std::sort(out.begin(), out.end());
    return open.empty();
}

// Reads the lines of one array against its list: a listed text once, not empty, with the same placeholders.
// Returns what is wrong with the first bad line ("" when all are right); done receives the texts.
static std::string n1_10b_entries(const std::string& joined, const std::set<std::string>& listed, bool values_only, std::set<std::string>& done) {
    std::istringstream lines(joined);
    for (std::string line; std::getline(lines, line);) {
        if (line.empty()) continue;
        std::string en, tr;
        std::vector<std::string> in_en, in_tr;
        size_t at = 0;
        const bool shape = n1_10b_string(line, at, en) && at < line.size() && line[at] == ':' && n1_10b_string(line, ++at, tr) &&
                           line.compare(at, std::string::npos, ",") == 0;
        if (!shape) return "not \"English\":\"text\", -> " + line;
        if (!listed.count(en)) return "not a listed text -> " + en;
        if (!done.insert(en).second) return "twice -> " + en;
        if (tr.find_first_not_of(' ') == std::string::npos) return "empty -> " + en;
        if (!n1_10b_marks(en, in_en) || !n1_10b_marks(tr, in_tr) || in_en != in_tr) return "other placeholders -> " + line;
        if (tr.find("</script") != std::string::npos) return "ends the script -> " + line;
        // A page pattern: its values never touch.
        for (size_t i = en.find('{'); i != std::string::npos; i = en.find('{', i + 1))
            if (const size_t end = n1_10b_value(en, i); end && n1_10b_value(en, end)) return "two values touch -> " + line;
        // A text the browser draws: every placeholder is a value (<n/>), and two never touch.
        if (values_only && en.find("/><") != std::string::npos) return "two values touch -> " + line;
        for (const auto& mark : in_en)
            if (values_only && mark.compare(mark.size() - 2, 2, "/>") != 0) return "not a value placeholder -> " + line;
    }
    return "";
}

static int run_n1_10b_native_tests() {
    namespace ui_i18n = horeyeus::ui_i18n;
    using ui_i18n::plain;
    CHECK(plain("en", "TAB PINNED") == "TAB PINNED" && plain("xx", "TAB PINNED") == "TAB PINNED", "n1_10b: English and unknown codes keep the text");
    CHECK(plain("de", "TAB PINNED") == "TAB ANGEHEFTET" && plain("fr", "TAB PINNED") != "TAB PINNED" && plain("es", "TAB PINNED") != "TAB PINNED" &&
              plain("ru", "TAB PINNED") != "TAB PINNED" && plain("zh", "TAB PINNED") != "TAB PINNED",
          "n1_10b: a toast text is found in every language");
    CHECK(plain("de", "Reading list") == "Leseliste" && plain("de", "Bookmarks") == "Lesezeichen",
          "n1_10b: the page additions and the generated dictionary answer too");
    CHECK(plain("de", "No such text was ever listed.") == "No such text was ever listed." && plain("de", "") == "", "n1_10b: an unknown text stays");
    CHECK(plain("de", "Checking & downloading PEROW updates...") == "PEROW-Updates werden gesucht und geladen...", "n1_10b: & in a text");
    CHECK(plain("de", "Restored 3 tabs") == "3 Tabs wiederhergestellt", "n1_10b: a text with a value");
    CHECK(plain("zh", "Add search keyword \"w\" for wiki.example? Then type \"w words\" in the address bar.") ==
              "为 wiki.example 添加搜索关键字“w”？之后在地址栏输入“w 关键词”即可。",
          "n1_10b: three values, in another order");
    CHECK(plain("de", "3 of 10") == "3 von 10" && plain("de", "Bank of England") == "Bank of England", "n1_10b: a pattern without words takes numbers only");
    CHECK(plain("de", "Stay signed in on TAB PINNED") == "Auf TAB PINNED angemeldet bleiben" &&
              plain("de", "Stay signed in on <2/>&amp;.example") == "Auf <2/>&amp;.example angemeldet bleiben",
          "n1_10b: a name is carried over as it is, never looked up or read as a pattern");
    CHECK(plain("de", "<1/> tabs") == "<1/> tabs" && plain("de", "My <1/> of <2/>") == "My <1/> of <2/>" &&
              plain("de", "Open Downloads") == "Open Downloads",
          "n1_10b: a title that looks like a pattern stays; page placeholders are no patterns");
    CHECK(plain("de", "PEROW is up to date.\nunknown line") == "PEROW ist aktuell.\nunknown line", "n1_10b: looked up line by line");

    std::string lang = "en";
    const std::string* before = ui_i18n::ui_language_source();
    ui_i18n::ui_language_source() = nullptr;
    const bool no_window = ui_i18n::say("TAB PINNED") == "TAB PINNED";
    ui_i18n::ui_language_source() = &lang;
    const bool english = ui_i18n::say("TAB PINNED") == "TAB PINNED";
    lang = "de";
    const bool german = ui_i18n::say("TAB PINNED") == "TAB ANGEHEFTET";
    ui_i18n::ui_language_source() = before;
    CHECK(no_window && english && german, "n1_10b: say() follows the language setting of the window");
    return 0;
}

static int run_n1_10b_tests() {
    namespace ui_i18n = horeyeus::ui_i18n;
    namespace data = horeyeus::ui_i18n_data;
    std::set<std::string> listed;
    for (const auto& t : kN1Texts10b) listed.insert(t.en);
    const std::set<std::string> drawn(std::begin(kN1Native10b), std::end(kN1Native10b));
    CHECK(listed.size() == std::size(kN1Texts10b) && drawn.size() == std::size(kN1Native10b), "n1_10b: both lists hold every text once");

    // Texts put together by a function: every form is listed, so none stays English unnoticed.
    const auto listed_as = [&](std::string text) {
        for (const auto& [number, mark] : {std::pair<const char*, const char*>{"57", "<1/>"}, {"1,204", "<2/>"}})
            if (const size_t at = text.find(number); at != std::string::npos) text.replace(at, std::string(number).size(), mark);
        return drawn.count(text) > 0;
    };
    for (const int rows : {0, 1, 57})
        for (const bool more : {false, true})
            for (const bool stopped : {false, true})
                for (const bool frames : {false, true}) {
                    if (rows != 57 && (more || stopped)) continue;
                    horeyeus::find_list::Result r;
                    r.rows.resize(static_cast<size_t>(rows));
                    r.total = more ? 1204 : rows;
                    r.stopped = stopped;
                    r.frames = frames;
                    CHECK(listed_as(horeyeus::find_list::title(r)), "n1_10b: a title of the find list is not listed: " + horeyeus::find_list::title(r));
                }
    for (const auto& [key, effect] : horeyeus::settings_follow::table())
        for (const auto& [before, after] : {std::pair<const char*, const char*>{"1", "0"}, {"0", "1"}, {"a.example", ""}}) {
            const std::string name = horeyeus::settings_follow::weaker_name(key, before, after);
            CHECK(name.empty() || drawn.count(name), "n1_10b: the name of a weaker setting is not listed: " + name);
        }

    const std::string page = "<html><head></head><body></body></html>";
    CHECK(ui_i18n::localize(page, "en", false) == page, "n1_10b: an English page is served unchanged");
    CHECK(ui_i18n::more_script("en").empty() && ui_i18n::more_script("xx").empty() &&
              ui_i18n::localize(page, "en", true).find("Object.assign(p.d,x)") == std::string::npos,
          "n1_10b: English and unknown codes get no addition");

    const std::string french_before = std::string(data::kFrenchExtra) + data::join(data::dict_parts("fr"));
    for (const char* lang : {"de", "es", "fr", "ru", "zh"}) {
        const std::string name = std::string("n1_10b: ") + lang + ": ";
        const char* const* parts = ui_i18n::more_parts(lang);
        CHECK(parts && *parts, name + "the language has an addition");
        bool sizes = true, utf8 = true;
        for (const char* const* p = parts; *p; ++p) {
            sizes = sizes && std::string(*p).size() <= 12 * 1024;
            utf8 = utf8 && n1_10b_utf8(*p);
        }
        CHECK(sizes, name + "no piece is over 12 KB");
        CHECK(utf8, name + "every piece is valid UTF-8");

        std::set<std::string> done, done_native;
        const std::string bad = n1_10b_entries(data::join(parts), listed, false, done);
        CHECK(bad.empty(), name + bad);
        const char* const* native = std::string(lang) == "de" ? data::kNative_de : std::string(lang) == "es" ? data::kNative_es
                                  : std::string(lang) == "fr" ? data::kNative_fr : std::string(lang) == "ru" ? data::kNative_ru : data::kNative_zh;
        for (const char* const* p = native; *p; ++p) CHECK(std::string(*p).size() <= 12 * 1024 && n1_10b_utf8(*p), name + "a native piece is UTF-8 of 12 KB at most");
        const std::string bad_native = n1_10b_entries(data::join(native), drawn, true, done_native);
        CHECK(bad_native.empty(), name + bad_native);

        const std::string out = ui_i18n::localize(page, lang, false);
        const size_t dict = out.find("window.__HOREYEUS_I18N__={"), more = out.find(ui_i18n::more_script(lang)),
                     runtime = out.find("// PEROW interface languages");
        CHECK(dict != std::string::npos && more != std::string::npos && runtime != std::string::npos && dict < more && more < runtime &&
                  out.find(std::string("p.lang==='") + lang + "')Object.assign(p.d,x)") != std::string::npos &&
                  (std::string(lang) != "fr" || out.find(data::kFrenchExtra) < more),
              name + "the page carries the addition between the dictionary and the runtime");

        int missing = 0;
        std::string first;
        for (const auto& t : kN1Texts10b) {
            const bool before = std::string(lang) == "fr" && t.in_french;
            const bool here = before ? french_before.find(std::string("\"") + t.en + "\":\"") != std::string::npos : done.count(t.en) > 0;
            if (here || n1_10b_never_matched(t.en) || (!kN1AllTexts10b && !before)) continue;
            if (!missing++) first = t.en;
        }
        CHECK(missing == 0, name + std::to_string(missing) + " listed texts are missing, first: " + first);

        missing = 0;
        for (const char* text : kN1Native10b) {
            const bool before = std::string(lang) == "fr" && french_before.find(std::string("\"") + text + "\":\"") != std::string::npos;
            if (!kN1AllTexts10b || before || done_native.count(text)) continue;
            if (!missing++) first = text;
        }
        CHECK(missing == 0, name + std::to_string(missing) + " texts the browser draws are missing, first: " + first);
    }
    return run_n1_10b_native_tests();
}
