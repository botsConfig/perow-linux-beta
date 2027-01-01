// Tests of fix 17: the switch for strict blocking reaches the cookie store, and the reload note stands only where a reload
// helps. Included by tests/test_suite.cpp.
#include "test_shared.hpp"
static int run_fix_17_tests() {
    using horeyeus::PrivacyManager;
    CHECK(!PrivacyManager::refuses_other_sites(false, false) && PrivacyManager::refuses_other_sites(true, false) &&
              PrivacyManager::refuses_other_sites(false, true) && PrivacyManager::refuses_other_sites(true, true),
          "fix 17: cookies of other sites are refused by the switch or after Remove trackers");
    const std::string browser = fix_01_source("browser_ui.cpp"), follow = fix_01_source("gtk_settings_follow.hpp");
    size_t calls = 0;
    for (size_t at = 0; (at = browser.find("apply_strict_cookies();", at)) != std::string::npos; ++at) ++calls;
    CHECK(calls == 3, "fix 17: at the start, by the switch and after an import");
    CHECK(browser.find("privacy_.attach_webkit(web_ctx_, wdm_);\n    apply_strict_cookies();") !=
              std::string::npos, "fix 17: a new start applies the stored switch");
    CHECK(follow.find("app->apply_strict_cookies();") != std::string::npos,
          "fix 17: the switch of another window counts here too");

    horeyeus::UserConfig cfg;
    horeyeus::ExtensionsManager extensions;
    const std::string page = horeyeus::build_settings_page_html(cfg, extensions, "privacy");
    const size_t list = page.find("const RH_NEEDS=[");
    CHECK(list != std::string::npos, "fix 17: the list of the reload note");
    const std::string needs = page.substr(list, page.find(']', list) - list);
    for (const char* key : {"cfg_https_only", "cfg_strict_trk", "cfg_cleantrack", "cfg_gpc", "cfg_adblock", "priv_js_toggle"})
        CHECK(needs.find("'" + std::string(key) + "'") != std::string::npos, std::string("fix 17: a reload helps after ") + key);
    for (const char* key : {"cfg_cookie_banners", "cfg_engage", "cfg_debuglogs", "priv_isolate_toggle", "priv_tor_browser_toggle",
                            "cfg_clear_cookies_exit", "cfg_perm"})
        CHECK(needs.find(key) == std::string::npos, std::string("fix 17: no note after ") + key);
    return 0;
}
