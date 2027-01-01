// Tests of fix 16: the address line of a pop-up window and the red "Not secure". Included by tests/test_suite.cpp.
#include "../src/page_style.hpp"
#include "../src/popup_address.hpp"
#if defined(__linux__)
#include "../src/gtk_theme_css.hpp"
#endif

static int run_fix_16_tests() {
    namespace pa = horeyeus::popup_address;
    // ---- the address line of a pop-up ----
    const std::string a = "https://shop.example/pay", b = "http://other.example/";
    CHECK(pa::shown("", a, false).empty(), "fix 16: no address before a page has arrived");
    CHECK(pa::shown("", a, true) == a, "fix 16: the first page that arrives is shown");
    CHECK(pa::shown(a, b, true) == b, "fix 16: another host is shown as soon as its page arrives, also from https to http");
    CHECK(pa::shown(a, b, false) == a, "fix 16: an address that was only asked for is not shown");
    CHECK(pa::shown(a, "http://shop.example/pay", false) == a && pa::shown(a, "https://shop.example:8443/", false) == a,
          "fix 16: another scheme or port is another place");
    CHECK(pa::shown(a, "https://shop.example/pay#2", false) == "https://shop.example/pay#2" &&
              pa::shown(a, "https://SHOP.example/done?x=1", false) == "https://SHOP.example/done?x=1",
          "fix 16: moves inside the page are shown at once");
    CHECK(pa::shown(a, "https://shop.example.evil.example/", false) == a && pa::shown(a, "https://shop.example@evil.example/", false) == a,
          "fix 16: a host that only begins the same is another host");
    CHECK(pa::shown(a, "", true) == a && pa::shown(a, "about:blank", true) == "about:blank" && pa::shown("about:blank", a, false) == "about:blank",
          "fix 16: empty pages");
    CHECK(pa::origin("about:blank").empty() && pa::origin("://x").empty() && pa::origin("https://A.example?q") == "https://a.example",
          "fix 16: the site part of an address");

    // ---- "Not secure" is red in every theme and can be read ----
    std::vector<horeyeus::UserConfig> looks;
    for (int t = 0; t <= 8; ++t) {
        horeyeus::UserConfig cfg;
        cfg.theme = static_cast<horeyeus::ThemeMode>(t);
        looks.push_back(cfg);
    }
    for (const auto& cfg : looks) {
        const auto pal = cfg.palette();
        const std::string text = horeyeus::best_text_on(pal.danger);
#if defined(__linux__)  // the style sheet of the GTK window
        const std::string css = horeyeus::build_theme_css(cfg);
        CHECK(css.find("#sec-badge.sec-http { color: " + text + "; background-color: " + pal.danger + "; }") != std::string::npos,
              "fix 16: the rule of Not secure names the badge, so it wins over its grey");
        CHECK(css.find("\n.sec-http {") == std::string::npos, "fix 16: no weaker rule is left");
#endif
        CHECK(horeyeus::outline_detail::contrast_ratio(text, pal.danger) >= 4.5, "fix 16: Not secure can be read, theme " + pal.danger);
    }
    for (const auto& p : horeyeus::beta::presets()) {
        const auto pal = horeyeus::reskin_palette(p);
        CHECK(horeyeus::outline_detail::contrast_ratio(horeyeus::best_text_on(pal.danger), pal.danger) >= 4.5,
              std::string("fix 16: Not secure can be read in the reskin ") + p.id);
    }
    return 0;
}
