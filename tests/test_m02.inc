// Saved data and history on macOS: the rules without Apple classes. Included by tests/test_unit_6.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
#include "../src/mac_data_rules.hpp"

static int run_m02_tests() {
    namespace md = horeyeus::mac_data;
    CHECK(md::refusal(true, true, "a.example") == "Nothing is kept while Tor is on.", "m02: nothing with Tor");
    CHECK(md::refusal(false, true, "a.example") == "Isolated tabs always forget your sign-ins.", "m02: nothing of isolated tabs");
    CHECK(md::refusal(false, false, "") == "Open a website first, then choose Stay signed in.", "m02: a website is needed");
    CHECK(md::refusal(false, false, "a.example").empty(), "m02: else the switch works");
    CHECK(!md::menu_row(true, false, "a.example").enabled && !md::menu_row(false, true, "a.example").enabled &&
              !md::menu_row(false, false, "").enabled,
          "m02: the menu row is off where nothing can be kept");
    const md::MenuRow row = md::menu_row(false, false, "mail.example.co.uk");
    CHECK(row.enabled && row.label == "Stay signed in on example.co.uk", "m02: the menu row names the website");

    const auto on = md::site_choice("site_save:mail.example.org ");
    CHECK(on && on->on && on->site == "example.org", "m02: site_save keeps the base domain");
    const auto off = md::site_choice("site_remove:example.org");
    CHECK(off && !off->on && off->site == "example.org", "m02: site_remove");
    CHECK(!md::site_choice("site_save:") && !md::site_choice("site_save:  ") && !md::site_choice("cookies"), "m02: no site, no choice");

    const std::string read = md::read_storage_script("a.example");
    CHECK(read.find("location.hostname==='a.example'") != std::string::npos, "m02: only that host's own page is read");

    std::set<std::string> pages = {"a.example", "mail.a.example", "other.test"};
    CHECK(!md::forget_pending(pages, "none.test") && pages.size() == 3, "m02: another site changes nothing");
    CHECK(md::forget_pending(pages, "a.example") && pages == std::set<std::string>{"other.test"}, "m02: a site takes its hosts");
    CHECK(md::forget_pending(pages, "") && pages.empty() && !md::forget_pending(pages, ""), "m02: no site means all");

    std::error_code ec;
    const fs::path base = test_tmp_path("horeyeus_test_m02");
    fs::remove_all(base, ec);
    fs::create_directories(base, ec);
    horeyeus::PrivacyManager pm;
    pm.init_directories(base.string());
    CHECK(md::restore_script(pm, {}).empty() && md::restore_script(pm, {"chosen.example"}).empty(), "m02: nothing stored, no script");
    CHECK(pm.save_site_data("chosen.example", "{\"theme\":\"gold\"}"), "m02: a chosen site is saved");
    const std::string script = md::restore_script(pm, {"chosen.example", "other.example"});
    CHECK(script.rfind(md::kScriptMark, 0) == 0 && script.find("gold") != std::string::npos &&
              script.find("other.example") == std::string::npos,
          "m02: the marked script holds the chosen site only");

    pm.record_history("https://one.example/a");
    pm.record_history("https://one.example/b");
    pm.record_history("https://two.example/");
    CHECK(!md::remove_history(pm, "history-remove-many:{}") && !md::remove_history(pm, "history-remove-site:{\"host\":\"\"}") &&
              !md::remove_history(pm, "history_clear:"),
          "m02: a message of another form removes nothing");
    const auto many = md::remove_history(pm, "history-remove-many:{\"urls\":[\"https://one.example/a\"]}");
    CHECK(many && *many, "m02: several pages are removed");
    const auto site = md::remove_history(pm, "history-remove-site:{\"host\":\"two.example\"}");
    CHECK(site && *site, "m02: one site is removed");
    CHECK(pm.history() == std::vector<std::string>{"https://one.example/b"}, "m02: only the chosen ones are gone");
    fs::remove_all(base, ec);
    return 0;
}
