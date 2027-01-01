// Tests of fix 15 of 2.9.0 (findings of tester D, two leftovers of fix 07). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/highlights_api.hpp"
#include "../src/tabs_page.hpp"

#include <cstring>
#include <memory>
#include <regex>

static bool f15_has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

// D-D1: a button of the privacy check-up, and a control further down that a line reads, both show the new state at once.
static int f15_checkup() {
    namespace pc = horeyeus::privacy_checkup;
    horeyeus::UserConfig cfg;
    for (const char* msg : {"cfg_strict_trk:1", "cfg_cleantrack:1"}) {
        pc::CheckItem it;
        it.message = msg;
        const std::string js = pc::detail::button_action(it);
        CHECK(f15_has(js, "chkKeep();post('" + it.message + "');setTimeout(()=>location.reload(),150)"),
              std::string("fix15-1: the card button loads Settings again after ") + msg);
    }
    bool all = true;
    for (const auto& it : pc::items(cfg))
        if (!it.message.empty()) all = all && f15_has(pc::detail::button_action(it), "location.reload()");
    CHECK(all, "fix15-1: every card button loads the page again");
#if defined(__linux__)
    const std::string card = pc::card_html(cfg);
    for (const char* sel : {"[data-post=cfg_https_only]", "[data-post=cfg_strict_trk]", "[data-post=cfg_cleantrack]", "[data-post=cfg_adblock]",
                            "[data-post=cfg_clear_cookies_exit]", "[data-post=cfg_websug]", "[data-post=cfg_restore_tabs]",
                            "[data-post=cfg_debuglogs]", "#cfg-block-popups"})
        CHECK(f15_has(card, sel), std::string("fix15-1: a change of this control rebuilds the card: ") + sel);
    CHECK(f15_has(card, "b.previousElementSibling.id==='cfg-filter-list'"), "fix15-1: saving the list file rebuilds the card");
#endif
    return 0;
}

// D-D5: a text that names a shortcut says the key the keymap has, and none without one.
static int f15_keys() {
    using horeyeus::keybinds::Keymap;
    Keymap keys;
    CHECK(horeyeus::first_keys(keys, "downloads") == "Ctrl+J" && horeyeus::with_keys("Downloads", "Ctrl+J") == "Downloads (Ctrl+J)" &&
              horeyeus::with_keys("Downloads", "") == "Downloads",
          "fix15-3: the key stands in a bracket, and there is none without a key");
    keys.remove("palette", "ctrl+k");
    keys.remove("palette", "ctrl+shift+a");
    keys.add("reopen_tab", "ctrl+alt+u");
    keys.remove("reopen_tab", "ctrl+shift+t");
    std::string tips;
    for (const auto& t : horeyeus::home_tips(false, keys)) tips += t + "\n";
    CHECK(!f15_has(tips, "Quick find") && f15_has(tips, "Ctrl+Alt+U</kbd> reopens the tab") && !f15_has(tips, "Ctrl+Shift+T") &&
              horeyeus::home_tips(false, keys).size() == horeyeus::home_tips(false, Keymap{}).size() - 1,
          "fix15-3: the tips name the keys of now, and a tip without a key is left out");

    // The pages read the keymap file.
    const std::string root = horeyeus::UserConfig::data_root_dir();
    const fs::path file = Keymap::path(root), kept = fs::path(file.string() + ".f15");
    std::error_code ec;
    fs::create_directories(root, ec);
    fs::remove(kept, ec);
    fs::rename(file, kept, ec);
    const auto write = [&](const char* text) { std::ofstream(file, std::ios::binary | std::ios::trunc) << text; };
    write("downloads=ctrl+shift+l\nbookmark=ctrl+alt+b\nsplit=\nbookmarks_bar=\ndevtools=f8\nhighlight=alt+h\n");
    const std::string dl = horeyeus::downloads_empty_text(), bm = horeyeus::build_bookmarks_page_html(std::vector<horeyeus::BookmarkPageRow>{}, horeyeus::UserConfig{}),
                      row = horeyeus::settings_keys_text("See saved files and progress", "downloads"),
                      split = horeyeus::settings_keys_text("View two tabs side by side", "split"),
                      bar = horeyeus::settings_bookmarks_bar_text(), tools = horeyeus::settings_inspector_text();
    write("downloads=\nbookmark=\ndevtools=\nhighlight=\n");
    const std::string no_dl = horeyeus::downloads_empty_text(), no_bm = horeyeus::build_bookmarks_page_html(std::vector<horeyeus::BookmarkPageRow>{}, horeyeus::UserConfig{}),
                      no_tools = horeyeus::settings_inspector_text();
    const std::string hl = horeyeus::highlights::page_html(horeyeus::UserConfig{}, {}, "", true);
    fs::remove(file, ec);
    fs::rename(kept, file, ec);
    CHECK(f15_has(dl, "appear here (" + horeyeus::shortcut_text("Ctrl+Shift+L") + ").") && (horeyeus::kShortcutsUseMacKeys || f15_has(dl, "data-keys=\"Ctrl+Shift+L\"")), "fix15-3: the empty downloads page: " + dl);
    CHECK(f15_has(bm, "Press " + horeyeus::shortcut_text("Ctrl+Alt+B") + " or click the star") &&
              (horeyeus::kShortcutsUseMacKeys || f15_has(bm, "data-keys=\"Ctrl+Alt+B\"")), "fix15-3: the empty bookmarks page");
    CHECK(f15_has(row, "progress (" + horeyeus::shortcut_text("Ctrl+Shift+L") + ")") && split == "View two tabs side by side" &&
              bar == "Show your bookmarks in a row under the toolbar.",
          "fix15-3: the rows of Settings: " + row + " | " + split + " | " + bar);
    CHECK(f15_has(tools, "active tab (F8)") && no_tools == "Inspect DOM, network and console on the active tab",
          "fix15-3: the developer tools row: " + tools);
    CHECK(no_dl == "Files you download appear here." && f15_has(no_bm, "<p class=\"muted\">Click the star to save a page.</p>"),
          "fix15-3: without a key the pages say no key");
    CHECK(f15_has(hl, "Select text on a website and choose Highlight in the page menu.") && !f15_has(hl, "Ctrl+Alt+G"),
          "fix15-3: the highlights page without a key");
    return 0;
}

// D-D6: no command names in the messages, and a theme saved from the colour editor is not called shared.
static int f15_messages() {
    horeyeus::PrivacyManager pm;
    pm.init_directories(test_tmp_path("fix15-privacy").string());
    std::string trackers, cookies;
    pm.remove_trackers({}, [&](const std::string& s) { trackers = s; });
    pm.remove_all_cookies({}, [&](const std::string& s) { cookies = s; });
    CHECK(f15_has(trackers, "strict tracker blocking ON") && !f15_has(trackers, "ITP") && !f15_has(trackers, "(:"),
          "fix15-4: the tracker message: " + trackers);
    CHECK(f15_has(cookies, "ALL COOKIES REMOVED: purged") && !f15_has(cookies, "(:"), "fix15-4: the cookie message: " + cookies);

    const std::string own = "PTHEME1:Mine|101010|202020|fefefe|ffcc00|00cc88|ff4444|333333|own";
    CHECK(horeyeus::is_own_theme_message("theme_import:" + own) && !horeyeus::is_own_theme_message("theme_install:" + own) &&
              !horeyeus::is_own_theme_message("theme_import:" + own.substr(0, own.size() - 4)),
          "fix15-4: only the colour editor's theme is the user's own");
    horeyeus::UserConfig cfg;
    horeyeus::ExtensionsManager em;
    em.init(test_tmp_path("fix15-ext").string());
    CHECK(f15_has(horeyeus::build_settings_page_html(cfg, em), "post('theme_import:'+code+'|own')") &&
              cfg.import_shared_theme(own, true) && cfg.custom_theme_label == "Mine" && cfg.custom_palette.border == "#333333",
          "fix15-4: the editor marks its theme and the mark changes nothing in it");
    return 0;
}

// D-D8: a status line says the words of the control, never the stored value.
static int f15_values() {
    horeyeus::UserConfig cfg;
    horeyeus::ExtensionsManager em;
    em.init(test_tmp_path("fix15-ext2").string());
    const std::string page = horeyeus::build_settings_page_html(cfg, em);
    bool options = true;
    for (const char* mode : {"always", "new_tab_only", "never"})
        options = options && std::regex_search(page, std::regex("<option value=\"" + std::string(mode) + "\"[^>]*>" +
                                                                horeyeus::settings_bookmarks_bar_label(mode) + "</option>"));
    CHECK(options, "fix15-5: the bookmarks bar words are those of the drop-down");
    cfg.search_engine = "wiki";
    const std::string wiki = horeyeus::settings_engine_label(cfg);
    cfg.search_engine = "ddg";
    const std::string ddg = horeyeus::settings_engine_label(cfg);
    cfg.search_engine = "custom";
    cfg.custom_search_url = "https://example.com/?q=%s";
    CHECK(wiki == "Wikipedia" && ddg == "DuckDuckGo" && horeyeus::settings_engine_label(cfg) == "Custom",
          "fix15-5: the search engine words");

    const std::string root = test_tmp_path("fix15-port").string();
    fs::create_directories(root);
    horeyeus::keybinds::Keymap keys;
    horeyeus::site_modes::Rules rules;
    const auto firefox = horeyeus::port::apply_setting("kb_preset:firefox", cfg, keys, rules, root);
    const auto plain = horeyeus::port::apply_setting("kb_preset:default", cfg, keys, rules, root);
    CHECK(firefox.toast == "Shortcuts set to the Firefox preset" && plain.toast == "Shortcuts set to the PEROW default preset",
          "fix15-5: the shortcut set by its name: " + plain.toast);
    CHECK(f15_has(page, ".segmented>button{white-space:nowrap}"), "fix15-5: a search engine button never breaks its word");
    return 0;
}

// Leftovers of fix 07: the chip's "Remove ... from ..." and the saved message follow the language.
static int f15_leftovers() {
    const horeyeus::keybinds::Action* a = horeyeus::keybinds::find_action("new_tab");
    horeyeus::keybinds::Keymap keys;
    const std::string row = horeyeus::shortcut_groups::row_html(*a, keys);
    CHECK(f15_has(row, "class=\"pill kb-chip\" data-c=\"ctrl+t\"") && !f15_has(row, "translate=\"no\""),
          "fix15-7: the chip's button is translated");

    const std::string lang = "de", root = test_tmp_path("fix15-keys").string();
    fs::create_directories(root);
    const std::string* before = horeyeus::ui_i18n::ui_language_source();
    horeyeus::ui_i18n::ui_language_source() = &lang;
    const std::string note = horeyeus::port::save_recorded_shortcut("new_tab", "ctrl+alt+shift+u", keys, root);
    const std::string word = horeyeus::ui_i18n::say("New tab");
    horeyeus::ui_i18n::ui_language_source() = before;
    CHECK(word != "New tab" && f15_has(note, "-> " + word) && !f15_has(note, "New tab"), "fix15-7: the action of the saved message: " + note);
    return 0;
}

// D-D3: no drop-down, segmented control or radio group shows one word for two different English entries in any language.
// Off until the translators have changed what it finds; while off it only prints it.
static constexpr bool kFix15Doubles = true;

namespace fix15 {

struct Node {
    std::string tag, text;  // tag "" = a piece of text
    std::map<std::string, std::string> attrs;
    std::vector<std::unique_ptr<Node>> kids;
    Node* parent = nullptr;
};

inline std::string entities(const std::string& s) {
    static const std::pair<const char*, const char*> names[] = {{"amp;", "&"}, {"lt;", "<"}, {"gt;", ">"}, {"quot;", "\""},
        {"#39;", "'"}, {"nbsp;", " "}, {"hellip;", "\xE2\x80\xA6"}, {"mdash;", "\xE2\x80\x94"}, {"ndash;", "\xE2\x80\x93"},
        {"middot;", "\xC2\xB7"}, {"times;", "\xC3\x97"}, {"rsquo;", "\xE2\x80\x99"}};
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        bool hit = false;
        if (s[i] == '&')
            for (const auto& n : names)
                if (s.compare(i + 1, std::strlen(n.first), n.first) == 0) {
                    out += n.second;
                    i += std::strlen(n.first);
                    hit = true;
                    break;
                }
        if (!hit) out += s[i];
    }
    return out;
}

// The page as a tree; what stands in <script> and <style> is left out. Enough for the pages PEROW writes.
inline std::unique_ptr<Node> parse(const std::string& html) {
    auto root = std::make_unique<Node>();
    Node* at = root.get();
    auto add = [&](std::unique_ptr<Node> n) {
        n->parent = at;
        at->kids.push_back(std::move(n));
        return at->kids.back().get();
    };
    for (size_t i = 0; i < html.size();) {
        if (html[i] != '<' || i + 1 >= html.size() || !(std::isalpha(static_cast<unsigned char>(html[i + 1])) || html[i + 1] == '/' || html[i + 1] == '!')) {
            const size_t next = html.find('<', i + 1);
            auto t = std::make_unique<Node>();
            t->text = entities(html.substr(i, next == std::string::npos ? std::string::npos : next - i));
            add(std::move(t));
            i = next == std::string::npos ? html.size() : next;
            continue;
        }
        size_t end = i + 1;
        for (char quote = 0; end < html.size(); ++end) {
            if (quote) { if (html[end] == quote) quote = 0; }
            else if (html[end] == '"' || html[end] == '\'') quote = html[end];
            else if (html[end] == '>') break;
        }
        const std::string inside = html.substr(i + 1, end - i - 1);
        i = end + 1;
        if (inside.empty() || inside[0] == '!') continue;
        size_t p = inside[0] == '/' ? 1 : 0;
        std::string tag;
        while (p < inside.size() && (std::isalnum(static_cast<unsigned char>(inside[p])) || inside[p] == '-')) tag += static_cast<char>(std::tolower(static_cast<unsigned char>(inside[p++])));
        if (inside[0] == '/') {
            for (Node* n = at; n->parent; n = n->parent)
                if (n->tag == tag) { at = n->parent; break; }
            continue;
        }
        auto el = std::make_unique<Node>();
        el->tag = tag;
        while (p < inside.size()) {
            while (p < inside.size() && (std::isspace(static_cast<unsigned char>(inside[p])) || inside[p] == '/')) ++p;
            std::string name, value;
            while (p < inside.size() && inside[p] != '=' && !std::isspace(static_cast<unsigned char>(inside[p])) && inside[p] != '/') name += inside[p++];
            if (p < inside.size() && inside[p] == '=') {
                ++p;
                const char q = p < inside.size() && (inside[p] == '"' || inside[p] == '\'') ? inside[p++] : 0;
                while (p < inside.size() && (q ? inside[p] != q : !std::isspace(static_cast<unsigned char>(inside[p])))) value += inside[p++];
                if (q) ++p;
            }
            if (!name.empty()) el->attrs[name] = entities(value);
        }
        if (tag == "script" || tag == "style") {
            const size_t close = html.find("</" + tag, i);
            i = close == std::string::npos ? html.size() : html.find('>', close) + 1;
            continue;
        }
        const bool empty = tag == "input" || tag == "br" || tag == "img" || tag == "meta" || tag == "link" || tag == "hr" ||
                           tag == "source" || (!inside.empty() && inside.back() == '/');
        Node* n = add(std::move(el));
        if (!empty) at = n;
    }
    return root;
}

inline std::string norm(const std::string& s) {
    std::string out;
    bool space = false;
    for (size_t i = 0; i < s.size(); ++i) {
        const bool nbsp = i + 1 < s.size() && s[i] == '\xC2' && s[i + 1] == '\xA0';
        if (nbsp || std::isspace(static_cast<unsigned char>(s[i]))) {
            space = !out.empty();
            i += nbsp ? 1 : 0;
            continue;
        }
        if (space) out += ' ';
        space = false;
        out += s[i];
    }
    return out;
}

// Lower case for the letters of the six languages, and one kind of apostrophe.
inline std::string folded(std::string s) {
    for (size_t at = s.find("\xE2\x80\x99"); at != std::string::npos; at = s.find("\xE2\x80\x99", at)) s.replace(at, 3, "'");
    for (size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { s[i] = static_cast<char>(std::tolower(c)); continue; }
        if (i + 1 >= s.size()) break;
        const auto d = static_cast<unsigned char>(s[i + 1]);
        if (c == 0xC3 && d >= 0x80 && d <= 0x9E && d != 0x97) s[i + 1] = static_cast<char>(d + 0x20);
        else if (c == 0xD0 && d >= 0x90 && d <= 0x9F) s[i + 1] = static_cast<char>(d + 0x20);
        else if (c == 0xD0 && d >= 0xA0 && d <= 0xAF) { s[i] = '\xD1'; s[i + 1] = static_cast<char>(d - 0x20); }
        else if (c == 0xD0 && d >= 0x80 && d <= 0x8F) { s[i] = '\xD1'; s[i + 1] = static_cast<char>(d + 0x10); }
        ++i;
    }
    return s;
}

// The dictionary a page of this language gets, and its lookup: the exact entry, then the pattern with the most fixed text.
struct Dictionary {
    std::map<std::string, std::string> exact;
    std::vector<std::pair<std::string, std::string>> patterns;
    void add(const std::string& js, size_t at) {
        namespace d = horeyeus::ui_i18n::detail;
        std::string key, value;
        while (true) {
            while (at < js.size() && (js[at] == ',' || std::isspace(static_cast<unsigned char>(js[at])))) ++at;
            if (!d::quoted(js, at, key) || at >= js.size() || js[at] != ':' || !d::quoted(js, ++at, value)) return;
            if (!exact.emplace(key, value).second) continue;
            if (d::page_pattern(key)) patterns.emplace_back(key, value);
        }
    }
    // Later sources of a page overwrite earlier ones, so they are read first here.
    static Dictionary of(const std::string& lang) {
        namespace data = horeyeus::ui_i18n_data;
        Dictionary out;
        out.add(data::join(horeyeus::ui_i18n::more_parts(lang)), 0);
        if (lang == "fr") {
            const std::string extra = data::kFrenchExtra;
            if (const size_t at = extra.find("var x={"); at != std::string::npos) out.add(extra, at + 7);
        }
        const std::string dict = data::join(data::dict_parts(lang));
        if (const size_t at = dict.find("\"d\":{"); at != std::string::npos) out.add(dict, at + 5);
        return out;
    }
    std::string look(const std::string& english) const {
        std::string key;
        for (const char c : english) key += c == '&' ? std::string("&amp;") : c == '<' ? std::string("&lt;") : std::string(1, c);
        if (const auto found = exact.find(key); found != exact.end() && !found->second.empty()) return found->second;
        static const std::regex mark("\\{t?[0-9]+\\}");
        std::string best;
        size_t weight = 0;
        for (const auto& [from, to] : patterns) {
            std::vector<std::string> names, fixed;
            size_t last = 0;
            for (std::sregex_iterator it(from.begin(), from.end(), mark), end; it != end; ++it) {
                fixed.push_back(from.substr(last, it->position() - last));
                names.push_back(it->str());
                last = it->position() + it->length();
            }
            fixed.push_back(from.substr(last));
            size_t size = 0;
            for (const auto& f : fixed) size += f.size();
            if (size <= weight || key.size() < size || key.compare(0, fixed.front().size(), fixed.front()) != 0) continue;
            std::map<std::string, std::string> values;
            size_t at = fixed.front().size();
            bool fits = true;
            for (size_t i = 0; i < names.size() && fits; ++i) {
                const size_t next = i + 1 < names.size() ? key.find(fixed[i + 1], at + 1) : key.size() - fixed.back().size();
                fits = next != std::string::npos && next > at && key.compare(next, fixed[i + 1].size(), fixed[i + 1]) == 0;
                if (!fits) break;
                std::string v = key.substr(at, next - at);
                if (names[i][1] == 't')
                    if (const auto found = exact.find(v); found != exact.end() && !found->second.empty()) v = found->second;
                values[names[i]] = v;
                at = next + fixed[i + 1].size();
            }
            if (!fits || at != key.size()) continue;
            std::string out = to;
            for (const auto& [name, v] : values)
                for (size_t p = out.find(name); p != std::string::npos; p = out.find(name, p + v.size())) out.replace(p, name.size(), v);
            best = out;
            weight = size;
        }
        return best.empty() ? key : best;
    }
};

struct Entry { std::string english; bool translated = true; };
struct Group { std::string name; std::vector<Entry> entries; };

inline bool opted_out(const Node* n) {
    for (; n; n = n->parent)
        if (n->attrs.count("data-no-i18n") || (n->attrs.count("translate") && n->attrs.at("translate") == "no")) return true;
    return false;
}
inline std::string all_text(const Node& n) {
    std::string out = n.text;
    for (const auto& k : n.kids) out += all_text(*k);
    return out;
}
// What names a choice: its bold line when it has one (a description follows it), else all its text.
inline std::string label_of(const Node& n) {
    for (const auto& k : n.kids) {
        if (k->tag == "b" || k->tag == "strong") return norm(all_text(*k));
        for (const auto& kk : k->kids)
            if (kk->tag == "b" || kk->tag == "strong") return norm(all_text(*kk));
    }
    return norm(all_text(n));
}
inline std::string group_name(const Node& n) {
    for (const Node* p = &n; p; p = p->parent)
        for (const char* a : {"aria-label", "data-post", "name", "id"})
            if (p->attrs.count(a)) return p->attrs.at(a);
    return "?";
}
inline void add_entry(Group& g, const Node& n, const std::string& text) {
    if (!text.empty()) g.entries.push_back({text, !opted_out(&n)});
}
inline void choices(const Node& n, Group& g) {
    for (const auto& k : n.kids) {
        if (k->tag == "button" || k->tag == "label" || k->tag == "a" || k->tag == "option") add_entry(g, *k, label_of(*k));
        else choices(*k, g);
    }
}
inline void collect(const Node& n, std::vector<Group>& out, std::map<std::string, Group>& radios) {
    const bool segmented = n.attrs.count("class") && (" " + n.attrs.at("class") + " ").find(" segmented ") != std::string::npos;
    if (n.tag == "select" || segmented || (n.attrs.count("role") && n.attrs.at("role") == "radiogroup")) {
        Group g{group_name(n), {}};
        choices(n, g);
        out.push_back(std::move(g));
    }
    if (n.tag == "input" && n.attrs.count("type") && n.attrs.at("type") == "radio" && n.attrs.count("name"))
        for (const Node* p = n.parent; p; p = p->parent)
            if (p->tag == "label") {
                Group& g = radios[n.attrs.at("name")];
                g.name = n.attrs.at("name");
                add_entry(g, *p, label_of(*p));
                break;
            }
    for (const auto& k : n.kids) collect(*k, out, radios);
}
inline std::vector<Group> groups_of(const std::string& html) {
    std::vector<Group> out;
    std::map<std::string, Group> radios;
    const auto root = parse(html);
    collect(*root, out, radios);
    for (auto& [name, g] : radios) out.push_back(std::move(g));
    return out;
}

// "group: “A” / “B” -> word" for every two different entries of one group that read the same.
inline std::set<std::string> doubles(const std::vector<Group>& groups, const Dictionary& dict) {
    std::set<std::string> out;
    for (const auto& g : groups) {
        std::map<std::string, std::string> seen;  // shown word, folded -> the English entry
        for (const auto& e : g.entries) {
            const std::string shown = e.translated ? dict.look(e.english) : e.english;
            const auto [first, fresh] = seen.emplace(folded(shown), e.english);
            if (!fresh && folded(first->second) != folded(e.english))
                out.insert(g.name + ": \"" + first->second + "\" / \"" + e.english + "\" -> " + shown);
        }
    }
    return out;
}

inline std::vector<std::string> pages() {
    using namespace horeyeus;
    UserConfig cfg;
    cfg.custom_search_url = "https://example.com/?q=%s";
    BookmarkManager bm;
    bm.init(test_tmp_path("fix15-bm").string());
    bm.add_or_update_page("https://example.com/", "Example");
    ExtensionsManager em;
    em.init(test_tmp_path("fix15-em").string());
    PrivacyManager pm;
    pm.init_directories(test_tmp_path("fix15-pm").string());
    AccountSession in;
    in.username = "user";
    in.token = "tok";
    SitePrefs prefs;
    prefs.set_permission("a.test", "camera", Perm::Block);
    prefs.set_zoom("a.test", 1.5);
    const std::vector<DownloadItemInfo> dls = {{1, "a.zip", "https://example.org/a.zip", "a.zip", "finished", 1.0, 10}};
    const std::vector<VaultEntry> vault = {VaultEntry{}};
    const std::vector<passkeys::PasskeyEntry> keys = {passkeys::PasskeyEntry{}};
    highlights::Mark mark;
    mark.id = "1";
    mark.url = "https://example.com/";
    mark.text = "words";
    mark.color = "yellow";
    ReadingList rl;
    rl.init(test_tmp_path("fix15-rl").string());
    rl.add("https://example.com/", "Example");
    return {build_settings_page_html(cfg, em, "general", &pm, in, true), build_onboarding_page_html(cfg),
            build_home_page_html(bm, cfg, &pm, in, &em.all()), build_bookmarks_page_html(bm, cfg), build_downloads_page_html(dls, cfg),
            build_history_page_html({"https://example.com/"}, cfg), build_account_page_html(AccountSession{}, cfg),
            build_reading_page_html(rl, cfg), build_passkeys_page_html(keys, cfg, ""), build_passwords_page_html(true, true, vault, cfg, ""),
            build_import_page_html({}, cfg, true, true), build_market_page_html(cfg), build_forum_page_html(cfg, in), build_ai_page_html(cfg),
            build_notes_page_html(cfg), build_tor_blocked_page_html(cfg), build_reskins_page_html(cfg, false),
            highlights::page_html(cfg, {mark}, "", true), help_page::page_html(cfg), clear_data_html(&cfg),
            site_settings_html(prefs.to_json(), &cfg), sessions_html({"one"}, &cfg), shortcuts_help_html("[]", &cfg),
            cookies_html("[]", &cfg), recently_closed_html("[]", 0, &cfg), tabs_page::tabs_page_html({}, &cfg)};
}

}  // namespace fix15

static int f15_doubles() {
    // The finder itself, with a dictionary of its own.
    fix15::Dictionary d;
    d.add(R"X("Start page":"Startseite","Home page":"Startseite","d'x":"A","Y":"a","{1} tabs":"{1} Tabs","Ten tabs":"10 Tabs")X", 0);
    const auto found = fix15::doubles(fix15::groups_of("<select aria-label=\"New tabs open\"><option value=\"a\">Start page</option>"
                                                       "<option>Home page</option></select><div class=\"segmented\"><button>d'x</button>"
                                                       "<button>Y</button></div><label><input type=\"radio\" name=\"r\"><b>10 tabs</b><small>x</small></label>"
                                                       "<label><input type=\"radio\" name=\"r\"> Ten tabs</label>"),
                                      d);
    CHECK(found.size() == 3 && found.count("New tabs open: \"Start page\" / \"Home page\" -> Startseite"),
          "fix15-2: two entries with one word are found in lists, segmented controls and radio groups: " + std::to_string(found.size()));

    const std::vector<std::string> pages = fix15::pages();
    std::vector<fix15::Group> groups;
    for (const auto& page : pages)
        for (auto& g : fix15::groups_of(page)) groups.push_back(std::move(g));
    CHECK(groups.size() > 20, "fix15-2: the choices of the built-in pages are read: " + std::to_string(groups.size()));
    std::set<std::string> all;
    for (const char* lang : {"de", "es", "fr", "ru", "zh"})
        for (const std::string& line : fix15::doubles(groups, fix15::Dictionary::of(lang))) all.insert(std::string(lang) + " " + line);
    std::cout << "fix15 doubles, " << groups.size() << " groups: " << all.size() << " found\n";
    for (const auto& line : all) std::cout << "  double: " << line << "\n";
    if (kFix15Doubles) CHECK(all.empty(), "fix15-2: no choice reads like another one");
    return 0;
}

static int run_fix_15_tests() {
    if (f15_checkup() != 0) return 1;
    if (f15_keys() != 0) return 1;
    if (f15_messages() != 0) return 1;
    if (f15_values() != 0) return 1;
    if (f15_leftovers() != 0) return 1;
    if (f15_doubles() != 0) return 1;
    return 0;
}
