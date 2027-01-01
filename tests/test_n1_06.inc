// Tests of item n1_06 (reading aids for websites). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/help_page.hpp"
#include "../src/page_messages.hpp"
#include "../src/reading_aids.hpp"
#include "../src/shortcut_groups.hpp"

static bool n1_06_has(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

// Braces in pairs, and every declaration of every rule carries !important (the sheet must win over the page).
static bool n1_06_sheet_is_strict(const std::string& css) {
    std::size_t at = 0;
    while (at < css.size()) {
        const std::size_t open = css.find('{', at), close = css.find('}', at);
        if (open == std::string::npos || close == std::string::npos || close < open || open == at) return false;
        if (css.find('{', open + 1) < close) return false;
        // The one weak rule: position of the focused thing, which every position of the page must beat.
        if (css.compare(open, close - open + 1, "{position:relative}") == 0) { at = close + 1; continue; }
        std::istringstream decls(css.substr(open + 1, close - open - 1));
        int n = 0;
        for (std::string d; std::getline(decls, d, ';'); ++n)
            if (d.find(':') == std::string::npos || !n1_06_has(d, "!important")) return false;
        if (n == 0) return false;
        at = close + 1;
    }
    return true;
}

static int run_n1_06_tests() {
    using horeyeus::UserConfig;
    namespace ra = horeyeus::reading_aids;

    // ---- the sheet ----
    UserConfig none;
    CHECK(!ra::any(none) && ra::sheet(none, false).empty() && ra::sheet(none, true).empty(), "n1-06: no aid gives an empty sheet");
    CHECK(!none.aid_contrast && !none.aid_spacing && !none.aid_links && !none.aid_focus && !none.aid_motion && none.aid_skip_sites.empty(),
          "n1-06: all off by default");
    CHECK(ra::aids().size() == 5, "n1-06: five switches");
    const char* marks[] = {"background-color:#ffffff", "line-height:1.5", "text-decoration-line:underline", "outline:3px solid",
                           "animation-iteration-count:1"};
    UserConfig all;
    for (std::size_t i = 0; i < ra::aids().size(); ++i) {
        const ra::Aid& a = ra::aids()[i];
        UserConfig one;
        one.*a.on = true;
        all.*a.on = true;
        const std::string css = ra::sheet(one, false);
        CHECK(ra::any(one) && n1_06_has(css, marks[i]), std::string("n1-06: the sheet of one aid: ") + a.name);
        CHECK(n1_06_sheet_is_strict(css), std::string("n1-06: braces and !important: ") + a.name);
    }
    const std::string light = ra::sheet(all, false), dark = ra::sheet(all, true);
    for (const char* mark : marks) CHECK(n1_06_has(light, mark), std::string("n1-06: all aids together: ") + mark);
    CHECK(n1_06_sheet_is_strict(light) && n1_06_sheet_is_strict(dark), "n1-06: all together is strict, light and dark");
    CHECK(n1_06_has(light, "color:#000000 !important") && n1_06_has(light, "color-scheme:light") &&
              n1_06_has(dark, "background-color:#000000") && n1_06_has(dark, "color:#ffffff !important") &&
              n1_06_has(dark, "color-scheme:dark") && light != dark,
          "n1-06: black on white, or white on black");
    CHECK(n1_06_has(light, "letter-spacing:0.12em") && n1_06_has(light, "word-spacing:0.16em") && n1_06_has(light, "margin-bottom:2em"),
          "n1-06: the spacing of WCAG 1.4.12");
    CHECK(n1_06_has(light, "html,img,video,picture,canvas,svg image,iframe,[style*=\"background-image\"]{filter:none !important}"),
          "n1-06: High contrast decides the colours over Make websites dark");
    CHECK(ra::allow_patterns() == std::vector<std::string>({"http://*/*", "https://*/*"}), "n1-06: websites only");

    // ---- sites left alone ----
    CHECK(ra::skip_patterns("www.Example.org") == std::vector<std::string>({"http://example.org/*", "https://example.org/*",
                                                                           "http://*.example.org/*", "https://*.example.org/*"}),
          "n1-06: patterns of a host and its subdomains");
    CHECK(ra::skip_patterns("a.example.org,b.example.com").size() == 8, "n1-06: patterns of two hosts");
    CHECK(ra::skip_patterns("").empty() && ra::skip_patterns("nodot,*.*,<b>.x").empty(), "n1-06: wrong input gives no pattern");
    CHECK(ra::host_of("https://user@WWW.Example.org:8443/a?b#c") == "example.org" && ra::host_of("http://127.0.0.1:8765/x") == "127.0.0.1" &&
              ra::host_of("not a host").empty() && ra::host_of("").empty() && ra::host_of("x'.org").empty() &&
              ra::host_of(std::string(3000, 'a') + ".org").empty(),
          "n1-06: the host of an address");
    UserConfig cfg;
    CHECK(ra::add_site(cfg, "example.org") && ra::add_site(cfg, "https://Example.org/page") && cfg.aid_skip_sites == "example.org",
          "n1-06: a host is listed once");
    CHECK(!ra::add_site(cfg, "') alert(1)//") && cfg.aid_skip_sites == "example.org", "n1-06: wrong input is not listed");
    CHECK(ra::site_skipped(cfg, "mail.example.org") && ra::site_skipped(cfg, "example.org") && !ra::site_skipped(cfg, "badexample.org"),
          "n1-06: subdomains count");
    ra::allow_site(cfg, "mail.example.org");
    CHECK(cfg.aid_skip_sites.empty(), "n1-06: on for this site takes the covering line away");
    for (int i = 0; i < 200; ++i) ra::add_site(cfg, "s" + std::to_string(i) + ".example.org");
    CHECK(ra::sites(cfg.aid_skip_sites).size() == 200 && !ra::add_site(cfg, "one-more.example.org") &&
              ra::sites(cfg.aid_skip_sites).size() == 200,
          "n1-06: 200 hosts at most");

    // ---- messages ----
    horeyeus::keybinds::Keymap keys;
    horeyeus::site_modes::Rules rules;
    const std::string dir = test_tmp_path("n1-06").string();
    fs::create_directories(dir);
    UserConfig live;
    CHECK(horeyeus::port::apply_setting("cfg_aid:contrast=1", live, keys, rules, dir).handled && live.aid_contrast,
          "n1-06: cfg_aid switches on");
    horeyeus::port::apply_setting("cfg_aid:contrast=0", live, keys, rules, dir);
    horeyeus::port::apply_setting("cfg_aid:motion=yes", live, keys, rules, dir);
    horeyeus::port::apply_setting("cfg_aid:nothing=1", live, keys, rules, dir);
    CHECK(!ra::any(live), "n1-06: cfg_aid switches off, and a wrong value changes nothing");
    CHECK(horeyeus::port::apply_setting("cfg_aid_skip:example.net", live, keys, rules, dir).pages_changed &&
              live.aid_skip_sites == "example.net",
          "n1-06: cfg_aid_skip adds a site and redraws the list");
    CHECK(!horeyeus::port::apply_setting("cfg_aid_skip:nonsense", live, keys, rules, dir).toast.empty(), "n1-06: wrong input is told");
    horeyeus::port::apply_setting("cfg_aid_skip_remove:example.net", live, keys, rules, dir);
    CHECK(live.aid_skip_sites.empty(), "n1-06: cfg_aid_skip_remove");
    for (const char* name : {"cfg_aid:", "cfg_aid_skip:", "cfg_aid_skip_remove:"}) {
        const auto* m = horeyeus::page_messages::find(name);
        CHECK(m && m->ports == (horeyeus::page_messages::kLinux | horeyeus::page_messages::kWindows), std::string("n1-06: listed for Linux and Windows: ") + name);
    }

    // ---- config round trip, two windows ----
    const std::string path = (fs::path(dir) / "config.ini").string();
    UserConfig saved;
    for (const ra::Aid& a : ra::aids()) saved.*a.on = true;
    ra::add_site(saved, "example.org");
    saved.save(path);
    UserConfig loaded;
    loaded.load(path);
    CHECK(loaded.aid_contrast && loaded.aid_spacing && loaded.aid_links && loaded.aid_focus && loaded.aid_motion &&
              loaded.aid_skip_sites == "example.org",
          "n1-06: config round trip");
    UserConfig other;
    other.load(path);
    ra::add_site(loaded, "one.example.com");
    ra::add_site(other, "two.example.com");
    loaded.save(path);
    other.save(path);
    UserConfig both;
    both.load(path);
    CHECK(ra::site_skipped(both, "one.example.com") && ra::site_skipped(both, "two.example.com"), "n1-06: two windows both keep their site");

    // ---- the Settings card ----
#if (defined(__linux__) && !defined(__APPLE__)) || defined(_WIN32)
    horeyeus::ExtensionsManager exts;
    const std::string page = horeyeus::build_settings_page_html(all, exts, "browsing", nullptr, horeyeus::AccountSession(), true);
    CHECK(n1_06_has(page, "id=\"reading-aids\"") && n1_06_has(page, "data-post=\"cfg_aid:focus\"") &&
              n1_06_has(page, "<span class=\"row-desc\" id=\"aid-dark-note\">"),
          "n1-06: the card is on the page, and the dark row says that High contrast decides");
#endif
    const std::string card = ra::card_html(
        cfg, "", [](const std::string& t, const std::string&, const std::string&, const std::string& c) { return t + c; },
        [](const std::string& key, bool, const std::string&) {
            return "<input data-post=\"" + key + "\" onchange=\"toggle(this)\">";
        });
    CHECK(n1_06_has(card, "data-post=\"cfg_aid:contrast\"") && n1_06_has(card, "data-post=\"cfg_aid:motion\"") &&
              !n1_06_has(card, "toggle(this)\"") && n1_06_has(card, "this.dataset.post+'='") && n1_06_has(card, "id=\"aid-sample\"") &&
              n1_06_has(card, "cfg_aid_skip_remove:s0.example.org") && n1_06_has(card, "post('cfg_aid_skip:'"),
          "n1-06: switches, sample and list on the card");
    CHECK(n1_06_has(ra::dark_note(false), " hidden>") && !n1_06_has(ra::dark_note(true), " hidden>"), "n1-06: the dark row says so");

    // ---- action, help, reading line ----
    const auto* action = horeyeus::keybinds::find_action("reading_line");
#if defined(__linux__) || defined(_WIN32)
    CHECK(action != nullptr, "n1-06: the action exists");
    horeyeus::keybinds::Keymap fresh;
    CHECK(fresh.match(true, true, false, false, "n") == "reading_line", "n1-06: Ctrl+Alt+N");
    int users = 0;
    for (const auto& a : horeyeus::keybinds::actions())
        for (const auto& k : fresh.combos(a.id))
            if (k == "ctrl+alt+n") ++users;
    CHECK(users == 1, "n1-06: the key was free");
    CHECK(std::string(horeyeus::shortcut_groups::group_of("reading_line")) == "On the page", "n1-06: it stands in a group");
    for (const char* word : {"accessibility", "contrast", "dyslexia", "animations"}) {
        bool found = false;
        for (const auto& e : horeyeus::help_page::entries())
            if (std::string(e.ours) == "Reading aids for websites") found = n1_06_has(horeyeus::help_page::find_text(e), word);
        CHECK(found, std::string("n1-06: Where is it? finds the card: ") + word);
    }
#else
    CHECK(action == nullptr, "n1-06: not on macOS yet");
#endif
    const std::string on = ra::line_script(true);
    CHECK(n1_06_has(on, "attachShadow({mode:'closed'})") && n1_06_has(on, "pointer-events:none") && n1_06_has(on, "0,0,0,0.35") &&
              n1_06_has(ra::line_script(false), "__perowLine.end()") && n1_06_has(ra::line_step_script(-1), "step(-1)") &&
              n1_06_has(ra::line_step_script(1), "step(1)"),
          "n1-06: the reading line script");
    return 0;
}
