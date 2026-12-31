// Tests of item n1_10a. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/settings_follow.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static bool n1_10a_in(const std::vector<std::string>& v, const std::string& key) {
    return std::find(v.begin(), v.end(), key) != v.end();
}

static std::string n1_10a_read(const std::string& path) {
    std::ifstream in(path);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static bool n1_10a_line(const std::string& path, const std::string& line) {
    return ("\n" + n1_10a_read(path)).find("\n" + line + "\n") != std::string::npos;
}

// Two windows: one config.ini, two UserConfig objects.
static int n1_10a_test_take_over() {
    const std::string ini = (test_tmp_path("n1-10a") / "config.ini").string();
    std::filesystem::create_directories(std::filesystem::path(ini).parent_path());

    horeyeus::UserConfig a;
    a.load(ini);
    a.js_blocker_enabled = true;
    a.allow_popups = false;
    a.permission_defaults = "camera,location";
    a.bookmarks_bar_mode = "new_tab_only";
    a.save(ini);
    horeyeus::UserConfig b;
    CHECK(b.take_over(true, ini).taken.empty(), "a window that has not read the file takes nothing");
    b.load(ini);
    CHECK(b.take_over(true, ini).taken.empty() && b.take_over(true, ini).held.empty(), "nothing changed, nothing taken");

    // taken
    a.show_tips = false;
    a.theme = horeyeus::ThemeMode::HighContrastLight;
    a.hide_cookie_banners = true;
    a.save(ini);
    auto got = b.take_over(false, ini);
    CHECK(n1_10a_in(got.taken, "show_tips") && n1_10a_in(got.taken, "theme") && n1_10a_in(got.taken, "hide_cookie_banners"),
          "what another window stored is taken");
    CHECK(!b.show_tips && b.theme == horeyeus::ThemeMode::HighContrastLight && b.hide_cookie_banners, "and counts here");
    CHECK(got.taken.size() == 3 && got.held.empty(), "only the changed keys");
    CHECK(b.bookmarks_bar_mode_effective() == "new_tab_only", "taking another key keeps the bookmarks bar mode");

    // the pair of the bookmarks bar
    a.bookmarks_bar_mode = "always";
    a.bookmarks_bar_enabled = true;
    a.save(ini);
    got = b.take_over(false, ini);
    CHECK(n1_10a_in(got.taken, "bookmarks_bar_mode") && b.bookmarks_bar_mode_effective() == "always", "the bar mode follows");

    // a change made here and not saved yet stays; changed in both windows as well
    b.search_engine = "brave";
    got = b.take_over(true, ini);
    CHECK(got.taken.empty() && b.search_engine == "brave", "an unsaved change of this window stays");
    a.search_engine = "startpage";
    a.save(ini);
    got = b.take_over(true, ini);
    CHECK(!n1_10a_in(got.taken, "search_engine") && b.search_engine == "brave", "changed in both: the value from here stays");
    b.save(ini);
    CHECK(n1_10a_line(ini, "search_engine=brave"), "and it is the one that is written");
    got = a.take_over(true, ini);
    CHECK(n1_10a_in(got.taken, "search_engine") && a.search_engine == "brave", "the other window takes it then");

    // weaker protection waits for the focus
    a.js_blocker_enabled = false;
    a.allow_popups = true;
    a.permission_defaults = "camera";
    a.save(ini);
    got = b.take_over(false, ini);
    CHECK(n1_10a_in(got.held, "js_blocker_enabled") && n1_10a_in(got.held, "allow_popups") &&
              n1_10a_in(got.held, "permission_defaults") && got.taken.empty(),
          "weaker protection is held");
    CHECK(b.js_blocker_enabled && !b.allow_popups && b.permission_defaults == "camera,location", "held values stay");
    b.web_suggestions_enabled = false;
    b.save(ini);
    CHECK(n1_10a_line(ini, "js_blocker_enabled=0") && n1_10a_line(ini, "allow_popups=1"), "a save writes no held value back");
    got = b.take_over(true, ini);
    CHECK(n1_10a_in(got.taken, "js_blocker_enabled") && !b.js_blocker_enabled && b.allow_popups &&
              b.permission_defaults == "camera" && got.held.empty(),
          "with the focus it is taken");

    // stronger protection does not wait
    a.take_over(true, ini);
    a.js_blocker_enabled = true;
    a.permission_defaults = "camera,location";
    a.save(ini);
    got = b.take_over(false, ini);
    CHECK(b.js_blocker_enabled && b.permission_defaults == "camera,location" && got.held.empty(), "stronger is taken at once");

    // a taken value is not a change made here
    a.js_blocker_enabled = false;
    a.show_tips = true;
    a.save(ini);
    b.save(ini);
    CHECK(n1_10a_line(ini, "js_blocker_enabled=0") && n1_10a_line(ini, "show_tips=1"), "no old value comes back with a save");

    // Tor is never switched; its port follows only while Tor is off here
    b.take_over(true, ini);
    a.tor_whole_browser = true;
    a.tor_socks_port = 9150;
    a.save(ini);
    got = b.take_over(true, ini);
    CHECK(n1_10a_in(got.held, "tor_whole_browser") && !b.tor_whole_browser, "Tor is not switched on by another window");
    CHECK(b.tor_socks_port == 9150, "the port follows while Tor is off here");
    b.save(ini);
    CHECK(n1_10a_line(ini, "tor_whole_browser=1"), "a save does not switch it off for the others");
    b.tor_whole_browser = true;
    b.save(ini);
    a.tor_whole_browser = false;
    a.tor_socks_port = 9999;
    a.save(ini);
    got = b.take_over(true, ini);
    CHECK(n1_10a_in(got.held, "tor_whole_browser") && b.tor_whole_browser, "Tor is not switched off by another window");
    CHECK(n1_10a_in(got.held, "tor_socks_port") && b.tor_socks_port == 9150, "the port stays while Tor is on here");

    // own colours: taken, and removed again by a reset
    a.take_over(true, ini);
    CHECK(a.import_shared_theme("PTHEME1:Mine|#101010|#202020|#303030|#404040|#FFFFFF|#AAAAAA|#505050|#FFFFFF|#FFD400|#000000|#00E5A8|#00D4FF|#FF4D4D|0",
                                true), "test theme");
    a.save(ini);
    got = b.take_over(true, ini);
    CHECK(n1_10a_in(got.taken, "custom_theme_code") && b.has_custom_theme && b.custom_theme_label == "Mine" &&
              b.theme == horeyeus::ThemeMode::CustomShared, "own colours arrive with the theme");
    a.reset_to_defaults();
    a.save(ini);
    got = b.take_over(true, ini);
    CHECK(n1_10a_in(got.taken, "custom_theme_code") && !b.has_custom_theme, "removed colours are removed here");
    b.save(ini);
    CHECK(n1_10a_read(ini).find("custom_theme_code=") == std::string::npos, "and not written back");

    // missing, empty and unreadable files change nothing
    b.take_over(true, ini);
    const std::string kept = b.export_config_text();
    for (const std::string& broken : {std::string(), std::string("\x01\x02\x03 not a settings file\n\n"), std::string("theme\n")}) {
        std::ofstream(ini, std::ios::trunc | std::ios::binary) << broken;
        got = b.take_over(true, ini);
        CHECK(got.taken.empty() && got.held.empty() && b.export_config_text() == kept, "a broken file changes nothing");
    }
    std::filesystem::remove(ini);
    got = b.take_over(true, ini);
    CHECK(got.taken.empty() && b.export_config_text() == kept, "a missing file changes nothing");
    return 0;
}

static int n1_10a_test_effects() {
    namespace sf = horeyeus::settings_follow;
    horeyeus::UserConfig cfg;
    std::vector<std::string> keys = {"custom_theme_code", "beta_vote_id", "beta_voted"};
    std::istringstream in(cfg.export_config_text());
    for (std::string line; std::getline(in, line);) {
        const size_t eq = line.find('=');
        if (eq != std::string::npos && line[0] != '#') keys.push_back(line.substr(0, eq));
    }
    for (const std::string& key : keys)
        if (!sf::table().count(key))
            CHECK(key.rfind("beta_", 0) == 0 && sf::effects_for(key) == sf::kLook,
                  "a line in settings_follow::table() is missing for " + key);
    CHECK(keys.size() > 100, "the keys were read");
    CHECK(sf::effects_for("a_setting_of_later") == (sf::kScripts | sf::kViews | sf::kPages), "an unknown key is followed");
    CHECK(sf::effects_for("theme") & sf::kThemeCss, "theme redraws the window");
    CHECK(sf::effects_for("bookmarks_bar_mode") & sf::kBookmarksBar, "the bar follows");
    CHECK(sf::effects_for("hide_cookie_banners") & sf::kScripts, "banners need the sheets");
    CHECK(sf::effects_for("js_blocker_enabled") & sf::kJs, "the JavaScript blocker is applied");
    CHECK((sf::effects_for("aid_contrast") & sf::kViews) && (sf::effects_for("aid_skip_sites") & sf::kViews), "reading aids follow the views");
    CHECK(sf::effects_for(std::vector<std::string>{"adblock_enabled", "spell_check"}) == (sf::kFilter | sf::kSpell), "effects add up");

    CHECK(sf::reloads("perow://settings/?tab=privacy", sf::kNone, true), "an open Settings page shows every change");
    CHECK(!sf::reloads("perow://home/", sf::kNone, true) && sf::reloads("perow://home/", sf::kPages, true), "home follows its own settings");
    CHECK(!sf::reloads("perow://notes/", sf::kAllPages, true) && sf::reloads("perow://help/", sf::kAllPages, true), "a new language, but not under notes");
    CHECK(!sf::reloads("https://example.com/settings", sf::kAllPages, true), "websites are not reloaded");
    CHECK(sf::waits_for_any_field("perow://settings/") && !sf::waits_for_any_field("perow://home/"), "which pages wait");

    const std::string wait = sf::reload_unless_typing_script(true);
    CHECK(wait.find("addEventListener('blur'") != std::string::npos && wait.find("lang=") != std::string::npos,
          "the page script waits for the field and drops ?lang=");

    CHECK(sf::weaker_name("js_blocker_enabled", "1", "0") == "JavaScript blocker off", "named");
    CHECK(sf::weaker_name("js_blocker_enabled", "0", "1").empty(), "stronger is not named");
    CHECK(!sf::weaker_name("adblock_enabled", "1", "0").empty() && !sf::weaker_name("isolate_tabs", "1", "0").empty() &&
              !sf::weaker_name("strict_tracker_block_on_start", "1", "0").empty() && !sf::weaker_name("https_only", "1", "0").empty(),
          "switched off protection");
    CHECK(!sf::weaker_name("allow_popups", "0", "1").empty() && sf::weaker_name("allow_popups", "1", "0").empty(), "pop-ups allowed");
    CHECK(!sf::weaker_name("permission_defaults", "camera,location", "location").empty() &&
              sf::weaker_name("permission_defaults", "camera", "camera,location").empty(), "fewer refused permissions");
    CHECK(!sf::weaker_name("https_only_sites", "", "a.com").empty() && sf::weaker_name("https_only_sites", "a.com,b.com", "b.com").empty(),
          "one more site without a secure connection");
    CHECK(sf::weaker_name("show_tips", "1", "0").empty(), "not every switch is protection");

    const auto same = [](const std::string& s) { return s; };
    CHECK(sf::weaker_notice({"", "JavaScript blocker off"}, same) == "Changed in another window: JavaScript blocker off", "the toast");
    CHECK(sf::weaker_notice({"blocking off", "blocking off", "pop-up windows allowed"}, same) ==
              "Changed in another window: blocking off, pop-up windows allowed", "several, none twice");
    CHECK(sf::weaker_notice({"", ""}, same).empty(), "no toast without weaker protection");
    CHECK(std::string(sf::tor_notice(true)) == "Tor was turned on in another window." &&
              std::string(sf::tor_button(false)) == "Turn off here too", "Tor texts");
    return 0;
}

static int run_n1_10a_tests() {
    if (n1_10a_test_take_over() != 0) return 1;
    if (n1_10a_test_effects() != 0) return 1;
    return 0;
}
