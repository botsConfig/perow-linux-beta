#pragma once
// The colour roles of the frame and the built-in pages (by roman a. s. arco): the themes Ink Night and Ink Day, the
// five workspace colours with the roles computed from them, and the roles of themes that bring none of their own (old,
// custom, imported and reskin colours). Pure: no GTK.
//
// config.hpp declares what it calls from here and includes this file at its end. The two declarations of tabcolors
// below are for the case that tab_colors.hpp is the first file a program includes.

#include "config.hpp"
#include "tab_colors.hpp"

#include <string>

namespace horeyeus::tabcolors {
inline double contrast_ratio(const std::string& a, const std::string& b);
inline std::string mix_hex(const std::string& from, const std::string& to, double t);
inline std::string step_to_contrast(const std::string& from, const std::string& toward, const std::string& against, double ratio);
}  // namespace horeyeus::tabcolors

namespace horeyeus::ink {

// ==================== WORKSPACE COLOURS ====================
struct WorkspaceColour {
    const char* name;
    const char* strip_dark;
    const char* accent_dark;   // also the active tab
    const char* text_dark;     // tile_fg and accent_text; in light themes that is the accent
    const char* strip_light;
    const char* accent_light;  // also the active tab
};

inline constexpr int kWorkspaceColourCount = 5;
inline constexpr WorkspaceColour kWorkspaceColours[kWorkspaceColourCount] = {
    {"Violet", "#282541", "#6B5BF0", "#BDB5FF", "#E2DFFB", "#5546DB"},
    {"Green", "#162B26", "#12805C", "#7FDDB8", "#D3EEE3", "#0B6E4F"},
    {"Blue", "#1A2A42", "#2472D8", "#9CC8FF", "#D9E7FB", "#1D63C2"},
    {"Rose", "#3A1D2C", "#D1357A", "#FFA9C9", "#FADDE8", "#B82767"},
    {"Amber", "#33260F", "#A86200", "#FFC46B", "#F8E6C8", "#8F5200"},
};

// ==================== INK NIGHT AND INK DAY ====================
inline ThemePalette night() {
    ThemePalette p{"#131219", "#1C1B25", "#21202C", "#2A2936", "#F0EFF6", "#AAA8BC", "#353347",
                   "#F0EFF6", "#6B5BF0", "#FFFFFF", "#4ADE80", "#60A5FA", "#F87171", false};
    p.tor = "#E6CCFF";
    p.strip = "#282541";
    p.on_strip = "#F0EFF6";
    p.strip_sleep = "#B4B2C0";
    p.pill = "#3F387E";
    p.on_pill = "#F0EFF6";
    p.tab_on = "#6B5BF0";
    p.on_tab = "#FFFFFF";
    p.mark_iso = "#B5D8FF";
    p.mark_tor = "#E6CCFF";
    p.field = "#272441";
    p.circle = "#362F6F";
    p.halo = "#463C96";
    p.tile = "#2D285A";
    p.tile_fg = "#BDB5FF";
    p.accent_text = "#BDB5FF";
    p.focus = "#FFFFFF";
    p.is_ink = true;
    return p;
}

inline ThemePalette day() {
    ThemePalette p{"#F8F8FC", "#FFFFFF", "#FFFFFF", "#F0EFF8", "#1B1830", "#5B586C", "#DFDDED",
                   "#1B1830", "#5546DB", "#FFFFFF", "#1B7A2E", "#1D5FAE", "#B3261E", true};
    p.tor = "#7A2FC0";
    p.strip = "#E2DFFB";
    p.on_strip = "#1B1830";
    p.strip_sleep = "#514D66";
    p.pill = "#C6C0F5";
    p.on_pill = "#1B1830";
    p.tab_on = "#5546DB";
    p.on_tab = "#FFFFFF";
    p.mark_iso = "#1D5FAE";
    p.mark_tor = "#7A2FC0";
    p.field = "#F0EEFC";
    p.circle = "#DDDAF8";
    p.halo = "#F5F4FD";
    p.tile = "#EBE9FB";
    p.tile_fg = "#5546DB";
    p.accent_text = "#5546DB";
    p.focus = "#0E0E14";
    p.is_ink = true;
    return p;
}

// ==================== THEMES WITHOUT ROLES ====================
inline void clear_roles(ThemePalette& p) {
    for (std::string* role : {&p.strip, &p.on_strip, &p.strip_sleep, &p.pill, &p.on_pill, &p.tab_on, &p.on_tab, &p.mark_iso,
                              &p.mark_tor, &p.field, &p.circle, &p.halo, &p.tile, &p.tile_fg, &p.accent_text, &p.focus})
        role->clear();
    p.is_quiet = false;
}

// Every role from the theme's own colours. `colour` 1 to 4: the strip and what belongs to it take that workspace colour
// instead of the accent; the accent of the theme itself stays. p.tor must be set.
inline void fill_roles(ThemePalette& p, bool quiet, int colour) {
    namespace tc = horeyeus::tabcolors;
    std::string w = p.accent;
    if (colour > 0 && colour < kWorkspaceColourCount)
        w = p.is_light ? kWorkspaceColours[colour].accent_light : kWorkspaceColours[colour].accent_dark;
    p.is_quiet = quiet;
    p.strip = quiet ? p.bar : w;
    p.on_strip = quiet ? p.fg : best_text_on(w);
    p.strip_sleep = tc::step_to_contrast(tc::mix_hex(p.strip, p.on_strip, .7), p.on_strip, p.strip, 4.5);
    p.pill = quiet ? tc::mix_hex(p.bar, w, .20) : p.bar;
    p.on_pill = tc::step_to_contrast(w, p.fg, p.pill, 4.5);
    p.tab_on = quiet ? tc::step_to_contrast(w, p.fg, p.bar, 3.0)
                     : tc::step_to_contrast(p.bar, p.is_light ? "#FFFFFF" : "#000000", p.strip, 3.0);
    const std::string& first = quiet ? p.accent_fg : p.fg;
    p.on_tab = tc::contrast_ratio(first, p.tab_on) >= 4.5 ? first : best_text_on(p.tab_on);
    p.mark_iso = tc::step_to_contrast(p.info, p.on_strip, p.strip, 3.0);
    p.mark_tor = tc::step_to_contrast(p.tor, p.on_strip, p.strip, 3.0);
    p.circle = w;
    p.halo = tc::mix_hex(w, p.bg, .20);
    p.field = tc::step_to_contrast(p.bar, p.fg, p.bar, 1.15);
    p.tile = tc::mix_hex(p.bg, p.accent, .15);
    p.tile_fg = tc::step_to_contrast(p.accent, p.fg, p.tile, 4.5);
    p.accent_text = tc::step_to_contrast(p.accent, p.fg, p.card, 4.5);
    p.focus = p.is_light ? "#0E0E14" : "#FFFFFF";
}

// What with_derived_colors() calls: Ink loses its tint when `quiet`; a palette without roles gets them. A palette that
// already has roles keeps them (the pages derive a second time from what palette() gave).
inline void complete(ThemePalette& p, bool quiet) {
    if (p.is_ink) {
        if (!quiet) return;
        p.strip = p.bar;
        p.on_strip = p.fg;
        p.pill = p.card;  // the active tab keeps its fill
        p.is_quiet = true;
        return;
    }
    if (p.strip.empty()) fill_roles(p, quiet, 0);
}

// ==================== WORKSPACE COLOUR ====================
// `p` as UserConfig::palette() gives it, in the colour of a workspace (0 to 4). Index 0 (Violet) and an unknown index
// return it unchanged, so go back from another colour by starting again from the theme's palette.
inline ThemePalette with_workspace(ThemePalette p, int index) {
    namespace tc = horeyeus::tabcolors;
    if (index <= 0 || index >= kWorkspaceColourCount) return p;
    if (!p.is_ink) {
        const bool quiet = p.is_quiet;
        fill_roles(p, quiet, index);
        return p;
    }
    const WorkspaceColour& c = kWorkspaceColours[index];
    const bool light = p.is_light;
    const std::string accent = light ? c.accent_light : c.accent_dark;
    const std::string strip = light ? c.strip_light : c.strip_dark;
    const std::string white = "#FFFFFF";
    p.accent = p.tab_on = accent;
    p.tile_fg = p.accent_text = light ? accent : std::string(c.text_dark);
    if (!light) p.strip_sleep = tc::mix_hex(strip, p.fg, .70);
    if (!p.is_quiet) {
        p.strip = strip;
        p.pill = tc::mix_hex(strip, accent, light ? .20 : .35);
    }
    p.field = tc::mix_hex(light ? white : p.bar, accent, light ? .09 : .14);
    p.circle = tc::mix_hex(light ? white : p.bg, accent, light ? .20 : .40);
    p.tile = tc::mix_hex(light ? white : p.bg, accent, light ? .12 : .30);
    p.halo = tc::mix_hex(light ? white : p.bg, accent, light ? .06 : .58);
    return p;
}

}  // namespace horeyeus::ink
