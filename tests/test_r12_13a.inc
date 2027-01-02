// The colour roles (ink_colors.hpp): the values of the tables, the themes without roles of their own, and the contrast
// of every theme, tinted and quiet, in each workspace colour. Included by tests/test_unit_3.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
#include "../src/ink_colors.hpp"

static int run_r12_13a_tests() {
    namespace ink = horeyeus::ink;
    namespace tc = horeyeus::tabcolors;
    using horeyeus::ThemePalette;
    using horeyeus::UserConfig;

    // ---- Ink Night and Ink Day: the values of the table ----
    {
        struct Row { const char* role; std::string ThemePalette::* member; const char* night; const char* day; };
        const Row rows[] = {
            {"bg", &ThemePalette::bg, "#131219", "#F8F8FC"},
            {"bar", &ThemePalette::bar, "#1C1B25", "#FFFFFF"},
            {"panel", &ThemePalette::panel, "#21202C", "#FFFFFF"},
            {"card", &ThemePalette::card, "#2A2936", "#F0EFF8"},
            {"fg", &ThemePalette::fg, "#F0EFF6", "#1B1830"},
            {"muted", &ThemePalette::muted, "#AAA8BC", "#5B586C"},
            {"border", &ThemePalette::border, "#353347", "#DFDDED"},
            {"strong", &ThemePalette::strong, "#F0EFF6", "#1B1830"},
            {"accent", &ThemePalette::accent, "#6B5BF0", "#5546DB"},
            {"accent_fg", &ThemePalette::accent_fg, "#FFFFFF", "#FFFFFF"},
            {"accent_text", &ThemePalette::accent_text, "#BDB5FF", "#5546DB"},
            {"ok", &ThemePalette::ok, "#4ADE80", "#1B7A2E"},
            {"info", &ThemePalette::info, "#60A5FA", "#1D5FAE"},
            {"danger", &ThemePalette::danger, "#F87171", "#B3261E"},
            {"strip", &ThemePalette::strip, "#282541", "#E2DFFB"},
            {"on_strip", &ThemePalette::on_strip, "#F0EFF6", "#1B1830"},
            {"strip_sleep", &ThemePalette::strip_sleep, "#B4B2C0", "#514D66"},
            {"pill", &ThemePalette::pill, "#3F387E", "#C6C0F5"},
            {"on_pill", &ThemePalette::on_pill, "#F0EFF6", "#1B1830"},
            {"tab_on", &ThemePalette::tab_on, "#6B5BF0", "#5546DB"},
            {"on_tab", &ThemePalette::on_tab, "#FFFFFF", "#FFFFFF"},
            {"mark_iso", &ThemePalette::mark_iso, "#B5D8FF", "#1D5FAE"},
            {"mark_tor", &ThemePalette::mark_tor, "#E6CCFF", "#7A2FC0"},
            {"field", &ThemePalette::field, "#272441", "#F0EEFC"},
            {"circle", &ThemePalette::circle, "#362F6F", "#DDDAF8"},
            {"halo", &ThemePalette::halo, "#463C96", "#F5F4FD"},
            {"tile", &ThemePalette::tile, "#2D285A", "#EBE9FB"},
            {"tile_fg", &ThemePalette::tile_fg, "#BDB5FF", "#5546DB"},
            {"focus", &ThemePalette::focus, "#FFFFFF", "#0E0E14"},
            {"tor", &ThemePalette::tor, "#E6CCFF", "#7A2FC0"},
        };
        UserConfig night, day;
        night.set_theme_by_name("ink");
        day.set_theme_by_name("ink-day");
        CHECK(night.theme == horeyeus::ThemeMode::InkNight && static_cast<int>(night.theme) == 10 && night.theme_name() == "ink",
              "r12-13a: Ink Night is theme 10, id ink");
        CHECK(day.theme == horeyeus::ThemeMode::InkDay && static_cast<int>(day.theme) == 11 && day.theme_name() == "ink-day",
              "r12-13a: Ink Day is theme 11, id ink-day");
        const ThemePalette n = night.palette(), d = day.palette();
        CHECK(!n.is_light && d.is_light, "r12-13a: one Ink theme is dark, one light");
        for (const Row& r : rows) {
            CHECK(n.*r.member == r.night, std::string("r12-13a: Ink Night ") + r.role + " is " + n.*r.member);
            CHECK(d.*r.member == r.day, std::string("r12-13a: Ink Day ") + r.role + " is " + d.*r.member);
        }
        const auto& themes = UserConfig::all_themes();
        CHECK(themes.size() == 11 && themes[0].first == "ink" && themes[0].second == "Ink Night" &&
                  themes[1].first == "ink-day" && themes[1].second == "Ink Day",
              "r12-13a: the Ink themes are first in the list");

        // the formulas for the other colours, fed with Violet, give the Violet values of the table
        CHECK(tc::mix_hex("#282541", "#6B5BF0", .35) == "#3F387E" && tc::mix_hex("#E2DFFB", "#5546DB", .20) == "#C6C0F5" &&
                  tc::mix_hex("#1C1B25", "#6B5BF0", .14) == "#272441" && tc::mix_hex("#FFFFFF", "#5546DB", .09) == "#F0EEFC" &&
                  tc::mix_hex("#282541", "#F0EFF6", .70) == "#B4B2C0" && tc::mix_hex("#131219", "#6B5BF0", .40) == "#362F6F" &&
                  tc::mix_hex("#FFFFFF", "#5546DB", .20) == "#DDDAF8" && tc::mix_hex("#131219", "#6B5BF0", .30) == "#2D285A" &&
                  tc::mix_hex("#FFFFFF", "#5546DB", .12) == "#EBE9FB" && tc::mix_hex("#131219", "#6B5BF0", .58) == "#463C96" &&
                  tc::mix_hex("#FFFFFF", "#5546DB", .06) == "#F5F4FD",
              "r12-13a: the computed roles of Violet");

        // ---- the five workspace colours ----
        struct Colour { const char* name; const char* strip; const char* accent; const char* text; const char* strip_light;
                        const char* accent_light; };
        const Colour colours[] = {
            {"Violet", "#282541", "#6B5BF0", "#BDB5FF", "#E2DFFB", "#5546DB"},
            {"Green", "#162B26", "#12805C", "#7FDDB8", "#D3EEE3", "#0B6E4F"},
            {"Blue", "#1A2A42", "#2472D8", "#9CC8FF", "#D9E7FB", "#1D63C2"},
            {"Rose", "#3A1D2C", "#D1357A", "#FFA9C9", "#FADDE8", "#B82767"},
            {"Amber", "#33260F", "#A86200", "#FFC46B", "#F8E6C8", "#8F5200"},
        };
        CHECK(ink::kWorkspaceColourCount == 5, "r12-13a: five workspace colours");
        for (int i = 0; i < 5; ++i) {
            const Colour& c = colours[i];
            const ink::WorkspaceColour& have = ink::kWorkspaceColours[i];
            CHECK(std::string(have.name) == c.name && std::string(have.strip_dark) == c.strip &&
                      std::string(have.accent_dark) == c.accent && std::string(have.text_dark) == c.text &&
                      std::string(have.strip_light) == c.strip_light && std::string(have.accent_light) == c.accent_light,
                  std::string("r12-13a: the workspace colour ") + c.name);
            if (i == 0) continue;
            const ThemePalette wn = ink::with_workspace(n, i), wd = ink::with_workspace(d, i);
            CHECK(wn.strip == c.strip && wn.accent == c.accent && wn.tab_on == c.accent && wn.tile_fg == c.text &&
                      wn.accent_text == c.text,
                  std::string("r12-13a: Ink Night takes ") + c.name);
            CHECK(wd.strip == c.strip_light && wd.accent == c.accent_light && wd.tab_on == c.accent_light &&
                      wd.tile_fg == c.accent_light && wd.accent_text == c.accent_light,
                  std::string("r12-13a: Ink Day takes ") + c.name);
            CHECK(wn.pill == tc::mix_hex(c.strip, c.accent, .35) && wn.field == tc::mix_hex(n.bar, c.accent, .14) &&
                      wn.strip_sleep == tc::mix_hex(c.strip, n.fg, .70) && wn.circle == tc::mix_hex(n.bg, c.accent, .40) &&
                      wn.tile == tc::mix_hex(n.bg, c.accent, .30) && wn.halo == tc::mix_hex(n.bg, c.accent, .58),
                  std::string("r12-13a: Ink Night computes the rest of ") + c.name);
            CHECK(wd.pill == tc::mix_hex(c.strip_light, c.accent_light, .20) &&
                      wd.field == tc::mix_hex("#FFFFFF", c.accent_light, .09) && wd.strip_sleep == "#514D66" &&
                      wd.circle == tc::mix_hex("#FFFFFF", c.accent_light, .20) &&
                      wd.tile == tc::mix_hex("#FFFFFF", c.accent_light, .12) &&
                      wd.halo == tc::mix_hex("#FFFFFF", c.accent_light, .06),
                  std::string("r12-13a: Ink Day computes the rest of ") + c.name);
            UserConfig of_window = night;
            of_window.workspace_color = i;
            CHECK(of_window.palette().accent == c.accent && of_window.palette().strip == c.strip,
                  "r12-13a: palette() follows the colour of the window");
        }
        for (const int i : {0, -1, 5})
            CHECK(ink::with_workspace(n, i).accent == n.accent && ink::with_workspace(n, i).strip == n.strip,
                  "r12-13a: index 0 and unknown indexes change nothing");

        // ---- quiet strip ----
        night.quiet_strip = day.quiet_strip = true;
        for (const UserConfig* c : {&night, &day}) {
            const ThemePalette q = c->palette();
            CHECK(q.strip == q.bar && q.on_strip == q.fg && q.pill == q.card && q.tab_on == q.accent,
                  "r12-13a: Ink with a quiet strip");
        }
    }

    // ---- a theme without roles, and imported colours ----
    {
        UserConfig cfg;
        cfg.set_theme_by_name("obsidian");
        const ThemePalette t = cfg.palette();
        CHECK(t.strip == t.accent && t.pill == t.bar && t.circle == t.accent && t.halo == tc::mix_hex(t.accent, t.bg, .20) &&
                  t.tile == tc::mix_hex(t.bg, t.accent, .15) && t.focus == "#FFFFFF",
              "r12-13a: an old theme has a tinted strip");
        cfg.quiet_strip = true;
        const ThemePalette q = cfg.palette();
        CHECK(q.strip == q.bar && q.on_strip == q.fg && q.pill == tc::mix_hex(q.bar, q.accent, .20),
              "r12-13a: an old theme with a quiet strip");
        CHECK(horeyeus::with_derived_colors(q).strip == q.bar, "r12-13a: deriving again keeps the quiet strip");
        cfg.quiet_strip = false;
        cfg.workspace_color = 2;
        const ThemePalette w = cfg.palette();
        CHECK(w.accent == t.accent && w.accent_text == t.accent_text && w.tile == t.tile && w.strip == "#2472D8" &&
                  w.circle == "#2472D8" && w.halo == tc::mix_hex("#2472D8", t.bg, .20),
              "r12-13a: in an old theme only the strip and what is on it takes the workspace colour");

        UserConfig imported;
        CHECK(imported.import_shared_theme(cfg.export_preset_share_code("light")), "r12-13a: colours import");
        CHECK(imported.palette().strip == imported.palette().accent, "r12-13a: imported colours are tinted");
        imported.quiet_strip = true;
        CHECK(imported.palette().strip == imported.palette().bar, "r12-13a: the quiet strip reaches imported colours");
    }

    // ---- the switch is saved, the colour of the window is not ----
    {
        UserConfig cfg;
        CHECK(!cfg.quiet_strip && cfg.workspace_color == 0, "r12-13a: tinted and Violet by default");
        cfg.quiet_strip = true;
        cfg.workspace_color = 3;
        UserConfig back;
        back.import_config_text(cfg.export_config_text());
        CHECK(back.quiet_strip && back.workspace_color == 0, "r12-13a: only the quiet strip is saved");
        CHECK(cfg.export_config_text().find("workspace_color") == std::string::npos, "r12-13a: no line for the window colour");
    }

    // ---- going through the themes ----
    {
        UserConfig cfg;
        CHECK(cfg.import_shared_theme(cfg.export_preset_share_code("oled")), "r12-13a: a custom theme to cycle through");
        std::set<std::string> seen;
        cfg.set_theme_by_name("ink");
        for (int i = 0; i < 12; ++i) {
            seen.insert(cfg.theme_name());
            cfg.cycle_theme();
        }
        CHECK(seen.size() == 12 && seen.count("custom") && cfg.theme_name() == "ink",
              "r12-13a: cycling goes over all themes and then the custom one");
        cfg.set_theme_by_name("custom");
        cfg.cycle_theme();
        CHECK(cfg.theme_name() == "ink", "r12-13a: after the custom theme comes the first of the list");
    }

    // ---- contrast: every theme and three imported ones, tinted and quiet, in every workspace colour ----
    {
        std::vector<std::pair<std::string, UserConfig>> configs;
        for (const auto& [key, label] : UserConfig::all_themes()) {
            UserConfig c;
            c.set_theme_by_name(key);
            configs.emplace_back(key, c);
        }
        const auto own = [&](const std::string& name, const ThemePalette& p) {
            UserConfig c;
            const bool ok = c.import_shared_theme(UserConfig::export_theme_share_code_for_palette(name, p));
            if (ok) configs.emplace_back(name, c);
        };
        // one grey for everything; a yellow accent; a light one
        own("equal", {"#404040", "#404040", "#404040", "#404040", "#404040", "#404040", "#404040", "#404040", "#404040",
                      "#404040", "#404040", "#404040", "#404040", false});
        own("yellow", {"#101010", "#181818", "#1C1C1C", "#222222", "#F2F2F2", "#B0B0B0", "#333333", "#F2F2F2", "#FFD400",
                       "#000000", "#00E5A8", "#00D4FF", "#FF4D4D", false});
        own("day", {"#FAFAFA", "#FFFFFF", "#FFFFFF", "#F0F0F0", "#111111", "#555555", "#DDDDDD", "#111111", "#0A66C2",
                    "#FFFFFF", "#006B4B", "#0A66C2", "#C62828", true});
        CHECK(configs.size() == 14, "r12-13a: 11 themes and 3 imported ones");

        std::set<std::string> printed;
        for (auto& entry : configs) {
            const std::string& name = entry.first;
            UserConfig& cfg = entry.second;
            for (const bool quiet : {false, true}) {
                for (int colour = 0; colour < ink::kWorkspaceColourCount; ++colour) {
                    cfg.quiet_strip = quiet;
                    cfg.workspace_color = colour;
                    const ThemePalette p = cfg.palette();
                    std::string bad;
                    // `theirs`: both colours are the theme's own, so it reads like this without the roles too
                    const auto need = [&](const std::string& what, const std::string& ink_colour, const std::string& ground,
                                          double ratio, bool theirs = false) {
                        const double have = tc::contrast_ratio(ink_colour, ground);
                        if (have >= ratio) return;
                        const std::string line = what + " " + ink_colour + " on " + ground + " = " + std::to_string(have);
                        if (theirs && !p.is_ink) {
                            if (printed.insert(name + line).second)
                                std::cout << "[note] r12-13a: " << name << ": " << line << " (the theme's own colours)\n";
                            return;
                        }
                        bad += " " + line + ";";
                    };
                    const std::pair<const char*, const std::string*> grounds[] = {
                        {"bg", &p.bg}, {"bar", &p.bar}, {"panel", &p.panel}, {"card", &p.card}};
                    for (const auto& [ground, value] : grounds) {
                        need(std::string("fg/") + ground, p.fg, *value, 4.5, true);
                        need(std::string("muted/") + ground, p.muted, *value, 4.5, true);
                        need(std::string("accent_text/") + ground, p.accent_text, *value, 4.5);
                        need(std::string("focus/") + ground, p.focus, *value, 3.0);
                    }
                    need("on_strip", p.on_strip, p.strip, 4.5, quiet);  // quiet: the theme's fg on its bar
                    need("strip_sleep", p.strip_sleep, p.strip, 4.5);
                    need("on_pill", p.on_pill, p.pill, 4.5);
                    need("on_tab", p.on_tab, p.tab_on, 4.5);
                    need("tile_fg", p.tile_fg, p.tile, 4.5);
                    need("accent_fg", p.accent_fg, p.accent, 4.5, true);
                    need("mark_iso", p.mark_iso, p.strip, 3.0);
                    need("mark_tor", p.mark_tor, p.strip, 3.0);
                    need("tab_on/strip", p.tab_on, p.strip, 3.0);
                    CHECK(bad.empty(), "r12-13a: " + name + (quiet ? " quiet " : " tinted ") + std::to_string(colour) + ":" + bad);
                }
            }
        }
    }
    return 0;
}
