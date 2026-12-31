// Tests of fix 10 of 2.9.0 (small repairs after the reviews). Included by tests/test_suite.cpp after the CHECK macro.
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
    return 0;
}
