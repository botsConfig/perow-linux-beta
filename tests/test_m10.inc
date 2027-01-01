// The words of the macOS chrome (M-10): how they are put together (src/mac_texts_logic.hpp), and a scan of the macOS
// sources for texts that are drawn without going through the translated list. Included by tests/test_unit_6.cpp;
// kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/mac_texts_logic.hpp"

namespace m10_test {
namespace hm = horeyeus::mac_texts;
namespace hi = horeyeus::ui_i18n;
namespace fs = std::filesystem;

inline bool translated(const std::string& text) {
    for (const char* lang : {"de", "ru", "fr", "es", "zh"})
        if (hi::plain(lang, text) != text) return true;
    return false;
}

struct Literal {
    std::size_t open, end;  // the opening quote, and one past the closing one
    std::string text;
};
struct Source {
    std::string code;  // the source with comments and the insides of literals blanked
    std::vector<Literal> literals;
};

inline void put_utf8(std::string& out, unsigned cp) {
    if (cp < 0x80) { out += static_cast<char>(cp); return; }
    if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
    } else {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    }
    out += static_cast<char>(0x80 | (cp & 0x3F));
}
inline int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
inline Source read_source(const std::string& src) {
    Source s;
    s.code = src;
    const std::size_t n = src.size();
    auto blank = [&](std::size_t from, std::size_t to) {
        for (std::size_t i = from; i < to && i < n; ++i)
            if (s.code[i] != '\n') s.code[i] = ' ';
    };
    for (std::size_t i = 0; i < n;) {
        const char c = src[i];
        if (c == '/' && i + 1 < n && src[i + 1] == '/') {
            const std::size_t to = std::min(src.find('\n', i), n);
            blank(i, to);
            i = to;
        } else if (c == '/' && i + 1 < n && src[i + 1] == '*') {
            std::size_t to = src.find("*/", i + 2);
            to = to == std::string::npos ? n : to + 2;
            blank(i, to);
            i = to;
        } else if (c == 'R' && i + 1 < n && src[i + 1] == '"') {
            const std::size_t paren = src.find('(', i + 2);
            if (paren == std::string::npos) break;
            const std::string close = ")" + src.substr(i + 2, paren - i - 2) + "\"";
            std::size_t to = src.find(close, paren + 1);
            to = to == std::string::npos ? n : to + close.size();
            blank(i + 2, to);
            i = to;
        } else if (c == '\'') {
            if (i > 0 && std::isdigit(static_cast<unsigned char>(src[i - 1]))) { ++i; continue; }  // 1'000
            std::size_t k = i + 1;
            while (k < n && src[k] != '\'' && src[k] != '\n') k += src[k] == '\\' ? 2 : 1;
            blank(i + 1, k);
            i = k + 1;
        } else if (c == '"') {
            std::string text;
            std::size_t k = i + 1;
            while (k < n && src[k] != '"' && src[k] != '\n') {
                if (src[k] != '\\' || k + 1 >= n) { text += src[k++]; continue; }
                const char e = src[k + 1];
                k += 2;
                if (e == 'x' || e == 'u') {
                    unsigned v = 0;
                    const int most = e == 'u' ? 4 : 2;
                    for (int d = 0; d < most && k < n && hex_digit(src[k]) >= 0; ++d) v = v * 16 + hex_digit(src[k++]);
                    if (e == 'u') put_utf8(text, v);
                    else text += static_cast<char>(v);
                } else {
                    text += e == 'n' ? '\n' : e == 't' ? '\t' : e;
                }
            }
            s.literals.push_back({i, k + 1, text});
            blank(i + 1, k);
            i = k + 1;
        } else {
            ++i;
        }
    }
    return s;
}

// A text a person reads: words, not a name of a symbol, an action or an address.
inline bool reads_as_text(const std::string& t) {
    bool letters = false;
    for (std::size_t i = 0; i + 1 < t.size(); ++i)
        letters = letters || (std::isalpha(static_cast<unsigned char>(t[i])) && std::isalpha(static_cast<unsigned char>(t[i + 1])));
    if (!letters || t[0] == ':' || t.find("://") == 0 || t.rfind("perow:", 0) == 0 || t.rfind("page:", 0) == 0) return false;
    return std::isupper(static_cast<unsigned char>(t[0])) || (t.find(' ') != std::string::npos && t.find("://") == std::string::npos);
}

inline std::string trimmed_before(const std::string& code, std::size_t at) {
    std::string pre = code.substr(at > 400 ? at - 400 : 0, at > 400 ? 400 : at);
    while (!pre.empty() && (std::isspace(static_cast<unsigned char>(pre.back())) || pre.back() == '@')) pre.pop_back();
    return pre;
}
inline char next_after(const std::string& code, std::size_t at) {
    while (at < code.size() && std::isspace(static_cast<unsigned char>(code[at]))) ++at;
    return at < code.size() ? code[at] : '\0';
}
inline bool ends_with(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

// Where AppKit draws what it is given. A literal there is shown in English whatever the language.
inline bool drawn_raw(const std::string& before) {
    static const char* const kSinks[] = {
        "initWithTitle:", "addItemWithTitle:", "addButtonWithTitle:", "uttonWithTitle:", "checkboxWithTitle:",
        "abelWithString:", "setTitle:", "setStringValue:", "setToolTip:", "setAccessibilityLabel:",
        "accessibilityDescription:", "sectionHeaderWithTitle:", ".title =", ".toolTip =", ".messageText =",
        ".informativeText =", ".placeholderString =", ".message =", ".prompt =", ".accessibilityLabel =", ".stringValue =",
        ".actionButtonTitle ="};
    std::string pre = before;
    while (!pre.empty() && (pre.back() == '(' || std::isspace(static_cast<unsigned char>(pre.back())))) pre.pop_back();
    if (ends_with(pre, "[[NSMenu alloc] initWithTitle:")) return false;  // a pop-up menu's own title is never drawn
    const std::size_t cut = pre.find_last_of(";{}");
    const std::string statement = cut == std::string::npos ? pre : pre.substr(cut + 1);
    for (const char* sink : kSinks) {
        if (ends_with(pre, sink)) return true;
        const std::size_t at = statement.rfind(sink);  // ... = on ? @"A" : @"B"
        if (at == std::string::npos) continue;
        const std::string value = statement.substr(at);
        if (value.find('?') != std::string::npos && value.find("say") == std::string::npos && value.find("words") == std::string::npos) return true;
    }
    return false;
}

// The function a literal is a whole argument of, or "".
inline std::string callee(const std::string& code, const Literal& lit) {
    const std::string pre = trimmed_before(code, lit.open);
    const char next = next_after(code, lit.end);
    if (pre.empty() || std::string("(,?:").find(pre.back()) == std::string::npos) return {};
    if (std::string("),:").find(next) == std::string::npos) return {};
    int depth = 0;
    for (std::size_t i = pre.size(); i-- > 0;) {
        const char c = pre[i];
        if (c == ')') ++depth;
        else if (c == ';' || c == '{' || c == '}') return {};
        else if (c == '(') {
            if (depth-- > 0) continue;
            std::size_t end = i;
            while (end > 0 && std::isspace(static_cast<unsigned char>(pre[end - 1]))) --end;
            std::size_t from = end;
            while (from > 0 && (std::isalnum(static_cast<unsigned char>(pre[from - 1])) || pre[from - 1] == '_')) --from;
            return pre.substr(from, end - from);
        }
    }
    return {};
}

// The functions of the macOS files that word what they are given.
inline bool words_its_argument(const std::string& name) {
    static const std::set<std::string> kWording = {
        "show_toast", "toast",  "md_toast",   "hy_say",       "hy_mac_say",  "mm_say_ns", "say",  "words",
        "addPage",    "addItem", "addAction", "header",       "p1_add",      "p1_confirm", "menu", "fixed",
        "action",     "page",    "add",       "ask_bar_show"};
    return kWording.count(name) != 0;
}

// Names, the same in every language.
inline const std::set<std::string>& names() {
    static const std::set<std::string> kList = {"Tor", "PEROW AI", "PEROW"};
    return kList;
}
}  // namespace m10_test

static int run_m10_tests() {
    using namespace m10_test;
    {
        const std::string* before = hi::ui_language_source();
        std::string lang = "en";
        hi::ui_language_source() = &lang;
        CHECK(hm::keys("Ctrl+Shift+T") == "\xE2\x87\xA7\xE2\x8C\x98T", "m10: the Mac symbols of a shortcut");
        CHECK(hm::tip("Back", "Ctrl+[") == "Back (\xE2\x8C\x98[)" && hm::tip("Home", "") == "Home", "m10: words with and without a key");
        CHECK(hm::open_question("example.org") == "How should example.org open?", "m10: the question without its keys");
        for (const char* l : {"fr", "de", "ru", "es", "zh"}) {
            lang = l;
            CHECK(hm::tip("Back", "Ctrl+[") != "Back (\xE2\x8C\x98[)" && hm::tip("Back", "Ctrl+[").find("\xE2\x8C\x98[") != std::string::npos,
                  std::string("m10: the name is translated, the key stays: ") + l);
            const std::string q = hm::open_question("example.org");
            CHECK(q != "How should example.org open?" && q.find("example.org") != std::string::npos && q.find("  ") == std::string::npos,
                  std::string("m10: the question in the language, with its site: ") + l);
        }
        lang = "de";
        CHECK(hm::keys("Alt+Home") != "\xE2\x8C\xA5Home" && hm::keys("Alt+Home").rfind("\xE2\x8C\xA5", 0) == 0,
              "m10: a named key has its name in the language");
        hi::ui_language_source() = before;
    }

    {
        const Source s = read_source("x.title = on ? @\"One two\" : @\"B\"; // \"no\"\nchar q = '\"'; toast(\"Said \\xE2\\x80\\xA6\");");
        CHECK(s.literals.size() == 3 && s.literals[2].text == "Said \xE2\x80\xA6", "m10: the scan reads literals, not comments");
        CHECK(drawn_raw(trimmed_before(s.code, s.literals[0].open)) && drawn_raw(trimmed_before(s.code, s.literals[1].open)),
              "m10: both sides of a choice are seen");
        CHECK(callee(s.code, s.literals[2]) == "toast", "m10: the scan names the function");
    }

    // M-12: texts put together while the browser runs, and what a program shows line by line.
    for (const char* built : {
             "JavaScript of websites is off. Turn it on again in the menu under Privacy.",
             "Every new tab is now isolated. Turn this off in the menu under Privacy.",
             "Zoom 110% (remembered for this site)", "Filter list loaded: 12 rules", "Filter list loaded: 12 rules, 3 not supported",
             "INSTALL EXTENSION: Notes (v1.2)", "create a passkey for example.org", "sign in to example.org with a passkey",
             "Deleted the data of example.org", "Deleted the data of example.org (4 cookies). Reload the page to start fresh.",
             "7 trackers seen, 3 cookies", "How should example.org open?", "Yes: apply to all sites",
             "Page did not load: Connection timed out"}) {
        for (const char* l : {"fr", "de", "ru", "es", "zh"})
            CHECK(hi::plain(l, built) != built, std::string("m10: a built text stays English in ") + l + ": " + built);
    }
    CHECK(hi::plain("de", "Filter list loaded: 12 rules, 3 not supported") == "Filterliste geladen: 12 Regeln, 3 nicht unterst\xC3\xBCtzt",
          "m10: the longer pattern wins");

    const fs::path src = fs::path(__FILE__).parent_path().parent_path() / "src";
    std::error_code ec;
    if (!fs::exists(src / "browser_ui_macos.mm", ec)) return 0;  // built outside the checkout
    std::vector<fs::path> files = {src / "browser_ui_macos.mm"};
    for (const auto& entry : fs::directory_iterator(src, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("mac_", 0) == 0 || name.rfind("port_mac_part", 0) == 0) files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    // launcher_ui_macos.mm is a program of its own without a language setting and stays English.
    std::string raw, untranslated, all;
    std::size_t worded = 0;
    for (const auto& file : files) {
        std::ifstream in(file, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        all += text;
        const Source s = read_source(text);
        for (const Literal& lit : s.literals) {
            if (!reads_as_text(lit.text)) continue;
            const std::string where = file.filename().string() + ":" +
                                      std::to_string(1 + std::count(text.begin(), text.begin() + lit.open, '\n')) + " \"" + lit.text + "\"; ";
            if (drawn_raw(trimmed_before(s.code, lit.open))) {
                if (lit.text != "PEROW" && lit.text != "Aa") raw += where;  // the name, a symbol
                continue;
            }
            if (!words_its_argument(callee(s.code, lit))) continue;
            ++worded;
            if (!translated(lit.text) && !names().count(lit.text)) untranslated += where;
        }
    }
    CHECK(raw.empty(), "m10: a text is drawn without say (use hy_say / hy_mac_say): " + raw);
    CHECK(untranslated.empty(), "m10: not in the translated list (ui_i18n_more_<lang>.hpp): " + untranslated);
    CHECK(worded > 250, "m10: the scan finds the worded texts (" + std::to_string(worded) + ")");
    // The three places most texts pass through.
    for (const char* mark : {"NSString* ns = hy_mac_say(msg);", "title = hy_say(title);", "(as_is ? title : hy_say(title))",
                             "g_toast_btn.title = title.length ? hy_say(title)"})
        CHECK(all.find(mark) != std::string::npos, std::string("m10: still worded: ") + mark);
    return 0;
}
