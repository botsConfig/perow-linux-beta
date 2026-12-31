// Tests of item n1_03b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/builtin_pages.hpp"
#include "../src/changed_settings.hpp"
#include "../src/cookie_banners.hpp"
#include "../src/filter_list.hpp"
#include "../src/page_messages.hpp"
#include "../src/port_common.hpp"

static int run_n1_03b_tests() {
    namespace cb = horeyeus::cookie_banners;
    using horeyeus::UserConfig;
    auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    auto count = [](const std::string& hay, const std::string& needle) {
        size_t n = 0;
        for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) ++n;
        return n;
    };

    // ---- the selectors ----
    CHECK(cb::selectors().size() >= 18, "n1-03b: the banners of the known providers");
    bool all_ok = true, all_narrow = true;
    for (const std::string& s : cb::selectors()) {
        all_ok = all_ok && horeyeus::filter_list_detail::selector_ok(s);
        // An id, a class, or the one id that every provider message of Sourcepoint begins with; never a word search.
        const bool named = !s.empty() && (s[0] == '#' || s[0] == '.' || s == "div[id^=\"sp_message_container_\"]");
        all_narrow = all_narrow && named && !has(s, "*") && !has(s, "[class") && !has(s, ",") && !has(s, ":");
    }
    CHECK(all_ok, "n1-03b: every selector is one the engine takes");
    CHECK(all_narrow, "n1-03b: no general selector");
    for (const char* wanted : {"#onetrust-banner-sdk", ".onetrust-pc-dark-filter", "#CybotCookiebotDialog", "#didomi-host",
                               "#usercentrics-root", "#cmpbox", ".fc-consent-root", "#BorlabsCookieBox", "#axeptio_overlay"})
        CHECK(std::find(cb::selectors().begin(), cb::selectors().end(), wanted) != cb::selectors().end(),
              std::string("n1-03b: the list holds ") + wanted);

    // ---- the sheet ----
    const std::string css = cb::sheet();
    CHECK(count(css, "{") == count(css, "}") && count(css, "{display:none !important}\n") == cb::selectors().size(),
          "n1-03b: one whole rule for each selector");
    CHECK(has(css, "html.ot-overflow-hidden,body.ot-overflow-hidden{overflow:visible !important}"),
          "n1-03b: the page scrolls again where the provider stopped it");
    bool scroll_narrow = true;
    for (size_t at = 0; at < css.size();) {
        const size_t end = css.find('\n', at);
        const std::string rule = css.substr(at, end - at);
        at = end == std::string::npos ? css.size() : end + 1;
        if (has(rule, "overflow:")) scroll_narrow = scroll_narrow && rule.rfind("html.", 0) == 0 && has(rule, ",body.");
    }
    CHECK(scroll_narrow, "n1-03b: scrolling is given back only to html and body with a provider's class");

    // ---- where the sheet does not work ----
    CHECK(cb::block_list({}).empty(), "n1-03b: no host, no pattern");
    CHECK((cb::block_list({"example.com", "localhost"}) ==
           std::vector<std::string>{"http://example.com/*", "https://example.com/*", "http://localhost/*", "https://localhost/*"}),
          "n1-03b: both schemes of every host");
    CHECK(cb::block_list({"", "*", "*.example.com", "a.example/x", "a b", "a?b", "a#b", "u@h"}).empty(),
          "n1-03b: an entry that is not a host name makes no pattern");

    // ---- the setting ----
    CHECK(!UserConfig{}.hide_cookie_banners, "n1-03b: off until the user turns it on");
    {
        UserConfig on;
        on.hide_cookie_banners = true;
        UserConfig back;
        back.import_config_text(on.settings_text());
        CHECK(back.hide_cookie_banners, "n1-03b: on is kept");
        UserConfig old;
        old.import_config_text("js_blocker_enabled=1\n");
        CHECK(!old.hide_cookie_banners, "n1-03b: an old config without the key reads off");
        back.reset_to_defaults();
        CHECK(!back.hide_cookie_banners, "n1-03b: a reset turns it off");
    }
    {
        const fs::path dir = test_tmp_path("n1-03b-config");
        fs::create_directories(dir);
        const std::string ini = (dir / "config.ini").string();
        UserConfig{}.save(ini);
        UserConfig first, second, read;
        first.load(ini);
        second.load(ini);
        first.hide_cookie_banners = true;
        first.save(ini);
        second.save(ini);  // a window that did not touch the row
        read.load(ini);
        CHECK(read.hide_cookie_banners, "n1-03b: another window's save does not undo the choice");
    }
    {
        const fs::path dir = test_tmp_path("n1-03b-message");
        fs::create_directories(dir);
        horeyeus::keybinds::Keymap keys;
        horeyeus::site_modes::Rules rules;
        UserConfig c;
        auto run = [&](const std::string& m) { return horeyeus::port::apply_setting(m, c, keys, rules, dir.string()); };
        CHECK(run("cfg_cookie_banners:1").handled && c.hide_cookie_banners, "n1-03b: the switch turns it on");
        CHECK(run("cfg_cookie_banners:0").handled && !c.hide_cookie_banners, "n1-03b: and off");
    }
    {
        const auto* m = horeyeus::page_messages::find("cfg_cookie_banners:");
        CHECK(m && m->ports == horeyeus::page_messages::kLinux, "n1-03b: the page message, Linux only");
    }
#if defined(__linux__) && !defined(__APPLE__)
    {
        horeyeus::ExtensionsManager exts;
        UserConfig c;
        const std::string off = horeyeus::build_settings_page_html(c, exts, "privacy");
        CHECK(has(off, "Hide cookie banners") && has(off, "PEROW does not answer them.") && has(off, "data-post=\"cfg_cookie_banners\""),
              "n1-03b: the switch is in Settings");
        CHECK(!has(off, "data-post=\"cfg_cookie_banners\" checked"), "n1-03b: shown off");
        c.hide_cookie_banners = true;
        CHECK(has(horeyeus::build_settings_page_html(c, exts, "privacy"), "data-post=\"cfg_cookie_banners\" checked"),
              "n1-03b: shown on");
        bool listed = false;
        for (const auto& k : horeyeus::changed_settings::all_known())
            listed = listed || (k.key == "hide_cookie_banners" && k.linux_only);
        CHECK(listed, "n1-03b: listed under settings you changed");
    }
#endif
    return 0;
}
