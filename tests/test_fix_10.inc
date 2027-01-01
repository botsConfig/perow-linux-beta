// Tests of fix 10 of 2.9.0 (small repairs after the reviews). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/find_list.hpp"
#include "test_shared.hpp"
static int run_fix_10_tests() {
    namespace fl = horeyeus::find_list;
    fl::Options o;
    CHECK(!fl::own_matches(o), "fix 10: the list as it opens counts like the find bar");
    o.match_case = true;
    CHECK(fl::own_matches(o), "fix 10: Aa with accents ignored is not what the bar finds");
    o.ignore_accents = false;
    CHECK(!fl::own_matches(o), "fix 10: Aa unticks the accents, and both count alike again");
    // GTK code: the wiring is read from the source, the behaviour is seen in the browser.
    const std::string list = fix_01_source("gtk_find_list.hpp"), browser = fix_01_source("browser_ui.cpp"), https = fix_01_source("gtk_https_only.hpp");
    CHECK(list.find("g_list.accents), !ticked(g_list.host.case_btn))") != std::string::npos, "fix 10: Aa sets the accents tick");
    CHECK(browser.find("gtk_blocking::dress_popup(popup_wv, g_filter,") != std::string::npos, "fix 10: a pop-up window gets the filter and the sheet");
    CHECK(https.find("now.js_blocker_enabled ? ui_i18n::page_script(now.ui_language)") != std::string::npos,
          "fix 10: the HTTPS-only page of a pop-up is translated with the JavaScript blocker on");
    // What the address bar makes of the text, and what WebKit calls the same address when the load fails.
    const horeyeus::UserConfig plain;
    for (const auto& [typed, reported] : {std::pair<const char*, const char*>{"shop.example", "https://shop.example/"},
                                          {"SHOP.example", "https://shop.example/"}, {"shop.example?q=A", "https://shop.example/?q=A"},
                                          {"shop.example/A", "https://shop.example/A"}})
        CHECK(horeyeus::as_loaded(horeyeus::normalize_browser_input(typed, plain)) == reported, std::string("fix 10: the mark compares with the failed address: ") + typed);
    CHECK(horeyeus::as_loaded("https://Me:Pw@Shop.example#x") == "https://Me:Pw@shop.example/#x" && horeyeus::as_loaded("about:blank") == "about:blank",
          "fix 10: only the host changes");
    using horeyeus::browser_chose_https;
    const std::string shop = "https://shop.example/";
    CHECK(browser_chose_https(shop, "shop.example") && !browser_chose_https(shop, shop), "fix 10: https chosen by the browser, called with a bare address");
    CHECK(browser_chose_https(shop, shop, "shop.example", shop, 5), "fix 10: a typed address that arrives completed still counts as typed without a scheme");
    CHECK(!browser_chose_https(shop, shop, "https://shop.example", shop, 5) && !browser_chose_https(shop, shop, "", shop, 5),
          "fix 10: a typed https:// address gets no way to http");
    CHECK(!browser_chose_https(shop, shop, "other.example", "https://other.example/", 5) && !browser_chose_https(shop, shop, "shop.example", shop, 601),
          "fix 10: a link after something else was typed, or long after, is no typed address");
    CHECK(!browser_chose_https("http://shop.example/", "shop.example") && !browser_chose_https(shop, "go://shop.example"), "fix 10: only https, never go://");
    return 0;
}
