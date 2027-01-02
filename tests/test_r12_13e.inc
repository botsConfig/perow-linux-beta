// The settings behind the new look (toolbar_choice.hpp, config.hpp): what a new profile and one from before start
// with, reading and writing the two keys, and the messages of Settings. Included by tests/test_unit_3.cpp; kRunOrder
// in tests/test_suite.cpp says when it runs.

static int run_r12_13e_tests() {
    namespace tb = horeyeus::toolbar_choice;
    using horeyeus::ThemeMode;
    using horeyeus::UserConfig;
    namespace fs = std::filesystem;

    // ---- the list ----
    CHECK(tb::sanitize("extensions,nonsense,home,home") == "home,extensions" && tb::sanitize("").empty(),
          "r12-13e: known names only, once, in order");
    CHECK(tb::sanitize(tb::kBefore) == tb::kBefore && tb::sanitize(tb::kShort) == tb::kShort && tb::sanitize(tb::kAll) == tb::kAll,
          "r12-13e: the three lists are written in order");
    CHECK(tb::shown(tb::kBefore, "home") && !tb::shown(tb::kBefore, "downloads") && !tb::shown(tb::kShort, "settings") &&
              !tb::shown("homes", "home") && !tb::shown(tb::kAll, "menu"),
          "r12-13e: which buttons are shown");
    CHECK(tb::after_message(tb::kShort, "home:1") == std::string("home,downloads,extensions") &&
              tb::after_message(tb::kShort, "extensions:0") == std::string("downloads") &&
              tb::after_message(tb::kBefore, "short:1") == std::string(tb::kShort) &&
              tb::after_message(tb::kShort, "all:1") == std::string(tb::kAll),
          "r12-13e: the messages of Settings");
    CHECK(!tb::after_message(tb::kShort, "menu:1") && !tb::after_message(tb::kShort, "home:2") &&
              !tb::after_message(tb::kShort, "home") && !tb::after_message(tb::kShort, "all:0"),
          "r12-13e: other messages change nothing");

    const fs::path root = test_tmp_path("r12-13e");
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    // ---- a new profile ----
    const auto was_light = horeyeus::g_desktop_asks_light;
    for (const bool light : {false, true}) {
        horeyeus::g_desktop_asks_light = light ? +[]() { return true; } : +[]() { return false; };
        UserConfig c;
        c.load_at_start((root / (light ? "light" : "dark") / "config.ini").string());
#ifdef __linux__
        CHECK(c.theme == (light ? ThemeMode::InkDay : ThemeMode::InkNight) && !c.quiet_strip && c.toolbar_buttons == tb::kShort,
              "r12-13e: a new profile has Ink, the tinted strip and the short toolbar");
        c.reset_to_defaults();
        CHECK(c.theme == (light ? ThemeMode::InkDay : ThemeMode::InkNight) && !c.quiet_strip && c.toolbar_buttons == tb::kShort,
              "r12-13e: a reset gives the same");
#else
        CHECK(c.theme == ThemeMode::DarkObsidian && c.toolbar_buttons == tb::kBefore, "r12-13e: elsewhere the theme stays");
#endif
    }
    horeyeus::g_desktop_asks_light = was_light;

    // ---- a profile from before ----
    for (const std::string theme : {"obsidian", "light", "emerald", "oled", "ink"}) {
        const std::string file = (root / (theme + ".ini")).string();
        std::ofstream(file) << "theme=" << theme << "\n";
        UserConfig c;
        c.load_at_start(file);
        const bool quiet = theme != "obsidian" && theme != "light";
        CHECK(c.theme_name() == theme && c.quiet_strip == quiet && c.toolbar_buttons == tb::kBefore,
              "r12-13e: a profile from before keeps theme and buttons: " + theme);
        c.save(file);
        UserConfig back;
        back.load(file);
        CHECK(back.quiet_strip == quiet && back.toolbar_buttons == tb::kBefore, "r12-13e: written and read again: " + theme);
    }

    // ---- once the key is in the file, the file counts ----
    {
        const std::string file = (root / "own.ini").string();
        std::ofstream(file) << "theme=emerald\nquiet_strip=0\ntoolbar_buttons=\n";
        UserConfig c;
        c.load(file);
        CHECK(!c.quiet_strip && c.toolbar_buttons.empty(), "r12-13e: the file's own values, an empty list too");
    }
    fs::remove_all(root, ec);
    return 0;
}
