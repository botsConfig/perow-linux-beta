// The parts of the window frame as CSS (gtk_theme_css.hpp): every part with its values in a dark, a light and an old
// theme, the corner styles over them, and the accent of Ink Night never as the colour of a text, an icon or a caret.
// Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/ink_colors.hpp"
#if defined(__linux__)
#include "../src/gtk_theme_css.hpp"
#endif

static int run_r12_13c_tests() {
#if defined(__linux__)  // the style sheet of the GTK window
    namespace tc = horeyeus::tabcolors;
    namespace beta = horeyeus::beta;
    using horeyeus::ThemePalette;
    using horeyeus::UserConfig;

    const auto has = [](const std::string& css, const std::string& rule) { return css.find(rule) != std::string::npos; };
    // the whole rule of a selector that stands at the start of a line
    const auto rule = [](const std::string& css, const std::string& selector) {
        const size_t at = css.find("\n" + selector + " {");
        return at == std::string::npos ? std::string() : css.substr(at + 1, css.find('}', at) - at);
    };
    const auto themed = [](const std::string& id) {
        UserConfig c;
        c.set_theme_by_name(id);
        c.ui_scale = 1.0;
        return c;
    };

    // ---- every part, in a dark, a light and an old theme ----
    for (const std::string id : {"ink", "ink-day", "obsidian"}) {
        const UserConfig cfg = themed(id);
        const ThemePalette p = cfg.palette();
        const std::string css = horeyeus::build_theme_css(cfg);
        std::vector<std::string> lines = {
            ".plain-btn.main-btn, .plain-btn.soft-btn { background-image: none; font-weight: 600; min-height: 36px; padding: 0px 16px; "
                "border: none; border-radius: 999px; -gtk-outline-radius: 999px; }",
            ".plain-btn.main-btn { background-color: " + p.accent + "; color: " + p.accent_fg + "; }",
            ".plain-btn.main-btn:hover { background-color: " + tc::mix_hex(p.accent, p.accent_fg, .10) + "; }",
            ".plain-btn.main-btn:active { background-color: " + tc::mix_hex(p.accent, p.accent_fg, .18) + "; }",
            ".plain-btn.soft-btn { background-color: " + p.card + "; color: " + p.fg + "; }",
            ".plain-btn.soft-btn:hover { background-color: " + p.border + "; }",
            ".plain-btn.main-btn:disabled, .plain-btn.soft-btn:disabled { background-color: " + p.card + "; color: " + p.muted + "; }",
            "\n#site-bar { background-color: " + p.bar + "; color: " + p.fg + "; border: none; padding: 8px 12px; min-height: 36px; }",
            "#site-bar .icon, #site-bar .icon-sm { min-width: 20px; min-height: 20px; }",
            "#site-bar-lbl { color: " + p.fg + "; font-weight: 500; font-size: 13px; }",
            "\n#page-question { background-color: " + p.panel + "; color: " + p.fg + "; border: none; border-radius: 12px; padding: 16px; "
                "margin: 16px; box-shadow: 0px 8px 24px rgba(0,0,0,0.35); }",
            "#page-question-title { font-weight: 700; font-size: 14px; }",
            "\npopover.menu-popover { background-color: " + p.panel + "; color: " + p.fg + "; border: 1px solid " + (p.is_light ? p.border : p.panel) +
                "; border-radius: 12px; padding: 8px; box-shadow: 0px 2px 6px rgba(0,0,0,.35); }",
            "\n.menu-row { background-color: transparent; background-image: none; color: " + p.fg +
                "; border: none; border-radius: 8px; padding: 0px 12px; min-height: 38px; }",
            ".menu-row:hover { background-color: " + p.card + "; }",
            ".menu-row .icon, .menu-row .icon-sm { color: " + p.muted + "; min-width: 18px; min-height: 18px; }",
            ".menu-row label { font-size: 13px; font-weight: 400; }",
            "\n.ws-pill { background-color: " + p.pill + "; background-image: none; color: " + p.on_pill +
                "; font-size: 13px; font-weight: 700; min-height: 32px; padding: 0px 12px; border: none; border-radius: 999px; "
                "-gtk-outline-radius: 999px; }",
            "\n.ws-dot { min-width: 28px; min-height: 28px; padding: 0px; background-image: none; color: #FFFFFF; border: none; "
                "border-radius: 999px; -gtk-outline-radius: 999px; }",
            ".ws-dot.ws-chosen, .ws-dot:checked { box-shadow: 0px 0px 0px 2px " + p.strip + ", 0px 0px 0px 4px " + p.on_strip + "; }",
            ".plain-btn:focus, .menu-row:focus, #playing-pop .menu-row:focus, popover.menu-popover combobox button:focus, "
                "#site-bar-noask:focus, #toast-bar button:focus, #page-question checkbutton:focus { outline: 2px solid " +
                p.focus + "; outline-offset: 1px; }",
            ".plain-btn.main-btn:focus { outline: 2px solid " + p.accent_fg + "; outline-offset: -4px; }",
            ".plain-btn.bm-active:focus { outline: 2px solid " + p.accent_fg + "; outline-offset: -4px; }",
            ".ws-pill:focus { outline: 2px solid " + p.on_strip + "; outline-offset: 1px; }",
            ".ws-dot:focus { outline: 2px solid #FFFFFF; outline-offset: -4px; }",
            "entry:focus { box-shadow: 0px 0px 0px 2px " + p.focus + "; }",
        };
        for (int i = 0; i < 5; ++i) {
            const auto& w = horeyeus::ink::kWorkspaceColours[i];
            lines.push_back(".ws-dot.ws-" + std::to_string(i) + " { background-color: " + (p.is_light ? w.accent_light : w.accent_dark) + "; }");
        }
        for (const std::string& line : lines) CHECK(has(css, line), "r12-13c: " + id + " lacks " + line);

        // the accent as text, icon and caret
        CHECK(has(css, ".icon-btn.panel-active, .icon-btn.dl-active { background-color: " + p.card + "; color: " + p.accent_text + "; }"),
              "r12-13c: " + id + " accent text of an open panel's button");
        CHECK(has(css, ".suggest-row.suggest-sel .icon-sm { color: " + p.accent_text + "; }"), "r12-13c: " + id + " accent icon of a suggestion");
        for (const char* selector : {".tab-pin", "#switch-title", "#cmd-prefix"})
            CHECK(has(rule(css, selector), "{ color: " + p.accent_text + ";"), "r12-13c: " + id + " accent text of " + selector);
        size_t carets = 0;
        for (size_t at = css.find("caret-color: "); at != std::string::npos; at = css.find("caret-color: ", at + 1), ++carets)
            CHECK(css.compare(at + 13, 7, p.accent_text) == 0, "r12-13c: " + id + " a caret is not in accent_text");
        CHECK(carets == 5, "r12-13c: " + id + " five carets");
    }

    // ---- the numbers of Ink Night as they stand ----
    {
        const std::string css = horeyeus::build_theme_css(themed("ink"));
        CHECK(has(css, ".plain-btn.main-btn { background-color: #6B5BF0; color: #FFFFFF; }") &&
                  has(css, ".plain-btn.soft-btn { background-color: #2A2936; color: #F0EFF6; }") &&
                  has(css, ".plain-btn.soft-btn:hover { background-color: #353347; }") && has(css, ".ws-pill { background-color: #3F387E;") &&
                  has(css, ".ws-dot.ws-1 { background-color: #12805C; }") &&
                  has(css, "entry:focus { box-shadow: 0px 0px 0px 2px #FFFFFF; }"),
              "r12-13c: Ink Night");
    }

    // ---- sizes follow the interface size ----
    {
        UserConfig cfg = themed("ink");
        cfg.ui_scale = 1.5;
        const std::string css = horeyeus::build_theme_css(cfg);
        CHECK(has(rule(css, ".menu-row"), "padding: 0px 18px; min-height: 57px;") && has(rule(css, "#page-question"), "margin: 28px;") &&
                  has(rule(css, "#site-bar"), "padding: 12px 18px; min-height: 54px;") &&
                  has(rule(css, ".ws-dot"), "min-width: 42px;") && has(css, "outline-offset: -6px;"),
              "r12-13c: the parts at 150 percent");
    }

    // ---- the corner styles come last and win ----
    for (const auto& style : {std::string("square"), std::string("angle-l"), std::string("round")}) {
        UserConfig cfg = themed("ink");
        cfg.corner_style = style;
        const std::string css = horeyeus::build_theme_css(cfg);
        const std::string corners = horeyeus::corners::gtk_css(style, 1.0);
        CHECK(css.size() > corners.size() && css.compare(css.size() - corners.size(), corners.size(), corners) == 0,
              "r12-13c: the corner rules are the last, " + style);
        const std::string parts = ".plain-btn.main-btn, .plain-btn.soft-btn, .menu-row, .ws-pill, .ws-dot, #page-question { border-radius: ";
        const std::string r = style == "square" ? "0px" : "4px";
        if (style == "round")
            CHECK(!has(corners, parts) && !has(corners, ".tab-item"), "r12-13c: round keeps the radius of the parts and the tabs");
        else
            CHECK(has(corners, parts + r + "; -gtk-outline-radius: " + r + "; }"), "r12-13c: " + style + " wins over the parts");
    }

    // ---- the accent of Ink Night is never a text, icon, caret or ring colour, in any workspace colour and tab look ----
    for (const char* look : {"classic", "folder", "underline", "pill", "bracket", "indicator"}) {
        for (int colour = 0; colour < horeyeus::ink::kWorkspaceColourCount; ++colour) {
            UserConfig cfg = themed("ink");
            cfg.workspace_color = colour;
            if (std::string(look) != "classic") CHECK(cfg.beta.set(beta::kTabStyle, look), std::string("r12-13c: tab look ") + look);
            const std::string accent = cfg.palette().accent;
            const std::string css = horeyeus::build_theme_css(cfg);
            std::string bad;
            for (size_t at = css.find("color: " + accent); at != std::string::npos; at = css.find("color: " + accent, at + 1)) {
                size_t from = at;
                while (from > 0 && (css[from - 1] == '-' || (css[from - 1] >= 'a' && css[from - 1] <= 'z'))) --from;
                const std::string property = css.substr(from, at + 5 - from);
                if (property == "color" || property == "caret-color" || property == "outline-color")
                    bad += " " + css.substr(css.rfind('\n', at) + 1, 60);
            }
            CHECK(bad.empty() && !has(css, "solid " + accent + "; outline-offset"),
                  std::string("r12-13c: the plain accent as text, ") + look + " " + std::to_string(colour) + ":" + bad);
        }
    }
#endif
    return 0;
}
