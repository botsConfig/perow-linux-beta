// The narrow toolbar (toolbar_choice.hpp), the card of the new look (new_look.hpp) and the states line of a tab. Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says
// when it runs.
#include "../src/new_look.hpp"
#include "../src/tab_marks.hpp"

static int run_r12_13w_tests() {
    namespace tb = horeyeus::toolbar_choice;

    // ---- What gives way first ----
    CHECK(tb::hide_rank("playing") == 1 && tb::hide_rank("ai") == 2 && tb::hide_rank("passwords") == 3 && tb::hide_rank("side") == 4,
          "13w: Playing, AI, Passwords, Side panel go first, in this order");
    CHECK(tb::hide_rank("command") == 5 && tb::hide_rank("downloads") == 6 && tb::hide_rank("forward") == 7 && tb::hide_rank("home") == 8 &&
              tb::hide_rank("shield") == 9 && tb::hide_rank("extensions") == tb::kHideCount,
          "13w: then Command bar, Downloads, Forward, Home, Shield, Extensions");
    CHECK(tb::hide_rank("settings") == 0 && tb::hide_rank("back") == 0 && tb::hide_rank("reload") == 0 && tb::hide_rank("menu") == 0,
          "13w: Back, Reload, Settings and Menu stay");

    // ---- The card of the new look ----
    namespace nl = horeyeus::new_look;
    using horeyeus::ThemeMode;
    using horeyeus::UserConfig;
    {
        UserConfig old;  // as read from a config.ini without the line
        CHECK(nl::offer(old), "13w: a profile from before is asked");
        UserConfig fresh;
        fresh.apply_new_profile();
        CHECK(!nl::offer(fresh), "13w: a new profile is not asked");
        UserConfig ink;
        ink.set_theme_by_name("ink");
        CHECK(!nl::offer(ink), "13w: nobody on Ink is asked");
        UserConfig skinned;
        skinned.beta.preset = "custom";
        CHECK(skinned.beta.active() && !nl::offer(skinned), "13w: not with a reskin");
    }
    for (const char* theme : {"obsidian", "daylight", "emerald"}) {
        UserConfig cfg;
        cfg.set_theme_by_name(theme);
        cfg.quiet_strip = cfg.quiet_strip_by_default();
        const auto was_theme = cfg.theme;
        const bool was_quiet = cfg.quiet_strip, light = cfg.palette().is_light;
        const nl::Before before = nl::use(cfg);
        CHECK(cfg.theme == (light ? ThemeMode::InkDay : ThemeMode::InkNight) && !cfg.quiet_strip &&
                  cfg.toolbar_buttons == tb::kShort && !nl::offer(cfg),
              std::string("13w: Ink as light or dark, tinted, short: ") + theme);
        nl::undo(cfg, before);
        CHECK(cfg.theme == was_theme && cfg.quiet_strip == was_quiet && cfg.toolbar_buttons == tb::kBefore && !nl::offer(cfg),
              std::string("13w: Undo puts all three back and does not ask again: ") + theme);
    }
    {
        UserConfig cfg;
        nl::keep(cfg);
        UserConfig back;
        back.import_config_text(cfg.export_config_text());
        CHECK(back.new_look_asked && !nl::offer(back) && back.theme == ThemeMode::DarkObsidian, "13w: Keep mine is remembered");
    }

    // ---- The states of a tab in words ----
    {
        const auto same = [](const std::string& w) { return w; };
        horeyeus::tab_marks::State st;
        CHECK(horeyeus::tab_marks::states_line(st, same).empty(), "13w: no state, no line");
        st.tor = st.isolated = true;
        CHECK(horeyeus::tab_marks::states_line(st, same) == "Tor, Isolated" &&
                  horeyeus::tab_marks::tooltip("A", "b", st, same) == "A\nb\nTor, Isolated",
              "13w: the hover card says what the tooltip says");
    }
    return 0;
}
