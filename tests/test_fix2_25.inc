// Tests of fix fix2_25. Its helpers body, count and source come from test_shared.hpp.
// An app follows its website's rule "over Tor" or "isolated", and leaves out what an app window only refuses.
#include "../src/menu_pages.hpp"
#include "../src/site_modes.hpp"
#include "test_shared.hpp"

static int run_fix2_25_tests() {
    using test_fix2_13_detail::body;
    using test_fix2_13_detail::count;
    using test_fix2_13_detail::source;
    namespace sm = horeyeus::site_modes;

    // ---- the rule of an address
    sm::Rules rules;
    rules.set("example.com", "tor");
    rules.set("other.org", "iso");
    rules.set("std.net", "std");
    rules.set("horeyeus.com", "tor");
    const auto mode = [&](const std::string& url, bool whole = false, const std::string& own = "") {
        return sm::mode_for_address(rules, url, own, whole);
    };
    CHECK(mode("https://example.com/app") == "tor" && mode("https://www.example.com:8443/x") == "tor",
          "fix2-25: the rule of a website also covers www");
    CHECK(mode("http://other.org/") == "iso" && mode("http://std.net/") == "std", "fix2-25: each rule is told as it is");
    // Each "no mode" is held against an address that has one.
    const bool ruled = mode("https://example.com/") == "tor";
    CHECK(ruled && mode("https://nothing.test/").empty() && mode("perow://apps/").empty() && mode("").empty(),
          "fix2-25: no rule and no host give no mode");
    CHECK(ruled && mode("https://example.com/", true).empty(), "fix2-25: with Tor for the whole browser no rule counts");
    CHECK(ruled && mode("https://horeyeus.com/account").empty() && mode("https://www.horeyeus.com/").empty(),
          "fix2-25: the project's own site has no mode");
    CHECK(mode("https://www.example.com/", false, "https://api.example.com").empty() &&
              mode("https://horeyeus.com/", false, "https://api.example.com") == "tor",
          "fix2-25: the own site is the one the account is at");
    CHECK(sm::rules_apply("https://nothing.test/", "", false) && !sm::rules_apply("https://nothing.test/", "", true) &&
              !sm::rules_apply("https://horeyeus.com/", "", false),
          "fix2-25: a site without a rule is still asked about, the own site never");

    // ---- the blocked page
    horeyeus::UserConfig cfg;
    cfg.bridge_token = "fix225token";
    const std::string normal = horeyeus::build_tor_blocked_page_html(cfg);
    const std::string app = horeyeus::build_tor_blocked_page_html(cfg, false);
    CHECK(normal.find("tor_direct") != std::string::npos && normal.find("clearnet") != std::string::npos &&
              app.find("tor_direct") == std::string::npos && app.find("clearnet") == std::string::npos &&
              app.find("Open directly") == std::string::npos,
          "fix2-25: the blocked page offers the direct way in a normal window only");
    CHECK(app.find("<h1>Tor is not running</h1><p>Nothing was sent.</p>") != std::string::npos &&
              app.find("post('tor_retry')\">Retry Tor</button></div>") != std::string::npos &&
              app.find("@internal:fix225token:") != std::string::npos,
          "fix2-25: the app window keeps the heading and Retry Tor");

    // ---- where the window uses it
    const std::string ui = source("browser_ui.cpp");
    const std::string init = body(ui, "void BrowserApp::init_ui(");
    CHECK(init.find("site_modes::mode_for_address(site_rules_, initial_url") != std::string::npos &&
              init.find("open_tab(initial_url, true, mode == \"iso\", mode == \"tor\")") != std::string::npos &&
              init.find("app_window::active()\n            ? site_modes::") != std::string::npos,
          "fix2-25: an app window opens its address in the mode of the rule");
    CHECK(body(ui, "void BrowserApp::navigate_typed(").find("site_modes::mode_for_address(") != std::string::npos,
          "fix2-25: a typed address and an app read the rule the same way");
    CHECK(ui.find("if (rule == \"iso\" || rule == \"tor\") {\n            step.toast = \"Isolated tabs always forget your sign-ins.\";") !=
              std::string::npos,
          "fix2-25: a website with a private rule is not put on the keep list");
    CHECK(ui.find("build_tor_blocked_page_html(app->config_, !app_window::active() && ") != std::string::npos,
          "fix2-25: the window says which blocked page to build");
    CHECK(!horeyeus::menu_pages::find("isolated_tab")->cond.holds(horeyeus::menu_pages::kAppWindow) &&
              !horeyeus::menu_pages::find("tor_tab")->cond.holds(horeyeus::menu_pages::kAppWindow) &&
              ui.find("flag(menu_pages::kAppWindow, app_window::active());") != std::string::npos,
          "fix2-25: the menu of an app window has no New isolated tab and no New Tor tab");
    CHECK(ui.find("(app_window::active() && (id == \"new_iso_tab\" || id == \"new_tor_tab\"))) return;") != std::string::npos,
          "fix2-25: the command palette of an app window has neither");
    CHECK(ui.find("const bool switches = !app_window::active();") != std::string::npos &&
              ui.find("if (switches) {\n        v.actions.emplace_back(\"New isolated tab\", [this]() { open_tab(\"perow://home/\", true, true, false); });\n"
                      "        v.actions.emplace_back(\"New Tor tab\", [this]() { open_tab(\"perow://home/\", true, true, true); });\n    }") != std::string::npos &&
              count(ui, "v.actions.emplace_back(\"New isolated tab\"") == 1 && count(ui, "v.actions.emplace_back(\"New Tor tab\"") == 1,
          "fix2-25: the privacy panel of an app window has neither");
    CHECK(ui.find("if (!app_window::active()) life_menu_add(\"Open Link in Isolated Tab\"") != std::string::npos,
          "fix2-25: the link menu of an app window has no isolated tab");
    CHECK(count(ui, "if (app->open_tab(\"perow://home/\", true, true, ") == 2 &&
              ui.find("if (app->open_link_tab(src, a->text,") != std::string::npos,
          "fix2-25: nothing says a tab was opened when the app window refused");
    CHECK(source("gtk_settings_follow.hpp").find("if (app_window::active()) app->show_status_toast(notice, 12000);") !=
              std::string::npos,
          "fix2-25: the Tor notice of an app window has no button");
    return 0;
}
