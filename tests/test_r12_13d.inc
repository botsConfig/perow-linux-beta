// The colour roles in the built-in pages: the variables of page_vars_css, the accent that is never a text colour,
// and light or dark taken from the palette. Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp
// says when it runs.

static int run_r12_13d_tests() {
    using horeyeus::ThemePalette;
    using horeyeus::UserConfig;

    // ---- every variable, in a dark theme, a light one and one from before the roles ----
    {
        struct Var { const char* name; std::string ThemePalette::* member; };
        const Var vars[] = {
            {"strip", &ThemePalette::strip},     {"on-strip", &ThemePalette::on_strip},
            {"field", &ThemePalette::field},     {"tile", &ThemePalette::tile},
            {"tile-fg", &ThemePalette::tile_fg}, {"circle", &ThemePalette::circle},
            {"halo", &ThemePalette::halo},       {"accent-text", &ThemePalette::accent_text},
            {"focus", &ThemePalette::focus},
        };
        for (const char* theme : {"ink", "ink-day", "obsidian"}) {
            UserConfig cfg;
            cfg.set_theme_by_name(theme);
            const ThemePalette pal = cfg.palette();
            const std::string css = horeyeus::page_vars_css(pal);
            for (const Var& v : vars) {
                const std::string& colour = pal.*v.member;
                CHECK(colour.size() == 7 && colour[0] == '#' &&
                          css.find(std::string(";--") + v.name + ":" + colour + ";") != std::string::npos,
                      std::string("r12-13d: --") + v.name + " in " + theme);
            }
        }
    }

    // ---- the accent is for fills: no page writes text or draws an icon in it ----
    {
        // "border-color:" and "accent-color:" end in "color:" too; those are fills and stay.
        auto accent_as_text = [](const std::string& page) {
            for (const char* prop : {"color:", "fill:", "stroke:"}) {
                const std::string rule = std::string(prop) + "var(--accent)";
                for (size_t at = page.find(rule); at != std::string::npos; at = page.find(rule, at + 1))
                    if (at == 0 || page[at - 1] != '-') return true;
            }
            return false;
        };
        UserConfig cfg;
        cfg.set_theme_by_name("ink");
        horeyeus::BookmarkManager none;
        const std::pair<const char*, std::string> pages[] = {
            {"home", horeyeus::build_home_page_html(none, cfg)},
            {"settings", horeyeus::build_settings_page_html(cfg, horeyeus::ExtensionsManager(), "general")},
            {"history", horeyeus::build_history_page_html({"https://a.example/"}, cfg)},
            {"bookmarks", horeyeus::build_bookmarks_page_html(none, cfg)},
            {"downloads", horeyeus::build_downloads_page_html({}, cfg, "/srv/files")},
        };
        for (const auto& page : pages) {
            CHECK(!accent_as_text(page.second), std::string("r12-13d: no accent text on ") + page.first);
            CHECK(page.second.find("color:var(--accent-text)") != std::string::npos,
                  std::string("r12-13d: accent text on ") + page.first);
        }
    }

    // ---- Ink Day is a light theme; the server still hears the old names ----
    {
        UserConfig night, day;
        night.set_theme_by_name("ink");
        day.set_theme_by_name("ink-day");
        CHECK(horeyeus::page_vars_css(day.palette()).find("color-scheme:light") != std::string::npos &&
                  horeyeus::page_vars_css(night.palette()).find("color-scheme:dark") != std::string::npos,
              "r12-13d: the colour scheme of the Ink themes");
        CHECK(horeyeus::build_onboarding_page_html(day).find("value=\"light\" checked") != std::string::npos &&
                  horeyeus::build_onboarding_page_html(night).find("value=\"dark\" checked") != std::string::npos,
              "r12-13d: the welcome page marks Ink Day as light");
        CHECK(horeyeus::community::client_token("ink-day").find("Theme/light)") != std::string::npos &&
                  horeyeus::community::client_token("ink").find("Theme/obsidian)") != std::string::npos,
              "r12-13d: the server gets the old theme names");
    }
    return 0;
}
