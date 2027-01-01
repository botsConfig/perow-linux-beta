// Tests of item r211_05a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/selection_bar_api.hpp"

#include "test_js_mac.hpp"
#include "test_js_win.hpp"
#if !defined(_WIN32)
#include <dlfcn.h>
#endif

// The script the bar runs, on a stand-in page whose selection is `length` letters: "<length answered>|<cut>".
static std::string r211_05a_read(std::size_t length) {
    const std::string run = "var window={getSelection:function(){return {anchorNode:null,focusNode:null,"
                            "toString:function(){return new Array(" + std::to_string(length + 1) + ").join('x');}};}};"
                            "var document={activeElement:null,designMode:'off'};"
                            "var o=JSON.parse(" + horeyeus::selection_bar::read_script() + ");o.text.length+'|'+o.cut";
#if defined(_WIN32)
    return test_js_win::js({}, run);
#elif defined(__APPLE__)
    return test_js_mac::js({}, run);
#else
    using New = void* (*)();
    using Eval = void* (*)(void*, const char*, gssize);
    using Text = char* (*)(void*);
    static const auto make = reinterpret_cast<New>(dlsym(RTLD_DEFAULT, "jsc_context_new"));
    static const auto eval = reinterpret_cast<Eval>(dlsym(RTLD_DEFAULT, "jsc_context_evaluate"));
    static const auto text = reinterpret_cast<Text>(dlsym(RTLD_DEFAULT, "jsc_value_to_string"));
    if (!make || !eval || !text) return "(no engine)";
    void* context = make();
    std::string out;
    if (void* value = eval(context, run.c_str(), -1)) {
        char* s = text(value);
        out = s ? s : "";
        g_free(s);
        g_object_unref(value);
    }
    g_object_unref(context);
    return out;
#endif
}

static int run_r211_05a_tests() {
    namespace sb = horeyeus::selection_bar;
    using horeyeus::UserConfig;
    const auto kinds = [](const std::vector<sb::Button>& all) {
        std::string out;
        for (const auto& b : all) {
            static const char* const k = "CSHLRNO";  // Copy Search Highlight Link Result Never Off
            out += k[static_cast<int>(b.what)];
        }
        return out;
    };
    const auto read = [](const std::string& text) { return sb::Read{true, false, text}; };

    // Which buttons, where (points 7 to 9).
    UserConfig cfg;
    sb::Place page;
    page.url = "https://Example.org:8443/a";
    CHECK(cfg.selection_bar, "05a: the bar is on by default");
    CHECK(kinds(sb::buttons(cfg, page, read("two words"))) == "CSHLNO", "05a: a website gets every tool");
    CHECK(kinds(sb::buttons(cfg, page, read("12 miles"))) == "RCSHLNO", "05a: the result stands first");
    sb::Place hidden = page;
    hidden.is_private = true;
    CHECK(kinds(sb::buttons(cfg, hidden, read("12 miles"))) == "RCSO", "05a: isolated and Tor tabs keep and store nothing");
    CHECK(sb::buttons(cfg, page, sb::Read{false, false, "words"}).empty(), "05a: no answer, no bar");
    CHECK(sb::buttons(cfg, page, sb::Read{true, true, "words"}).empty(), "05a: no bar in a field");
    CHECK(sb::buttons(cfg, page, read("a")).empty(), "05a: one character is not enough");
    CHECK(sb::buttons(cfg, page, read("  a \n\t ")).empty(), "05a: spaces do not count");
    CHECK(!sb::buttons(cfg, page, read("a b")).empty(), "05a: two characters beside the space are enough");
    CHECK(kinds(sb::buttons(cfg, page, read(std::string(200, 'x')))) == "CSHLNO", "05a: 200 characters are still searched");
    CHECK(kinds(sb::buttons(cfg, page, read(std::string(201, 'x')))) == "CHLNO", "05a: more than 200, no Search");
    CHECK(kinds(sb::buttons(cfg, page, read(std::string(2000, 'x')))) == "CHLNO", "05a: 2000 characters still make a link");
    CHECK(kinds(sb::buttons(cfg, page, read(std::string(2001, 'x')))) == "CHNO", "05a: more than 2000, no link");
    for (const char* url : {"perow://settings/", "goudp://127.0.0.1:4/x", "go://example", "file:///etc/hosts", "about:blank", ""}) {
        sb::Place other;
        other.url = url;
        CHECK(!sb::offered(cfg, other), std::string("05a: no bar on ") + url);
    }
    for (int i = 0; i < 3; ++i) {
        sb::Place other = page;
        (i == 0 ? other.goudp_tab : i == 1 ? other.app_window : other.full_screen) = true;
        CHECK(!sb::offered(cfg, other) && sb::buttons(cfg, other, read("two words")).empty(),
              "05a: no bar in a goudp tab, an app window or full screen");
    }
    cfg.selection_bar_never_sites = "example.org";
    CHECK(!sb::offered(cfg, page), "05a: a website of the list gets no bar");
    sb::Place sub = page;
    sub.url = "https://www.example.org/";
    CHECK(sb::offered(cfg, sub), "05a: another host is not in the list");
    cfg.selection_bar_never_sites.clear();
    cfg.selection_bar = false;
    CHECK(!sb::offered(cfg, page), "05a: switched off");
    cfg.selection_bar = true;

    const auto words = sb::buttons(cfg, page, read("  two\n words "));
    CHECK(words.size() > 4 && words[1].value == "two words", "05a: Search gets one clean line");
    CHECK(words.size() > 4 && words[4].value == "example.org", "05a: Not on this website names the host");

    // The page's answer.
    const sb::Read ok = sb::parse(R"({"text":"a\nb\u0001\u007f\r c","field":false})");
    CHECK(ok.ok && !ok.field && ok.text == "a\nb c", "05a: control characters go, lines stay");
    CHECK(sb::parse(R"({"text":"","field":true})").field, "05a: a field is said");
    CHECK(!sb::parse("not JSON").ok && !sb::parse("").ok && !sb::parse("[1]").ok, "05a: not the script's answer");
    CHECK(!sb::parse(R"({"text":1,"field":false})").ok && !sb::parse(R"({"text":"x"})").ok, "05a: wrong types");
    CHECK(!sb::parse("{\"text\":\"a\x01\",\"field\":false}").ok, "05a: a raw control character is not JSON");
    CHECK(!sb::parse("{\"text\":\"" + std::string(1024 * 1024, 'x') + "\",\"field\":false}").ok, "05a: 1 MB is refused");
    CHECK(sb::read_script().find("field:f") != std::string::npos, "05a: the script answers the two members");

    // A selection longer than what is read: the answer says so, Copy stays, and nothing is made from the part.
    const std::size_t most = sb::kMaxReadChars;
    CHECK(r211_05a_read(most) == std::to_string(most) + "|false" && r211_05a_read(most + 1) == std::to_string(most) + "|true",
          "05a: the script says when it cut the selection");
    const sb::Read longer = sb::parse(R"({"text":"12 miles","field":false,"cut":true})");
    CHECK(longer.ok && longer.cut && !sb::parse(R"({"text":"x","field":false,"cut":false})").cut, "05a: a cut selection is read as cut");
    CHECK(kinds(sb::buttons(cfg, page, longer)) == "CHNO", "05a: cut, Copy stays; no result, Search or link");
    CHECK(kinds(sb::buttons(cfg, hidden, longer)) == "CO", "05a: cut in an isolated tab");
    const auto of_part = sb::buttons(cfg, page, longer), of_all = sb::buttons(cfg, page, read("two words"));
    CHECK(!of_part.empty() && of_part[0].what == sb::Do::Copy && of_part[0].value == "page",
          "05a: cut, Copy is left to the engine");
    CHECK(!of_all.empty() && of_all[0].what == sb::Do::Copy && of_all[0].value.empty(), "05a: else the read text is copied");

    // Sums and measures.
    CHECK(sb::result_of("12 miles") == "19.3 km", "05a: miles");
    CHECK(sb::result_of("12 miles.") == "19.3 km", "05a: a full stop beside it");
    CHECK(sb::result_of("70 \xC2\xB0" "F") == "21.1 \xC2\xB0" "C", "05a: Fahrenheit");
    CHECK(sb::result_of("\xE2\x88\x92" "40\xC2\xB0" "C") == "-40 \xC2\xB0" "F", "05a: the minus sign");
    CHECK(sb::result_of("15% of 80") == "12", "05a: a percentage");
    CHECK(sb::result_of("12 * 7") == "84", "05a: a sum");
    CHECK(sb::result_of("1000 mi") == "1609 km", "05a: whole numbers from 100 on");
    CHECK(sb::result_of("5 km in miles") == "3.11 mi", "05a: a written conversion");
    CHECK(sb::result_of("3 kg") == "6.61 lb" && sb::result_of("2 cups") == "473 mL", "05a: weight and volume");
    for (const char* none : {"hello", "2026", "5G", "1st", "5m", "4K", "12pt", "9/11", "555-1234", "3 days", "miles"})
        CHECK(sb::result_of(none).empty(), std::string("05a: no result for ") + none);
    const auto miles = sb::buttons(cfg, page, read("12 miles"));
    CHECK(!miles.empty() && miles[0].label == "19.3 km" && miles[0].value == "19.3 km", "05a: the result is copied as shown");
    const std::string cut = sb::shown(std::string(60, 'x'));
    CHECK(cut == std::string(39, 'x') + "\xE2\x80\xA6" && sb::shown("short\n text") == "short text", "05a: at most 40 shown");

    // The list of websites.
    CHECK(UserConfig::sanitize_selection_bar_never_sites("Example.ORG:8080,example.org,a b,.,[::1]:81,other.net.") ==
              "example.org,[::1],other.net", "05a: lower case, no port, no duplicates, only hosts");
    std::string many;
    for (int i = 0; i < 201; ++i) many += "h" + std::to_string(i) + ".example,";
    const std::string kept = UserConfig::sanitize_selection_bar_never_sites(many);
    CHECK(std::count(kept.begin(), kept.end(), ',') == 199 && kept.find("h200.") == std::string::npos, "05a: at most 200 hosts");

    // config.ini and the two messages.
    UserConfig loaded;
    loaded.import_config_text("selection_bar=0\nselection_bar_never_sites=A.example,b.example:1\n");
    CHECK(!loaded.selection_bar && loaded.selection_bar_never_sites == "a.example,b.example", "05a: read from config.ini");
    const std::string root = test_tmp_path("r211-05a").string();
    horeyeus::keybinds::Keymap keys;
    horeyeus::site_modes::Rules rules;
    UserConfig set;
    set.selection_bar_never_sites = "a.example,b.example,c.example";
    CHECK(horeyeus::port::apply_setting("cfg_selection_bar:0", set, keys, rules, root).handled && !set.selection_bar,
          "05a: the switch turns it off");
    horeyeus::port::apply_setting("cfg_selection_bar:1", set, keys, rules, root);
    CHECK(set.selection_bar, "05a: and on");
    horeyeus::port::apply_setting("cfg_selection_bar_again:b.example", set, keys, rules, root);
    CHECK(set.selection_bar_never_sites == "a.example,c.example", "05a: Show again takes one website from the list");
    for (const char* name : {"cfg_selection_bar:", "cfg_selection_bar_again:"}) {
        const auto* m = horeyeus::page_messages::find(name);
        CHECK(m && (m->ports & horeyeus::page_messages::kLinux), std::string("05a: handled on Linux: ") + name);
    }
    const std::string plain_page = horeyeus::selection_bar_sites_html("");
    const std::string listed_page = horeyeus::selection_bar_sites_html("a.example");
    CHECK(plain_page.empty() && listed_page.find("data-host=\"a.example\"") != std::string::npos &&
              listed_page.find("aria-label=\"Show again: a.example\"") != std::string::npos,
          "05a: Settings lists the websites only when there are some");
#if defined(__linux__)  // only the Linux port has the selection bar
    const horeyeus::keybinds::Action* action = horeyeus::keybinds::find_action("selection_tools");
    CHECK(action && action->defaults.empty(), "05a: the action has no key of its own");
#endif
    return 0;
}
