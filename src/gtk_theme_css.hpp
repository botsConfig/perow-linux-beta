#pragma once
// The GTK3 theme CSS of the Linux window (and the web address test that stood with it). Included by browser_ui.cpp only.

#include "beta_layouts.hpp"
#include "config.hpp"
#include "corner_style.hpp"
#include "gtk_webkit_abi.hpp"
#include "ink_colors.hpp"
#include "page_finish.hpp"
#include "tab_colors.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>

namespace horeyeus {

[[maybe_unused]] static bool is_web_uri(const std::string& uri) {
    return uri.rfind("http://", 0) == 0 || uri.rfind("https://", 0) == 0;
}

// ==================== THEME CSS BUILDERS ====================
// A reskin or beta tab style that draws the tabs itself. It keeps the strip and tabs it was written against.
inline bool own_tab_look(const UserConfig& cfg) {
    const std::string style = cfg.beta.get(beta::kTabStyle);
    return (beta::dev_enabled() || cfg.beta.active()) && !style.empty() && style != "classic";
}

// Reskin / developer beta layouts: tab look, placement-aware tab-bar chrome and density. Only emitted
// for an active installed reskin (or HOREYEUS_DEV=1) and only for non-classic values, so the
// Original look's CSS stays byte-identical.
template <typename Px>
inline std::string build_beta_css(const UserConfig& cfg, const ThemePalette& pal, const tabcolors::TabColors& tc, Px px) {
    const std::string style = cfg.beta.get(beta::kTabStyle);
    const std::string pos = cfg.beta.get(beta::kTabPosition);
    const std::string density = cfg.beta.get(beta::kDensity);
    const std::string& bar = pal.bar;
    const std::string& panel = pal.panel;
    const std::string& fg = pal.fg;
    const std::string& border = pal.border;
    const std::string& accent = pal.accent;
    const std::string& accent_fg = pal.accent_fg;
    const std::string& info = pal.info;
    const std::string& ok = pal.ok;
    const std::string& tor = pal.tor;
    // Every state selector the classic rules use, so a style fully replaces the classic borders.
    const std::string all_states =
        ".tab-item, .tab-item.tab-active, .tab-item.tab-split, .tab-item.tab-iso, .tab-item.tab-tor";
    std::ostringstream c;

    // The default tab look (pill row, accent indicator, status dot) must not leak into a saved tab style:
    // reset to the classic base the style rules below were written against.
    if (!style.empty() && style != "classic") {
        c << all_states << " { border: 1px solid transparent; border-bottom: none; margin: 0px 2px 0px 0px; box-shadow: none; min-height: 0px;"
          << " border-radius: " << px(8) << "px " << px(8) << "px 0px 0px; }\n"
          << ".tab-item .tab-dot, .tab-item.tab-iso .tab-dot, .tab-item.tab-tor .tab-dot, .tab-item.tab-split .tab-dot"
          << " { min-width: 0px; margin: 0px; background-color: transparent; }\n";
    }
    if (style == "folder") {
        const bool flip = (pos == "bottom");
        const std::string radius = flip ? ("0px 0px " + std::to_string(px(10)) + "px " + std::to_string(px(10)) + "px")
                                        : (std::to_string(px(10)) + "px " + std::to_string(px(10)) + "px 0px 0px");
        const char* open_side = flip ? "border-top" : "border-bottom";
        const char* edge_side = flip ? "border-bottom" : "border-top";
        const bool closed = (pos == "left" || pos == "inline");  // no toolbar edge to merge into: outline all sides
        c << all_states << " { border-radius: " << (closed ? std::to_string(px(8)) + "px" : radius) << "; background-color: " << tc.fill
          << "; border: 1px solid " << tc.line << "; margin-right: " << px(2) << "px; }\n";
        if (!closed) c << all_states << " { " << open_side << ": none; }\n";
        c << ".tab-item.tab-active { background-color: " << (closed ? tc.active : bar) << "; border-color: " << accent << "; "
          << edge_side << ": 2px solid " << accent << "; }\n"
          << ".tab-item.tab-iso { " << edge_side << ": 2px solid " << info << "; }\n"
          << ".tab-item.tab-tor { " << edge_side << ": 2px solid " << tor << "; }\n"
          << ".tab-item.tab-split { " << edge_side << ": 2px solid " << ok << "; }\n";
        if (pos == "top") c << "#tab-bar { border-bottom: none; padding-top: " << px(5) << "px; }\n";
    } else if (style == "underline") {
        c << all_states << " { background-color: " << tc.fill << "; border: none; border-bottom: 2px solid " << tc.line << "; margin-right: "
          << px(6) << "px; }\n"
          << ".tab-item.tab-iso { border-bottom-color: " << info << "; box-shadow: inset 0px -2px 0px 0px " << info << "; }\n"
          << ".tab-item.tab-tor { border-bottom-color: " << tor << "; box-shadow: inset 0px -2px 0px 0px " << tor << "; }\n"
          << ".tab-item.tab-split { border-bottom-color: " << ok << "; box-shadow: inset 0px -2px 0px 0px " << ok << "; }\n"
          << ".tab-item.tab-active { background-color: " << tc.active << "; border-bottom: 2px solid " << accent << "; }\n"
          << ".tab-item.tab-active .tab-btn { color: " << fg << "; }\n";
    } else if (style == "pill") {
        c << all_states << " { border-radius: 999px; background-color: " << tc.fill << "; border: 1px solid " << tc.line
          << "; margin: " << px(3) << "px " << px(4) << "px " << px(3) << "px 0px; padding: 0px " << px(4) << "px; }\n"
          << ".tab-item.tab-iso { border-color: " << info << "; box-shadow: inset 0px 0px 0px 1px " << info << "; }\n"
          << ".tab-item.tab-tor { border-color: " << tor << "; box-shadow: inset 0px 0px 0px 1px " << tor << "; }\n"
          << ".tab-item.tab-split { border-color: " << ok << "; box-shadow: inset 0px 0px 0px 1px " << ok << "; }\n"
          << ".tab-item.tab-active { background-color: " << accent << "; border-color: " << accent << "; }\n"
          << ".tab-item.tab-active .tab-btn, .tab-item.tab-active .tab-close, .tab-item.tab-active .tab-mute { color: " << accent_fg << "; }\n"
          << ".tab-close, .tab-mute { border-radius: 999px; }\n";
    } else if (style == "bracket") {
        c << all_states << " { border-radius: 0px; background-color: " << tc.fill << "; border: 1px solid " << tc.line << "; margin-right: "
          << px(4) << "px; }\n"
          << ".tab-btn, .tab-btn label { font-family: 'JetBrains Mono', 'DejaVu Sans Mono', monospace; font-size: " << px(11)
          << "px; letter-spacing: 1px; }\n"
          << ".tab-item.tab-iso { border-bottom: 1px solid " << info << "; box-shadow: inset 0px -2px 0px 0px " << info << "; }\n"
          << ".tab-item.tab-tor { border-bottom: 1px solid " << tor << "; box-shadow: inset 0px -2px 0px 0px " << tor << "; }\n"
          << ".tab-item.tab-split { border-bottom: 1px solid " << ok << "; box-shadow: inset 0px -2px 0px 0px " << ok << "; }\n"
          << ".tab-item.tab-active { background-color: " << tc.active << "; border-left: 1px solid " << accent
          << "; border-right: 1px solid " << accent << "; border-top: 1px solid " << accent << "; }\n"
          << ".tab-item.tab-active .tab-btn { color: " << tc.accent_text << "; }\n";
    } else if (style == "indicator") {
        c << all_states << " { border-radius: 0px; background-color: " << tc.fill << "; border: 1px solid " << tc.line << "; border-left: 3px solid "
          << tc.line << "; margin: 0px " << px(2) << "px " << px(1) << "px 0px; }\n"
          << ".tab-item.tab-iso { border-left-color: " << info << "; box-shadow: inset 2px 0px 0px 0px " << info << "; }\n"
          << ".tab-item.tab-tor { border-left-color: " << tor << "; box-shadow: inset 2px 0px 0px 0px " << tor << "; }\n"
          << ".tab-item.tab-split { border-left-color: " << ok << "; box-shadow: inset 2px 0px 0px 0px " << ok << "; }\n"
          << ".tab-item.tab-active { background-color: " << tc.active << "; border-color: " << accent << "; }\n"
          << ".tab-item.tab-active .tab-btn { color: " << fg << "; }\n";
    }

    // Placement-aware tab-bar chrome. Without a tab style of its own it is part of build_strip_css().
    if (!own_tab_look(cfg)) {
    } else if (pos == "bottom") {
        c << "#tab-bar.tabs-bottom { border-bottom: none; border-top: 1px solid " << border << "; padding: 0px " << px(4) << "px "
          << px(2) << "px " << px(4) << "px; }\n";
        if (style == "classic") {
            c << "#tab-bar.tabs-bottom .tab-item.tab-active { box-shadow: inset 0px 2px 0px 0px " << accent << "; }\n";
        }
    } else if (pos == "left") {
        c << "#tab-bar.tabs-left { background-color: " << panel << "; border-bottom: none; border-right: 1px solid " << border
          << "; padding: " << px(6) << "px " << px(4) << "px; }\n"
          << "#tab-bar.tabs-left .tab-btn { padding-top: " << px(6) << "px; padding-bottom: " << px(6) << "px; }\n";
        // Pill brings its own vertical margins; every other look needs a gap between stacked tabs.
        if (style != "pill") c << "#tab-bar.tabs-left .tab-item { margin: 0px 0px " << px(2) << "px 0px; }\n";
        if (style == "classic")
            c << "#tab-bar.tabs-left .tab-item.tab-active { box-shadow: inset 2px 0px 0px 0px " << accent << "; }\n";
    } else if (pos == "inline") {
        c << "#tab-bar.tabs-inline { background-color: transparent; border: none; padding: 0px; }\n"
          << "#tab-bar.tabs-inline .tab-btn { padding-top: " << px(3) << "px; padding-bottom: " << px(3) << "px; }\n";
    }

    if (density == "compact") {
        c << "#tab-bar { padding-top: " << px(1) << "px; }\n"
          << ".tab-btn { padding: " << px(3) << "px " << px(6) << "px; min-height: " << px(17) << "px; }\n"
          << ".tab-close { padding: " << px(1) << "px " << px(4) << "px; min-width: " << px(14) << "px; min-height: " << px(14) << "px; }\n"
          << ".tab-mute { padding: " << px(1) << "px " << px(2) << "px; min-width: " << px(14) << "px; min-height: " << px(14) << "px; }\n"
          << "#home-bar { padding: " << px(3) << "px " << px(4) << "px; }\n"
          << ".plain-btn, .icon-btn, #downloads-btn, #share-btn, #menu-btn { padding: " << px(3) << "px " << px(6) << "px; min-height: " << px(18)
          << "px; }\n"
          << "#privacy-btn, #sec-badge { padding: " << px(2) << "px " << px(5) << "px; }\n"
          << "#url-entry { padding: " << px(3) << "px " << px(7) << "px; min-height: " << px(18) << "px; }\n";
    } else if (density == "comfortable") {
        c << ".tab-btn { padding: " << px(7) << "px " << px(11) << "px; min-height: " << px(31) << "px; }\n"
          << ".tab-close { padding: " << px(3) << "px " << px(8) << "px; min-width: " << px(26) << "px; min-height: " << px(26) << "px; }\n"
          << ".tab-mute { padding: " << px(3) << "px " << px(4) << "px; min-width: " << px(26) << "px; min-height: " << px(26) << "px; }\n"
          << "#home-bar { padding: " << px(7) << "px " << px(8) << "px; }\n"
          << ".plain-btn, .icon-btn, #downloads-btn, #share-btn, #menu-btn { padding: " << px(6) << "px " << px(11) << "px; min-height: "
          << px(34) << "px; min-width: " << px(34) << "px; }\n"
          << "#privacy-btn, #sec-badge { padding: " << px(5) << "px " << px(9) << "px; }\n"
          << "#url-entry { padding: " << px(6) << "px " << px(13) << "px; min-height: " << px(34) << "px; }\n";
    }
    return c.str();
}

// Reduced motion: GTK's own animation switch (gtk-enable-animations, which follows the desktop's "reduce
// motion" setting), or HOREYEUS_REDUCE_MOTION=1. When off, the theme emits `transition: none` everywhere.
inline bool animations_enabled() {
    if (const char* e = std::getenv("HOREYEUS_REDUCE_MOTION")) {
        if (e[0] == '1') return false;
    }
    gboolean on = 1;
    if (GtkSettings* s = gtk_settings_get_default()) g_object_get(s, "gtk-enable-animations", &on, nullptr);
    return on != 0;
}

// The parts of the window frame that the other items of the release build with, by their class or name. CSS of GTK 3
// has no gap, no wrapping and no order of children: what is said about those at a part is for the code that builds the
// widgets. The parts that had rules already (.menu-popover, .menu-row, #site-bar, #page-question) have them in
// build_theme_css(), where they were. This goes in after the rules of .plain-btn, whose ties it has to win.
template <typename Px>
inline std::string build_part_css(const ThemePalette& pal, Px px) {
    std::ostringstream c;
    // Main and second button: .plain-btn.main-btn, .plain-btn.soft-btn.
    c << ".plain-btn.main-btn, .plain-btn.soft-btn { background-image: none; font-weight: 600; min-height: " << px(36) << "px; padding: 0px "
      << px(16) << "px; border: none; border-radius: 999px; -gtk-outline-radius: 999px; }\n"
      << ".plain-btn.main-btn { background-color: " << pal.accent << "; color: " << pal.accent_fg << "; }\n"
      << ".plain-btn.main-btn:hover { background-color: " << tabcolors::mix_hex(pal.accent, pal.accent_fg, .10) << "; }\n"
      << ".plain-btn.main-btn:active { background-color: " << tabcolors::mix_hex(pal.accent, pal.accent_fg, .18) << "; }\n"
      << ".plain-btn.soft-btn { background-color: " << pal.card << "; color: " << pal.fg << "; }\n"
      << ".plain-btn.soft-btn:hover { background-color: " << pal.border << "; }\n"
      << ".plain-btn.soft-btn:active { background-color: " << tabcolors::mix_hex(pal.card, pal.fg, .18) << "; }\n"
      << ".plain-btn.main-btn:disabled, .plain-btn.soft-btn:disabled { background-color: " << pal.card << "; color: " << pal.muted << "; }\n";
    // Workspace button: .ws-pill. Gap 8 between its icon, name and arrow (the button's box).
    c << ".ws-pill { background-color: " << pal.pill << "; background-image: none; color: " << pal.on_pill << "; font-size: " << px(13)
      << "px; font-weight: 700; min-height: " << px(32) << "px; padding: 0px " << px(12)
      << "px; border: none; border-radius: 999px; -gtk-outline-radius: 999px; }\n"
      << ".ws-pill:hover { background-color: " << tabcolors::mix_hex(pal.pill, pal.on_pill, .08) << "; }\n"
      << ".ws-pill:active, .ws-pill.ws-open { background-color: " << tabcolors::mix_hex(pal.pill, pal.on_pill, .16) << "; }\n";
    // The list of workspaces: the current name is bold, "Delete" is in the colour of danger.
    c << ".menu-row label.ws-name-current { font-weight: 700; }\n"
      << ".menu-row.ws-delete label { color: " << pal.danger << "; }\n";
    // Workspace dot: .ws-dot with .ws-0 to .ws-4. The chosen one (.ws-chosen, or a checked toggle) holds the icon "check",
    // which takes the white of the dot; its ring stands off by a 2px gap in the colour of the menu header under it.
    c << ".ws-dot { min-width: " << px(28) << "px; min-height: " << px(28)
      << "px; padding: 0px; background-image: none; color: #FFFFFF; border: none; border-radius: 999px; -gtk-outline-radius: 999px; }\n";
    for (int i = 0; i < ink::kWorkspaceColourCount; ++i) {
        const ink::WorkspaceColour& w = ink::kWorkspaceColours[i];
        c << ".ws-dot.ws-" << i << " { background-color: " << (pal.is_light ? w.accent_light : w.accent_dark) << "; }\n";
    }
    // Smaller ones in the list of workspaces: 16 at a row, 24 under "Colour".
    c << ".ws-dot.ws-small { min-width: " << px(16) << "px; min-height: " << px(16) << "px; }\n"
      << ".ws-dot.ws-mid { min-width: " << px(24) << "px; min-height: " << px(24) << "px; }\n";
    c << ".ws-dot.ws-chosen, .ws-dot:checked { box-shadow: 0px 0px 0px " << px(2) << "px " << pal.strip << ", 0px 0px 0px " << px(4) << "px "
      << pal.on_strip << "; }\n";
    // Focus ring: 2px in `focus`, 1px outside the control. On the strip it is `on_strip`; on a filled control it is drawn
    // inside, in the colour of its text. Text fields take it as a shadow. -gtk-outline-radius stands with each radius.
    const auto ring = [&px](const std::string& colour) {
        return " { outline: " + std::to_string(px(2)) + "px solid " + colour + "; outline-offset: " + std::to_string(px(1)) + "px; }\n";
    };
    const auto ring_inside = [&px](const std::string& colour) {
        return " { outline: " + std::to_string(px(2)) + "px solid " + colour + "; outline-offset: -" + std::to_string(px(4)) + "px; }\n";
    };
    c << ".plain-btn:focus, .menu-row:focus, #playing-pop .menu-row:focus, popover.menu-popover combobox button:focus, #site-bar-noask:focus, "
         "#toast-bar button:focus, #page-question checkbutton:focus" << ring(pal.focus)
      << ".plain-btn.main-btn:focus" << ring_inside(pal.accent_fg)
      << ".plain-btn.bm-active:focus" << ring_inside(pal.accent_fg)
      << ".ws-pill:focus" << ring(pal.on_strip)
      << ".ws-dot:focus" << ring_inside("#FFFFFF")
      << "entry:focus { box-shadow: 0px 0px 0px " << px(2) << "px " << pal.focus << "; }\n";
    // The three-dot menu (gtk_menu_pages.hpp): header, tiles, zoom row, way back and the switch of a row.
    c << ".menu-head { background-color: " << pal.strip << "; border-radius: " << px(12) << "px; padding: " << px(16) << "px; }\n"
      << ".menu-head label { color: " << pal.on_strip << "; font-size: " << px(13) << "px; }\n"
      << ".menu-head label.menu-head-name { font-size: " << px(18) << "px; font-weight: 700; }\n"
      << ".menu-head-btn { background-color: transparent; background-image: none; border: none; padding: 0px; color: " << pal.on_strip
      << "; border-radius: 999px; -gtk-outline-radius: 999px; }\n"
      << ".menu-head-btn:hover { background-color: " << tabcolors::mix_hex(pal.strip, pal.on_strip, .12) << "; }\n"
      << ".menu-head-btn .icon-sm { color: " << pal.on_strip << "; }\n"
      << ".menu-tile { background-color: " << pal.card << "; background-image: none; color: " << pal.fg << "; border: none; border-radius: " << px(8)
      << "px; -gtk-outline-radius: " << px(8) << "px; padding: 0px " << px(8) << "px; min-height: " << px(44) << "px; }\n"
      << ".menu-tile:hover { background-color: " << pal.border << "; }\n"
      << ".menu-tile label { font-size: " << px(13) << "px; font-weight: 500; }\n"
      << ".menu-row.menu-back label { font-size: " << px(14) << "px; font-weight: 700; }\n"
      << ".menu-line { padding: 0px " << px(12) << "px; min-height: " << px(38) << "px; }\n"
      << ".menu-line label { font-size: " << px(13) << "px; }\n"
      << ".menu-line .icon-sm { color: " << pal.muted << "; }\n"
      << ".menu-zoom-btn { background-color: transparent; background-image: none; color: " << pal.fg << "; border: none; padding: 0px; border-radius: "
      << px(8) << "px; -gtk-outline-radius: " << px(8) << "px; min-width: " << px(32) << "px; min-height: " << px(32) << "px; }\n"
      << ".menu-zoom-btn:hover { background-color: " << pal.card << "; }\n"
      // 36 x 20 with the border of 2.
      << ".menu-switch { min-width: " << px(32) << "px; min-height: " << px(16) << "px; border: " << px(2) << "px solid " << pal.muted
      << "; border-radius: 999px; }\n"
      << ".menu-switch.on { background-color: " << pal.accent << "; border-color: " << pal.accent << "; }\n"
      << ".menu-knob { min-width: " << px(12) << "px; min-height: " << px(12) << "px; margin: 0px " << px(2) << "px; border-radius: 999px; background-color: "
      << pal.muted << "; }\n"
      << ".menu-switch.on .menu-knob { background-color: " << pal.accent_fg << "; }\n"
      << "#menu-pop .menu-group-lbl { padding: " << px(12) << "px " << px(12) << "px " << px(4) << "px " << px(12) << "px; }\n"
      // The focus ring inside: the scroller cuts what stands outside a row.
      << "#menu-pop .menu-row:focus, #menu-pop .menu-tile:focus, #menu-pop .menu-zoom-btn:focus { outline: " << px(2) << "px solid "
      << pal.focus << "; outline-offset: -" << px(2) << "px; }\n";
    // Switch rows (gtk_switch_row.hpp). The switch is 36 by 20: off, a muted outline and knob; on, filled with the accent.
    c << ".switch-line { background-color: transparent; background-image: none; color: " << pal.fg << "; border: none; border-radius: "
      << px(8) << "px; -gtk-outline-radius: " << px(8) << "px; padding: 0px " << px(8) << "px; min-height: " << px(38) << "px; }\n"
      << ".switch-line:checked, .switch-line:active { background-color: transparent; background-image: none; color: " << pal.fg << "; }\n"
      << ".switch-line:hover { background-color: " << pal.card << "; }\n"
      << ".switch-line label { font-size: " << px(13) << "px; font-weight: 400; }\n"
      << ".switch-line:focus" << ring_inside(pal.focus)
      << ".switch-track { min-width: " << px(36) - 2 * px(2) << "px; min-height: " << px(20) - 2 * px(2) << "px; border: " << px(2)
      << "px solid " << pal.muted << "; border-radius: 999px; }\n"
      << ".switch-knob { min-width: " << px(12) << "px; min-height: " << px(12) << "px; margin: 0px " << px(2)
      << "px; border-radius: 999px; background-color: " << pal.muted << "; }\n"
      << ".switch-line:checked .switch-track { background-color: " << pal.accent << "; border-color: " << pal.accent << "; }\n"
      << ".switch-line:checked .switch-knob { background-color: " << pal.accent_fg << "; }\n"
      << ".switch-line:disabled .switch-track { opacity: 0.55; }\n";
    return c.str();
}

// The tab strip and the base shape of a tab, in the strip roles of the palette. Goes in after the plain tab rules, whose
// ties it has to win. The radius of a tab stands only in ".tab-item", so the corner styles still win over it.
template <typename Px>
inline std::string build_strip_css(const ThemePalette& pal, const std::string& pos, Px px) {
    const bool side = pos == "left", bottom = pos == "bottom", in_toolbar = pos == "inline";
    // In the toolbar there is no strip: the tabs stand on the bar and take their colours against it.
    const std::string ground = in_toolbar ? pal.bar : pal.strip;
    const std::string on = in_toolbar ? pal.fg : pal.on_strip;
    const std::string active = in_toolbar ? tabcolors::step_to_contrast(pal.is_ink ? pal.tab_on : pal.circle, pal.fg, pal.bar, 3.0) : pal.tab_on;
    const std::string on_active =
        !in_toolbar ? pal.on_tab : tabcolors::contrast_ratio(pal.accent_fg, active) >= 4.5 ? pal.accent_fg : best_text_on(active);
    const std::string sleep = in_toolbar ? tabcolors::step_to_contrast(tabcolors::mix_hex(ground, on, .7), on, ground, 4.5) : pal.strip_sleep;
    const std::string hover = tabcolors::mix_hex(ground, on, .10);
    const std::string pressed = tabcolors::mix_hex(ground, on, .16);
    const std::string r12 = std::to_string(px(12)) + "px", r8 = std::to_string(px(8)) + "px";
    const std::string radius = side || in_toolbar ? r8 : bottom ? "0px 0px " + r12 + " " + r12 : r12 + " " + r12 + " 0px 0px";

    std::ostringstream c;
    c << "#tab-bar { background-color: " << (in_toolbar ? std::string("transparent") : ground) << "; border: none; min-height: ";
    if (in_toolbar) c << "0px; padding: 0px; }\n";
    else if (side) c << "0px; padding: " << px(8) << "px; }\n";
    else if (bottom) c << px(40) << "px; padding: 0px " << px(8) << "px " << px(6) << "px " << px(8) << "px; }\n";
    else c << px(38) << "px; padding: " << px(6) << "px " << px(8) << "px 0px " << px(8) << "px; }\n";
    c << ".tab-item { background-color: transparent; border: none; box-shadow: none; border-radius: " << radius << "; padding: 0px "
      << px(4) << "px 0px " << px(12) << "px; margin: " << (side ? "0px 0px " + std::to_string(px(2)) + "px 0px" : "0px " + std::to_string(px(2)) + "px 0px 0px")
      << "; min-height: " << px(38) << "px; }\n"
      << ".tab-item:hover, .tab-item.tab-hover { background-color: " << hover << "; }\n"
      << ".tab-item.tab-pressed, .tab-item.tab-dragging { background-color: " << pressed << "; }\n"
      << ".tab-item.tab-active { background-color: " << active << "; box-shadow: none; }\n"
      << ".tab-item.tab-dragging { opacity: 0.9; box-shadow: 0px " << px(4) << "px " << px(12) << "px rgba(0,0,0,0.3); }\n"
      << ".tab-btn, .tab-btn:hover, .tab-item:hover .tab-btn, .tab-item.tab-hover .tab-btn { color: " << on << "; }\n"
      << ".tab-btn { padding: 0px " << px(8) << "px 0px 0px; font-weight: 500; }\n"
      << ".tab-item.tab-active .tab-btn, .tab-item.tab-active .tab-btn:hover { color: " << on_active << "; font-weight: 700; }\n"
      << "#tab-bar.tabs-tight .tab-item { padding: 0px " << px(2) << "px; }\n"
      << "#tab-bar.tabs-tight .tab-item .tab-btn { padding: 0px; }\n"
      << "#tab-bar .tab-item.tab-pinned { padding: 0px; }\n"
      << ".tab-close { min-width: " << px(28) << "px; min-height: " << px(28) << "px; }\n"
      << ".tab-close, .tab-mute, .tab-pin { color: " << on << "; }\n"
      << ".tab-close:hover, .tab-mute:hover { background-color: " << pressed << "; color: " << on << "; }\n"
      << ".tab-item.tab-active .tab-close, .tab-item.tab-active .tab-mute, .tab-item.tab-active .tab-pin { color: " << on_active << "; }\n"
      << ".tab-item.tab-active .tab-close:hover, .tab-item.tab-active .tab-mute:hover { background-color: "
      << tabcolors::mix_hex(active, on_active, .16) << "; color: " << on_active << "; }\n"
      // Sound button 24 x 32; the icons of a tab are 16.
      << ".tab-mute { min-width: " << px(24) << "px; min-height: " << px(32) << "px; }\n"
      << ".tab-close .icon-sm, .tab-mute .icon-sm, .tab-pin.icon-sm, .tab-mark.icon { min-width: " << px(16) << "px; min-height: " << px(16) << "px; }\n"
      << ".tab-item.tab-pinned .tab-mark.icon { min-width: " << px(12) << "px; min-height: " << px(12) << "px; }\n"
      << ".tab-split-icon.icon { min-width: " << px(14) << "px; min-height: " << px(14) << "px; }\n"
      // Marks: their own colours, on the active tab the colour of its title.
      << ".tab-mark { margin: 0px " << px(4) << "px; }\n"
      << ".tab-item.tab-pinned .tab-mark { margin: 0px; }\n"
      << ".tab-mark.mark-iso { color: " << (in_toolbar ? on : pal.mark_iso) << "; }\n"
      << ".tab-mark.mark-tor { color: " << (in_toolbar ? pal.tor : pal.mark_tor) << "; }\n"
      << ".tab-mark.mark-sleep { color: " << sleep << "; }\n"
      << ".tab-item.tab-active .tab-mark { color: " << on_active << "; }\n"
      // A sleeping tab: title in the quieter colour, site icon at 60 %.
      << ".tab-item.tab-asleep .tab-btn { opacity: 1; }\n"
      << ".tab-item.tab-asleep .tab-btn, .tab-item.tab-asleep:hover .tab-btn, .tab-item.tab-asleep.tab-hover .tab-btn { color: " << sleep << "; }\n"
      << ".tab-item.tab-asleep .tab-icon { opacity: 0.6; }\n"
      << ".tab-item.tab-active.tab-asleep .tab-btn { color: " << on_active << "; }\n"
      // Keyboard ring, inside the tab.
      << ".tab-btn:focus { outline: " << px(2) << "px solid " << on << "; outline-offset: -" << px(3) << "px; -gtk-outline-radius: " << r8 << "; }\n"
      << ".tab-item.tab-active .tab-btn:focus { outline-color: " << on_active << "; }\n"
      // What else stands on the strip: "+", the tab search, the group chip and the profile's name.
      << "#tab-bar .icon-btn, #tab-bar .tab-item .plain-btn { color: " << on << "; }\n"
      << "#tab-bar .icon-btn:hover, #tab-bar .tab-item .plain-btn:hover { background-color: " << hover << "; color: " << on << "; }\n"
      << "#tab-bar .icon-btn:active { background-color: " << pressed << "; }\n"
      << "#tab-bar .tab-item.tab-active .plain-btn { color: " << on_active << "; }\n"
      << "#tab-bar button.icon-btn:focus { outline: " << px(2) << "px solid " << on << "; }\n"
      << "#tab-bar .menu-key { color: " << on << "; font-size: " << px(12) << "px; }\n"
      // The group's chip on its first tab has its own ground, on the active tab too.
      << "#tab-bar .tab-item .plain-btn.tab-chip { background-color: " << pressed << "; color: " << on << "; border: none; border-radius: 999px; padding: 0px "
      << px(8) << "px; min-height: " << px(20) << "px; min-width: 0px; margin: 0px " << px(8) << "px 0px 0px; font-size: " << px(12) << "px; font-weight: 600; }\n"
      << "#tab-bar .tab-item .plain-btn.tab-chip label { font-size: " << px(12) << "px; font-weight: 600; }\n";
    // Lines inside a tab, about 12 in from both ends: the group's at the top, the split screen's at the bottom.
    auto line = [&](const std::string& tab, const std::string& colour, bool group, bool split) {
        const std::string h = std::to_string(px(2)) + "px";
        std::string images, sizes, places;
        auto add = [&](const std::string& c2, const char* place) {
            const char* sep = images.empty() ? "" : ", ";
            images += sep + std::string("linear-gradient(") + c2 + ", " + c2 + ")";
            sizes += sep + std::string("88% ") + h;
            places += sep + std::string(place);
        };
        if (group) add("alpha(" + colour + ", 0.6)", "50% 0%");
        if (split) add(colour, "50% 100%");
        c << tab << " { background-image: " << images << "; background-size: " << sizes << "; background-position: " << places
          << "; background-repeat: no-repeat; }\n";
    };
    for (const bool front : {false, true}) {
        const std::string tab = front ? ".tab-item.tab-active" : ".tab-item";
        const std::string& colour = front ? on_active : on;
        line(tab + ".tab-grouped", colour, true, false);
        line(tab + ".tab-split, " + tab + ".tab-split-peer", colour, false, true);
        line(tab + ".tab-grouped.tab-split, " + tab + ".tab-grouped.tab-split-peer", colour, true, true);
    }
    return c.str();
}

// The address field (gtk_url_field.hpp): [site button][entry][zoom][key][bookmark] in one rounded box.
template <typename Px>
inline std::string build_url_field_css(const ThemePalette& pal, Px px, bool animate) {
    const std::string danger_text = best_text_on(pal.danger);
    const std::string tor = tabcolors::step_to_contrast(pal.mark_tor, pal.fg, pal.field, 3.0);
    std::ostringstream c;
    c << "#url-box { background-color: " << pal.field << "; border: none; border-radius: 999px; padding: 0px " << px(4)
      << "px; min-height: " << px(36) << "px; }\n"
      << "#url-box-hit:hover #url-box { background-color: " << tabcolors::mix_hex(pal.field, pal.fg, 0.04) << "; }\n"
      << "#url-box.url-focus { box-shadow: 0px 0px 0px " << px(2) << "px " << pal.focus << "; }\n"
      << "#url-box #url-entry, #url-box #url-entry:focus { background-color: transparent; background-image: none; border: none;"
      << " box-shadow: none; padding: 0px " << px(8) << "px; font-size: " << px(14) << "px; font-weight: 500; }\n"
      << "#url-box button { background-color: transparent; background-image: none; color: " << pal.fg << "; border: none; box-shadow: none;"
      << " border-radius: 999px; -gtk-outline-radius: 999px; padding: 0px; margin: 0px; min-width: " << px(28) << "px; min-height: "
      << px(28) << "px; }\n"
      << "#url-box button:hover { background-color: " << pal.card << "; }\n"
      << "#url-box button:focus { outline: " << px(2) << "px solid " << pal.focus << "; outline-offset: -" << px(2) << "px; }\n"
      << "#url-box .icon { min-width: " << px(16) << "px; min-height: " << px(16) << "px; }\n"
      << "#url-box #url-zoom { padding: 0px " << px(8) << "px; }\n"
      << "#url-zoom label { font-size: " << px(12) << "px; font-weight: 600; }\n"
      << "#url-box #sec-badge { background-color: transparent; color: " << pal.fg << "; border: none; margin: 0px; padding: 0px; }\n"
      << "#url-box #sec-badge.url-tor { color: " << tor << "; }\n"
      << "#url-box #sec-badge.sec-http { color: " << danger_text << "; background-color: " << pal.danger << "; padding: 0px "
      << px(8) << "px; }\n"
      << "#sec-label { font-size: " << px(12) << "px; font-weight: 600; }\n"
      << "#site-pop-title { font-size: " << px(14) << "px; font-weight: 700; padding: 0px " << px(8) << "px; }\n"
      << "#site-pop-line { font-size: " << px(13) << "px; color: " << pal.muted << "; padding: 0px " << px(8) << "px; }\n";
    if (animate) c << "#url-box, #url-box button { transition: background-color 120ms ease-out, box-shadow 120ms ease-out; }\n";
    return c.str();
}

inline std::string build_theme_css(const UserConfig& cfg) {
    const ThemePalette pal = cfg.palette();
    const double sc = std::clamp(cfg.ui_scale, 0.75, 2.0);
    auto px = [sc](int base) { return std::max(1, static_cast<int>(std::round(base * sc))); };

    const std::string& bg = pal.bg;
    const std::string& bar = pal.bar;
    const std::string& panel = pal.panel;
    const std::string& card = pal.card;
    const std::string& fg = pal.fg;
    const std::string& muted = pal.muted;
    const std::string& border = pal.border;
    const std::string& strong = pal.strong;
    const std::string& accent = pal.accent;
    const std::string& accent_fg = pal.accent_fg;
    const std::string& accent_text = pal.accent_text;  // wherever the accent would be text, an icon or a caret
    const std::string& focus = pal.focus;
    const std::string& ok = pal.ok;
    const std::string& danger = pal.danger;
    const std::string& tor = pal.tor;
    const std::string& on_ok = pal.on_ok;
    const std::string& on_danger = pal.on_danger;
    const std::string on_tor = is_hex_light(tor) ? "#0E0E14" : "#FFFFFF";
    const bool layout_on = beta::dev_enabled() || cfg.beta.active();
    // The left placement paints the strip in the panel colour; inline tabs sit on the toolbar (bar colour).
    const std::string& tab_strip = (layout_on && cfg.beta.get(beta::kTabPosition) == "left") ? panel : bar;
    const tabcolors::TabColors tc = tabcolors::tab_colors(pal, tab_strip);

    std::ostringstream css;
    css << "* { font-family: 'Inter', 'Cantarell', 'Noto Sans', 'DejaVu Sans', sans-serif; font-size: " << px(13)
        << "px; border-radius: 0px; box-shadow: none; text-shadow: none; transition: none; }\n"
        // Modern base: soft corners on controls (corner styles override below), no shadows/blur/animations.
        << "button, entry, .panel-summary, .switch-card, scrollbar slider { border-radius: " << px(8) << "px; -gtk-outline-radius: " << px(8) << "px; }\n"
        << "popover, popover.menu-popover { border-radius: " << px(12) << "px; }\n"
        << "window, #horeyeus-window { background-color: " << bg << "; color: " << fg << "; }\n"
        << "#horeyeus-window.horeyeus-fullscreen { background-color: #000000; }\n"
        << "#tab-bar { background-color: " << bar << "; border-bottom: 1px solid " << border << "; padding: " << px(4) << "px " << px(8) << "px; }\n"
        // Default tab look: inactive tabs get a fill and a 3:1 outline (tab_colors.hpp); the active tab gets an
        // accent outline and a 2px accent indicator.
        << ".tab-item { background-color: " << tc.fill << "; background-image: none; border: 1px solid " << tc.line << "; border-radius: " << px(8)
        << "px; margin: 0px " << px(2) << "px 0px 0px; min-height: " << px(36) << "px; }\n"
        << ".tab-item:hover, .tab-item.tab-hover { background-color: " << tc.hover << "; }\n"
        << ".tab-item.tab-asleep .tab-btn { opacity: 0.6; }\n"  // [gaps] A77: an unloaded tab's label is dimmed (opacity only, no new colour)
        << ".tab-item.tab-grouped { border-top-color: " << accent << "; }\n"  // [tabs] A55: tab group marker, existing accent
        << ".tab-item.tab-active { background-color: " << tc.active << "; border-color: " << accent << "; box-shadow: inset 0px -2px 0px 0px " << accent << "; }\n"
        // Status dot instead of a coloured border: isolated (info), Tor, split screen (ok).
        << ".tab-dot { min-width: " << px(6) << "px; min-height: " << px(6) << "px; border-radius: 999px; margin: 0px 0px 0px " << px(10)
        << "px; padding: 0px; background-color: transparent; }\n"
        << ".tab-item.tab-iso .tab-dot { background-color: " << tc.dot_iso << "; }\n"
        << ".tab-item.tab-tor .tab-dot { background-color: " << tc.dot_tor << "; }\n"
        << ".tab-item.tab-split .tab-dot { background-color: " << tc.dot_split << "; }\n"
        // Tab drag: the real tab follows the pointer, lifted: card colour, accent outline, slightly see-through.
        << ".tab-item.tab-dragging { opacity: 0.85; background-color: " << tc.active << "; border-color: " << accent << "; }\n"
        << "#tab-ghost { background-color: " << card << "; color: " << fg << "; border: 1px solid " << accent << "; border-radius: " << px(8)
        << "px; padding: 0px " << px(14) << "px; font-weight: 600; }\n"
        // 44 high with its 36 px buttons, no line.
        << "#split-bar { background-color: " << bar << "; padding: " << px(4) << "px " << px(8) << "px; }\n"
        << "#split-bar .icon-btn { padding: 0px " << px(12) << "px; }\n"
        << "#split-title { color: " << fg << "; font-weight: 600; font-size: " << px(13) << "px; }\n"
        << "#split-container { border-left: 2px solid " << accent << "; background-color: " << bg << "; }\n"
        << "#ext-dialog { background-color: " << panel << "; color: " << fg << "; padding: 14px; border: 1px solid " << border << "; }\n"
        << ".tab-btn { background-color: transparent; background-image: none; color: " << tc.text << "; border: none; padding: 0px " << px(8)
        << "px; min-height: " << px(34) << "px; font-weight: 500; }\n"
        << ".tab-item:hover .tab-btn, .tab-item.tab-hover .tab-btn { color: " << fg << "; }\n"
        << ".tab-item.tab-active .tab-btn { color: " << fg << "; font-weight: 600; }\n"
        << ".tab-btn:hover { color: " << fg << "; }\n"
        // Close button: always laid out (44px wide target), visible on hover and on the active tab.
        << ".tab-close { background-color: transparent; background-image: none; color: " << tc.text << "; border: none; border-radius: " << px(8)
        << "px; padding: 0px; min-width: " << px(44) << "px; min-height: " << px(34) << "px; opacity: 0; }\n"
        << ".tab-item:hover .tab-close, .tab-item.tab-hover .tab-close, .tab-item.tab-active .tab-close { opacity: 1; }\n"
        // Set by fit_tabs_to_window(): close button on every tab, and less padding on very small tabs.
        << "#tab-bar.tabs-close-always .tab-close { opacity: 1; }\n"
        << "#tab-bar.tabs-tight .tab-item .tab-btn { padding-left: " << px(2) << "px; padding-right: " << px(2) << "px; min-width: 0px; }\n"
        << "#tab-bar.tabs-tight .tab-item .tab-mute { min-width: " << px(20) << "px; padding: 0px; }\n"
        << "#tab-bar.tabs-tight .tab-item .tab-dot { margin: 0px 0px 0px " << px(2) << "px; }\n"
        << ".tab-close:hover { background-color: " << tc.line << "; color: " << fg << "; }\n"
        // Mute button: only present while the tab plays audio or is muted, and then always visible.
        << ".tab-mute { background-color: transparent; background-image: none; color: " << tc.text << "; border: none; border-radius: " << px(8)
        << "px; padding: 0px; min-width: " << px(24) << "px; min-height: " << px(34) << "px; }\n"
        << ".tab-item.tab-active .tab-mute { color: " << fg << "; }\n"
        << ".tab-mute:hover { background-color: " << tc.line << "; color: " << fg << "; }\n"
        // Pinned tab: icon only in a horizontal strip (fit_tabs_to_window gives it a fixed width), so the title padding goes.
        // In the side strip the title stays and a small pin marker takes the close button's place.
        << ".tab-item.tab-pinned .tab-btn { padding-left: " << px(2) << "px; padding-right: " << px(2) << "px; min-width: 0px; }\n"
        << ".tab-item.tab-pinned .tab-dot { margin: 0px 0px 0px " << px(2) << "px; }\n"
        << ".tab-pin { color: " << accent_text << "; background-color: transparent; background-image: none; border: none; padding: 0px " << px(4)
        << "px; min-height: " << px(34) << "px; }\n"
        // 48 high with its 36 px buttons, no line.
        << "#home-bar { background-color: " << bar << "; padding: " << px(6) << "px " << px(8) << "px; }\n"
        // Bookmarks bar: a thin row under the toolbar, same background and bottom border as the toolbar.
        << "#bookmarks-bar { background-color: " << bar << "; padding: 0px " << px(8) << "px " << px(4) << "px " << px(8)
        << "px; min-height: " << px(28) << "px; }\n"
        << ".bm-item, .bm-more { background-color: transparent; background-image: none; color: " << fg << "; border: none; border-radius: " << px(8)
        << "px; padding: 0px " << px(8) << "px; min-height: " << px(28) << "px; min-width: 0px; }\n"
        << ".bm-item:hover, .bm-more:hover { background-color: " << card << "; }\n"
        << ".bm-item label, .bm-more label { font-size: " << px(12) << "px; font-weight: 500; }\n"
        << ".bm-empty { color: " << muted << "; font-size: " << px(12) << "px; }\n"
        << ".plain-btn { background-color: transparent; background-image: none; color: " << fg << "; border: 1px solid transparent; padding: " << px(4) << "px " << px(9) << "px; min-height: " << px(28) << "px; min-width: " << px(28) << "px; font-weight: 500; font-size: " << px(13) << "px; }\n"
        << ".plain-btn:hover { background-color: " << card << "; color: " << fg << "; border-color: " << border << "; }\n"
        << ".plain-btn:disabled { color: " << border << "; border-color: transparent; background-color: transparent; }\n"
        // Toolbar / tab-bar icon buttons: one neutral colour, transparent until hovered, 36px buttons, 8px radius.
        << ".icon-btn { background-color: transparent; background-image: none; color: " << fg << "; border: 1px solid transparent; border-radius: " << px(8)
        << "px; padding: 0px; min-width: " << px(36) << "px; min-height: " << px(36) << "px; font-size: " << px(18) << "px; font-weight: 500; }\n"
        << ".icon-btn:hover { background-color: " << card << "; }\n"
        << ".icon-btn:active { background-color: " << border << "; }\n"
        << ".icon-btn.panel-active, .icon-btn.dl-active { background-color: " << card << "; color: " << accent_text << "; }\n"
        << "button.icon-btn:focus { outline: 1px solid " << focus << "; outline-offset: -3px; }\n"
        << ".icon-btn:disabled { color: alpha(" << muted << ", 0.5); background-color: transparent; }\n"
        << "#home-bar .icon-btn { border: none; }\n"  // 36 by 36, border included
        << "#tab-bar .icon-btn { min-height: " << px(36) << "px; }\n"
        << "#new-tab-btn { min-width: " << px(36) << "px; min-height: " << px(36) << "px; padding: 0px; margin: 0px; }\n"
        << ".icon { min-width: " << px(20) << "px; min-height: " << px(20) << "px; }\n"
        << ".icon-sm { min-width: " << px(18) << "px; min-height: " << px(18) << "px; }\n"
        << ".tab-btn .tab-icon { min-width: " << px(16) << "px; min-height: " << px(16) << "px; }\n"
        // Small count pill (privacy shield, downloads).
        << ".badge { background-color: " << border << "; color: " << fg << "; border-radius: 999px; font-size: " << px(12) << "px; font-weight: 600; padding: 0px "
        << px(6) << "px; min-height: " << px(16) << "px; min-width: " << px(16) << "px; margin: 0px 0px 0px " << px(2) << "px; }\n"
        << ".bm-on { color: " << fg << "; }\n"
        << ".bm-active { background-color: " << accent << "; color: " << accent_fg << "; border-color: " << accent << "; }\n"
        // Generic popover (touch text bubble, emoji picker): first, so the menu-popover rule below keeps its own look.
        << "popover { background-color: " << panel << "; color: " << fg << "; border: 1px solid " << panel << "; }\n"
        // The edge: a small shadow, and in light themes a line, or the popup would end nowhere on a white page.
        << "popover.menu-popover { background-color: " << panel << "; color: " << fg << "; border: " << px(1) << "px solid " << (pal.is_light ? border : panel)
        << "; border-radius: " << px(12) << "px; padding: " << px(8) << "px; box-shadow: 0px " << px(2) << "px " << px(6) << "px rgba(0,0,0,.35); }\n"
        << "popover.menu-popover combobox button { background-color: " << bg << "; background-image: none; color: " << fg << "; border: 1px solid " << border << "; padding: 0px " << px(12) << "px; min-height: " << px(34) << "px; }\n"
        // The AI drop-down: the web view fills the popover, a thin frame keeps its square corners inside the rounded border.
        << "popover.ai-popover { padding: " << px(5) << "px; }\n"
        // Three-dots menu: one scrollable list of grouped rows (icon, label, shortcut or switch).
        << ".menu-group-lbl { color: " << muted << "; font-size: " << px(12) << "px; font-weight: 600; padding: " << px(10) << "px " << px(10) << "px " << px(4) << "px " << px(10) << "px; }\n"
        // A row in a popup. Gap 12 between icon and text (the row's box).
        << ".menu-row { background-color: transparent; background-image: none; color: " << fg << "; border: none; border-radius: " << px(8)
        << "px; padding: 0px " << px(12) << "px; min-height: " << px(38) << "px; }\n"
        << ".menu-row:hover { background-color: " << card << "; }\n"
        << ".menu-row label { font-size: " << px(13) << "px; font-weight: 400; }\n"
        << ".menu-row .icon, .menu-row .icon-sm { color: " << muted << "; min-width: " << px(18) << "px; min-height: " << px(18) << "px; }\n"
        << ".menu-key { color: " << muted << "; font-size: " << px(12) << "px; }\n"
        // The bar at the selected text (gtk_selection_bar.hpp): as light as its buttons.
        << "popover.selection-bar { padding: " << px(4) << "px; }\n"
        << "#selection-pop .plain-btn { min-width: " << px(28) << "px; }\n"
        << "#selection-pop .selection-result label { font-weight: 600; }\n"
        << "#selection-pop separator { background-color: transparent; min-width: " << px(8) << "px; margin: 0px; }\n"
        // Address-bar suggestions: the menu popover look, a tighter frame, selected row in card colour with an accent icon.
        << "popover.suggest-popover { padding: " << px(4) << "px; margin: 0px; }\n"
        << ".suggest-row .icon-sm { color: " << muted << "; }\n"
        << ".suggest-row.suggest-sel { background-color: " << card << "; }\n"
        << ".suggest-row { min-height: " << px(38) << "px; }\n"
        << ".suggest-row .icon-sm { min-width: " << px(18) << "px; min-height: " << px(18) << "px; }\n"
        // The line "Search with" under the rows.
        << ".suggest-engines { padding: " << px(4) << "px " << px(10) << "px; }\n"
        << ".suggest-engines.with-rows { margin-top: " << px(4) << "px; }\n"
        << ".suggest-engine { background-color: " << card << "; background-image: none; color: " << fg << "; border: 1px solid transparent"
        << "; border-radius: 999px; padding: 0px " << px(12) << "px; min-height: " << px(28) - 2 << "px; min-width: 0px; }\n"
        << ".suggest-engine label { font-size: " << px(12) << "px; font-weight: 600; }\n"
        << ".suggest-engine:hover { background-color: " << border << "; }\n"
        << ".suggest-engine.suggest-sel { background-color: " << card << "; border-color: " << accent << "; box-shadow: inset 0px 0px 0px 1px "
        << accent << "; }\n"
        << ".suggest-row.suggest-sel .icon-sm { color: " << accent_text << "; }\n"
        // Sign in with one click: the list under the key button and the dot on it.
        << "#sign-in-pop .sign-in-box { margin: " << px(4) << "px; min-width: " << px(360) << "px; }\n"
        << "#sign-in-pop .sign-in-row { min-height: " << px(38) << "px; }\n"
        << "#sign-in-pop .menu-row:disabled { color: alpha(" << muted << ", 0.6); }\n"
        << "#sign-in-pop entry { background-color: " << bg << "; background-image: none; color: " << fg << "; caret-color: " << accent_text
        << "; border: 1px solid " << border << "; padding: 0px " << px(12) << "px; min-height: " << px(34) << "px; margin-right: " << px(8) << "px; }\n"
        << "#sign-in-pop .sign-in-error { color: " << danger << "; font-size: " << px(12) << "px; padding-top: " << px(4) << "px; }\n"
        << "#sign-in-pop .sign-in-note { padding: " << px(8) << "px " << px(10) << "px; }\n"
        << "#sign-in-pop .sign-in-setup { margin: 0px " << px(10) << "px " << px(4) << "px " << px(10) << "px; }\n"
        << "#sign-in-pop separator, #downloads-pop separator { background-color: transparent; min-height: " << px(8) << "px; margin: 0px; }\n"
        << ".icon-btn.sign-in-dot { background-image: radial-gradient(circle closest-side, " << accent << " 0%, " << accent
        << " 90%, transparent 100%); background-size: " << px(7) << "px " << px(7) << "px; background-repeat: no-repeat; background-position: 80% 20%; }\n"
        // Quick find palette (Ctrl+K): the same popover and rows, plus its own entry and the hint line under it.
        << "popover.palette-popover { padding: " << px(10) << "px; }\n"
        << ".palette-entry { background-color: " << bg << "; background-image: none; color: " << fg << "; caret-color: " << accent_text
        << "; border: 1px solid " << border << "; border-radius: " << px(10) << "px; padding: " << px(8) << "px " << px(12)
        << "px; min-height: " << px(30) << "px; font-size: " << px(15) << "px; }\n"
        << ".palette-hint { color: " << muted << "; font-size: " << px(12) << "px; padding: " << px(2) << "px " << px(4) << "px; }\n"
        // The list under the download button.
        << "#downloads-pop .dl-box { min-width: " << px(360) << "px; margin: " << px(4) << "px; }\n"
        << "#downloads-pop .menu-row:disabled { color: alpha(" << muted << ", 0.6); }\n"
        << "#downloads-pop .dl-item { padding: " << px(8) << "px " << px(12) << "px; }\n"
        << "#downloads-pop .dl-text { margin-left: " << px(12) << "px; }\n"
        << "#downloads-pop .dl-name { font-weight: 500; }\n"
        << "#downloads-pop .dl-gap { margin-top: " << px(4) << "px; }\n"
        << "#downloads-pop .dl-buttons button { margin-right: " << px(8) << "px; }\n"
        << "#downloads-pop .dl-ask { color: " << fg << "; }\n"
        << "#downloads-pop .dl-anyway { color: " << danger << "; }\n"
        << "#downloads-pop .dl-empty { padding: " << px(8) << "px " << px(10) << "px; }\n"
        // Buttons and headings in these popups; no lines, the gaps keep the groups apart.
        << "#sign-in-pop .plain-btn, #downloads-pop .plain-btn, #playing-pop .plain-btn { background-color: " << card << "; border-color: " << card << "; border-radius: 999px; -gtk-outline-radius: 999px; }\n"
        << "#sign-in-pop .plain-btn:hover, #downloads-pop .plain-btn:hover, #playing-pop .plain-btn:hover { background-color: " << border << "; }\n"
        << "#sign-in-pop .plain-btn.sign-in-main { background-color: " << accent << "; color: " << accent_fg << "; border-color: " << accent << "; }\n"
        << "#sign-in-pop .plain-btn.sign-in-main:focus { outline-color: " << accent_fg << "; outline-offset: -" << px(4) << "px; }\n"
        << "#playing-pop .menu-group-lbl, #ws-pop .menu-group-lbl { font-size: " << px(13) << "px; }\n"
        << "#downloads-pop progressbar trough { min-height: " << px(4) << "px; background-color: " << bg << "; border: none; border-radius: 999px; }\n"
        << "#downloads-pop progressbar progress { min-height: " << px(4) << "px; background-color: " << accent << "; border: none; border-radius: 999px; }\n"
        << "#downloads-pop progressbar.dl-still progress { background-color: " << muted << "; }\n"
        << ".menu-row switch, .switch-row switch { min-height: " << px(20) << "px; min-width: " << px(36) << "px; border-radius: 999px; background-color: " << border << "; border: 1px solid " << border << "; }\n"
        << ".menu-row switch:checked, .switch-row switch:checked { background-color: " << fg << "; border-color: " << fg << "; }\n"
        << ".menu-row switch slider, .switch-row switch slider { background-color: " << bg << "; border-radius: 999px; min-width: " << px(16) << "px; min-height: " << px(16) << "px; margin: 1px; border: none; }\n"
        << ".switch-row switch:disabled { opacity: 0.55; }\n"
        << ".toggle-on { background-color: " << ok << "; color: " << on_ok << "; border-color: " << ok << "; }\n"
        << ".toggle-tor { background-color: " << tor << "; color: " << on_tor << "; border-color: " << tor << "; }\n"
        << ".toggle-warn { background-color: " << danger << "; color: " << on_danger << "; border-color: " << danger << "; }\n"
        << "#sec-badge { font-size: " << px(12) << "px; font-weight: 600; padding: " << px(2) << "px " << px(10) << "px; border: 1px solid transparent; border-radius: 999px; background-color: " << card << "; color: " << muted << "; }\n"
        << "#sec-badge { margin: 0px " << px(2) << "px 0px " << px(4) << "px; }\n"
        << ".sec-https { color: " << muted << "; }\n"
        << ".sec-local { color: " << muted << "; }\n"
        // With the name in front: "#sec-badge" alone would win over a class, and "Not secure" would stay grey.
        << "#sec-badge.sec-http { color: " << best_text_on(danger) << "; background-color: " << danger << "; }\n"
        << "#url-entry { background-color: " << bg << "; background-image: none; color: " << fg << "; caret-color: " << accent_text << "; border: 1px solid " << border << "; border-radius: 999px; padding: 0px " << px(16) << "px; min-height: " << px(34) << "px; }\n"
        // Address text: Inter 15/500 (the chrome face, one step larger).
        << "#url-entry { font-family: 'Inter', 'Cantarell', 'Noto Sans', 'DejaVu Sans', sans-serif; font-size: " << px(15)
        << "px; font-weight: 500; min-height: " << px(34) << "px; }\n"
        // Text-only toolbar buttons (the command-bar toggle) read at the same size as the icons.
        << "#home-bar .icon-btn label { font-size: " << px(18) << "px; font-weight: 500; }\n"
        << "#privacy-btn .badge { margin-left: " << px(4) << "px; }\n"
        << "#load-bar trough { background-color: transparent; min-height: " << px(2) << "px; border: none; }\n"
        << "#load-bar progress { background-color: " << accent_text << "; min-height: " << px(2) << "px; border: none; }\n"
        << "#privacy-panel { background-color: " << panel << "; border: none; padding: " << px(16) << "px; }\n"
        << "#privacy-header { margin-bottom: " << px(8) << "px; }\n"
        << "#privacy-panel .panel-row { padding: " << px(4) << "px " << px(8) << "px; }\n"
        << "#privacy-panel .panel-meta { padding: 0px " << px(8) << "px " << px(4) << "px " << px(8) << "px; }\n"
        << "#privacy-panel .panel-head { color: " << muted << "; font-weight: 600; font-size: " << px(13) << "px; padding: " << px(12)
        << "px " << px(8) << "px " << px(4) << "px " << px(8) << "px; }\n"
        << "#privacy-panel .menu-row { padding: 0px " << px(8) << "px; }\n"
        << "#side-panel { background-color: " << panel << "; border-right: 1px solid " << border << "; }\n"
        << ".panel-title { color: " << fg << "; font-weight: bold; font-size: " << px(14) << "px; }\n"
        << ".panel-summary { color: " << fg << "; background-color: " << card << "; border: 1px solid " << border << "; padding: " << px(8) << "px; font-size: " << px(12) << "px; }\n"
        << ".panel-meta { color: " << muted << "; font-size: " << px(12) << "px; }\n"
        << ".theme-pill { background-color: " << card << "; background-image: none; color: " << fg << "; border: 1px solid " << border << "; border-radius: 999px; padding: " << px(4) << "px " << px(8) << "px; font-size: " << px(12) << "px; font-weight: 500; }\n"
        << ".theme-pill:hover, .theme-pill.theme-active { background-color: " << accent << "; color: " << accent_fg << "; border-color: " << accent << "; }\n"
        // Tick boxes (find bar, bars that ask, dialogs): not the system's white ones.
        << "checkbutton check { min-width: " << px(16) << "px; min-height: " << px(16) << "px; background-color: " << pal.field
        << "; background-image: none; border: 1px solid " << muted << "; border-radius: " << px(4) << "px; color: " << accent_fg << "; }\n"
        << "checkbutton check:checked { background-color: " << accent << "; border-color: " << accent << "; color: " << accent_fg << "; }\n"
        << "#find-bar { background-color: " << bar << "; border: none; padding: " << px(4) << "px " << px(8) << "px; min-height: " << px(36) << "px; }\n"
        << "#find-entry { background-color: " << pal.field << "; background-image: none; color: " << fg << "; border: none; border-radius: 999px; padding: 0px " << px(12) << "px; min-height: " << px(36) << "px; }\n"
        // Every GTK menu (page and address-bar right-click menus, tab menu, submenus) and the drop-down list of <select>: the look of the menu popovers.
        // Without a compositor the corners show the menu colour; rounded corners need the see-through window GTK gives menus.
        << "window.popup { background-color: " << panel << "; }\n"
        << "window.popup.csd { background-color: transparent; }\n"
        << "window.popup.csd decoration { background-color: transparent; border: none; box-shadow: none; }\n"
        << "menu { background-color: " << panel << "; color: " << fg << "; border: 1px solid " << (pal.is_light ? border : panel) << "; border-radius: " << px(12) << "px; padding: " << px(8) << "px; }\n"
        // A submenu must overlap its menu: GTK places it (menu padding left + right + offset) from the row's end, and GNOME's
        // compositor (mutter) closes the whole menu when a popup does not touch its parent. 2 px over, at every interface size.
        << "menu { -GtkMenu-horizontal-offset: -" << (px(8) + 2) << "; }\n"
        << "menu menuitem { background-color: transparent; background-image: none; color: " << fg << "; padding: 0px " << px(12) << "px; min-height: " << px(38) << "px; border: none; border-radius: " << px(8) << "px; }\n"
        // A menu takes the font of the widget it hangs on (the tab's button is 600): its own here.
        << "menu, menu menuitem, menu menuitem label { font-size: " << px(13) << "px; font-weight: 400; }\n"
        << "menu menuitem:hover { background-color: " << card << "; color: " << fg << "; }\n"
        << "menu menuitem:disabled, menu menuitem:disabled:hover { background-color: transparent; color: alpha(" << muted << ", 0.6); }\n"
        << "menu menuitem accelerator { color: " << muted << "; font-size: " << px(12) << "px; }\n"
        << "menu menuitem arrow { color: " << muted << "; min-width: " << px(16) << "px; min-height: " << px(16) << "px; }\n"
        << "menu menuitem check, menu menuitem radio { min-width: " << px(16) << "px; min-height: " << px(16) << "px; margin-right: " << px(8) << "px; background-color: transparent; background-image: none; border: 1px solid " << muted << "; color: " << accent_fg << "; }\n"
        << "menu menuitem check { border-radius: " << px(4) << "px; }\n"
        << "menu menuitem radio { border-radius: 999px; }\n"
        << "menu menuitem check:checked, menu menuitem radio:checked { background-color: " << accent << "; border-color: " << accent << "; }\n"
        << "menu separator { background-color: transparent; min-height: " << px(8) << "px; margin: 0px; padding: 0px; }\n"
        // The side panel: no frame beside the page; the handle is one line, and 8 px wide to grab.
        << "#side-panel { background-color: " << bar << "; }\n"
        << "#side-paned > separator { min-width: " << px(1) << "px; margin: 0px -" << px(7) << "px 0px 0px; padding: 0px " << px(7)
        << "px 0px 0px; border: none; box-shadow: none; background-color: transparent; background-image: linear-gradient(" << border << ", "
        << border << "); background-repeat: no-repeat; background-position: left; background-size: " << px(1) << "px 100%; }\n"
        << "menu > arrow { background-color: " << panel << "; color: " << muted << "; border: none; min-height: " << px(16) << "px; }\n"
        << "window:not(.dialog) treeview.view { background-color: " << panel << "; color: " << fg << "; padding: " << px(8) << "px " << px(12) << "px; border: none; border-radius: 0px; }\n"
        << "window:not(.dialog) treeview.view:hover, window:not(.dialog) treeview.view:selected { background-color: " << card << "; color: " << fg << "; }\n"
        << "window:not(.dialog) treeview.view:disabled { color: alpha(" << muted << ", 0.6); }\n"
        << "window.popup scrolledwindow { background-color: " << panel << "; border: 1px solid " << panel << "; }\n"
        << "modelbutton { color: " << fg << "; min-height: " << px(32) << "px; padding: 0px " << px(10) << "px; border-radius: " << px(8) << "px; }\n"
        << "modelbutton:hover { background-color: " << card << "; }\n"
        << "#tab-switcher { background-color: " << panel << "; border: none; padding: " << px(16) << "px; }\n"
        << "#switch-title { color: " << accent_text << "; font-weight: 700; font-size: " << px(14) << "px; }\n"
        << ".switch-card { background-color: " << card << "; background-image: none; color: " << fg << "; border: 2px solid " << card << "; padding: " << px(6) << "px; }\n"
        << ".switch-card:hover { background-color: " << border << "; }\n"
        << ".switch-card.switch-sel { border-color: " << focus << "; }\n"
        << ".switch-card.switch-sel label { font-weight: 700; }\n"
        // Bar under the toolbar, 52 high with its padding. Gap 8, the label wraps to two lines, buttons at the right (its box).
        << "#site-bar { background-color: " << bar << "; color: " << fg << "; border: none; padding: " << px(8) << "px " << px(12)
        << "px; min-height: " << px(52) - 2 * px(8) << "px; }\n"
        << "#site-bar .icon, #site-bar .icon-sm { min-width: " << px(20) << "px; min-height: " << px(20) << "px; }\n"
        << "#site-bar-lbl { color: " << fg << "; font-weight: 500; font-size: " << px(13) << "px; }\n"
        << "#site-bar-noask { color: " << muted << "; font-size: " << px(13) << "px; }\n"
        // The warning on copycat websites (gtk_copycat.hpp): a bar like #site-bar with a title and a line.
        << "#copycat-bar { background-color: " << bar << "; color: " << fg << "; border: none; padding: " << px(8) << "px " << px(12)
        << "px; min-height: " << px(52) - 2 * px(8) << "px; }\n"
        << "#copycat-icon { color: " << danger << "; min-width: " << px(20) << "px; min-height: " << px(20) << "px; }\n"
        << "#copycat-title { color: " << fg << "; font-weight: 700; font-size: " << px(14) << "px; }\n"
        << "#copycat-line { color: " << fg << "; font-weight: 400; font-size: " << px(13) << "px; }\n"
        // A page that does not answer (gtk_hung_page.hpp).
        << "#hung-bar { background-color: " << bar << "; color: " << fg << "; border: none; padding: " << px(8) << "px " << px(12)
        << "px; min-height: " << px(52) - 2 * px(8) << "px; }\n"
        << "#hung-icon { color: " << muted << "; min-width: " << px(20) << "px; min-height: " << px(20) << "px; }\n"
        << "#hung-title { color: " << fg << "; font-weight: 600; font-size: " << px(14) << "px; }\n"
        << "#hung-line { color: " << fg << "; font-weight: 400; font-size: " << px(13) << "px; }\n"
        << "#hung-stop, #hung-stop label { color: " << danger << "; }\n"
        << "#capture-dot { color: " << danger << "; font-size: " << px(12) << "px; }\n"
        // What is playing (gtk_playing.hpp): the list under its button and the video in the corner.
        << "#playing-box { min-width: " << px(360) << "px; }\n"
        << "#playing-pop .menu-row { padding: " << px(4) << "px " << px(12) << "px; }\n"
        << "#playing-pop .menu-row .icon-sm { margin-right: " << px(12) << "px; }\n"
        << "#playing-pop .menu-row .menu-key { font-size: " << px(12) << "px; }\n"
        << "#playing-pop .playing-below { margin-left: " << px(42) << "px; }\n"
        << "#corner-box { background-color: " << bar << "; border: 1px solid " << strong << "; }\n"
        << "#corner-box.full { border-style: none; }\n"
        << "#corner-line { background-color: " << bar << "; border-bottom: 1px solid " << border << "; padding: " << px(2) << "px " << px(2) << "px "
        << px(2) << "px " << px(12) << "px; }\n"
        << "#corner-line .icon-btn { min-width: " << px(28) << "px; min-height: " << px(28) << "px; padding: 0px; }\n"
        << "#corner-title { font-size: " << px(12) << "px; font-weight: 600; }\n"
        // The question of a page (gtk_page_question.hpp): a card in the panel colour; the main button has the accent outline.
        // Gap 12 between its parts, the main button last (its boxes). The 8 px margin each card has as a widget counts to the 24.
        << "#page-question { background-color: " << panel << "; color: " << fg << "; border: none; border-radius: " << px(12) << "px; padding: "
        << px(16) << "px; margin: " << std::max(0, px(24) - 8) << "px; box-shadow: 0px " << px(8) << "px " << px(24) << "px rgba(0,0,0,0.35); }\n"
        // a small window of its own: no card in a frame
        << "#horeyeus-window > #page-question { border-radius: 0px; margin: 0px; box-shadow: none; }\n"
        << "#page-question-title { font-weight: 700; font-size: " << px(14) << "px; }\n"
        // The card of the link preview (gtk_peek.hpp): a piece of the browser, in a strong frame, over the dimmed page.
        << "#peek-dim { background-color: alpha(#000000, 0.5); }\n"
        // A second ring in the bar colour outside the strong border: one of the two is seen on any page.
        << "#peek-card { background-color: " << bar << "; border: 1px solid " << strong << "; border-radius: " << px(12) << "px " << px(12)
        << "px 0px 0px; box-shadow: 0px 0px 0px 1px " << bar << "; }\n"
        << "#peek-card.peek-full { border: none; border-radius: 0px; box-shadow: none; }\n"
        << "#peek-line { background-color: " << bar << "; border-bottom: 1px solid " << border << "; border-radius: " << px(11) << "px " << px(11)
        << "px 0px 0px; padding: " << px(4) << "px " << px(4) << "px " << px(4) << "px " << px(12) << "px; min-height: " << px(36) << "px; }\n"
        << "#peek-title { font-weight: 600; }\n"
        << "#peek-address { color: " << muted << "; font-size: " << px(12) << "px; }\n"
        << "#peek-line .plain-btn { border-color: " << border << "; }\n"
        << "#page-question entry { background-color: " << bg << "; background-image: none; color: " << fg << "; caret-color: " << accent_text
        << "; border: 1px solid " << border << "; }\n"
        << "#page-question .plain-btn { background-color: " << card << "; background-image: none; color: " << fg << "; border: none; border-radius: 999px; -gtk-outline-radius: 999px; min-width: " << px(64) << "px; min-height: " << px(36) << "px; padding: 0px " << px(16) << "px; font-weight: 600; }\n"
        << "#page-question .plain-btn:hover { background-color: " << border << "; }\n"
        << "#page-question .plain-btn.page-question-main, #page-question .plain-btn.main-btn, #ext-dialog .plain-btn.main-btn { background-color: " << accent << "; color: " << accent_fg << "; }\n"
        << "#page-question .plain-btn.page-question-main:hover, #page-question .plain-btn.main-btn:hover, #ext-dialog .plain-btn.main-btn:hover { background-color: " << tabcolors::mix_hex(accent, accent_fg, .10) << "; }\n"
        << "#page-question .plain-btn.page-question-main:focus { outline: " << px(2) << "px solid " << accent_fg << "; outline-offset: -" << px(4) << "px; }\n"
        // The box about several tabs (gtk_close_question.hpp): the lines of its list, and "Close all". A button that deletes
        // has no ground and is in the colour of danger (also in the question before downloads are cut off).
        << "#page-question .plain-btn.close-question-line { background-color: transparent; border-radius: " << px(8) << "px; -gtk-outline-radius: " << px(8) << "px; font-weight: 500; }\n"
        << "#page-question .plain-btn.close-question-line:hover { background-color: " << card << "; }\n"
        << "#page-question .plain-btn.close-question-all, #ext-dialog .plain-btn.ask-danger { background-color: transparent; color: " << danger << "; }\n"
        << "#ext-dialog .plain-btn.ask-danger { background-image: none; border: none; border-radius: 999px; -gtk-outline-radius: 999px; min-height: " << px(36) << "px; padding: 0px " << px(16) << "px; font-weight: 600; }\n"
        << "#page-question .plain-btn.close-question-all:hover, #ext-dialog .plain-btn.ask-danger:hover { background-color: " << card << "; }\n"
        << "#close-question-name { font-size: " << px(13) << "px; }\n"
        << "#close-question-site { color: " << muted << "; font-size: " << px(12) << "px; }\n"
        << "#cmd-bar { background-color: " << bg << "; border-top: 1px solid " << border << "; padding: " << px(4) << "px " << px(8) << "px; }\n"
        << "#cmd-prefix { color: " << accent_text << "; font-weight: bold; font-size: " << px(15) << "px; padding-right: 4px; }\n"
        << "#cmd-entry { background-color: " << bg << "; background-image: none; color: " << fg << "; caret-color: " << accent_text << "; border: none; padding: 2px 4px; font-weight: bold; }\n"
        << "#cmd-hint { color: " << muted << "; font-size: " << px(12) << "px; }\n"
        // 48 high at the bottom edge, no line; its action is a text button.
        << "#toast-bar { background-color: " << panel << "; padding: " << px(8) << "px " << px(16) << "px; min-height: " << px(32) << "px; }\n"
        << "#toast-bar button { background-color: transparent; background-image: none; border: none; color: " << accent_text << "; font-weight: 600; padding: 0px " << px(12) << "px; min-height: " << px(32) << "px; border-radius: " << px(8) << "px; -gtk-outline-radius: " << px(8) << "px; }\n"
        << "#toast-bar button:hover { background-color: " << card << "; }\n"
        << "#toast-lbl { color: " << fg << "; font-weight: 500; font-size: " << px(13) << "px; }\n"
        << "scrollbar slider { background-color: " << border << "; min-width: 6px; min-height: 6px; }\n"
        << "scrollbar { background-color: transparent; border: none; }\n";
    css << build_part_css(pal, px);
    css << build_url_field_css(pal, px, animations_enabled());  // after the parts: its buttons are smaller
    const std::string tabs_at = layout_on ? cfg.beta.get(beta::kTabPosition) : std::string();
    const bool own_tabs = own_tab_look(cfg);
    if (!own_tabs) css << build_strip_css(pal, tabs_at, px);
    // Window buttons: a 12px dot in a 24 x 32 target, at the start of the strip or of the toolbar (#win-row: website apps).
    // The sign inside shows while the group is pointed at or has the focus (class "signs").
    const bool buttons_on_strip = !own_tabs && (tabs_at.empty() || tabs_at == "top");
    css << "#win-row { background-color: " << bar << "; min-height: " << px(28) << "px; padding: 0px " << px(12) << "px; }\n"
        << "#win-btns { margin-right: " << px(8) << "px; }\n"
        << "#win-btns .traffic { min-width: " << px(24) << "px; min-height: " << px(32) << "px; padding: 0px; margin: 0px; border: none; background-color: transparent; background-image: none; box-shadow: none; }\n"
        << "#win-btns .traffic:focus { outline: " << px(2) << "px solid " << (buttons_on_strip ? pal.on_strip : focus) << "; outline-offset: -" << px(2) << "px; }\n"
        << "#win-btns .traffic label { min-width: " << px(12) << "px; min-height: " << px(12) << "px; border-radius: 999px; color: transparent; font-size: " << px(9) << "px; font-weight: 700; }\n";
    const auto dot = [&](const char* cls, const char* fill, const char* ring) {
        css << "#win-btns ." << cls << " label { background-color: " << fill << ";";
        if (pal.is_light) css << " box-shadow: inset 0px 0px 0px " << 1.5 * sc << "px " << ring << ";";
        css << " }\n";
    };
    dot("traffic-close", kTrafficClose, "#B3261E");
    dot("traffic-min", kTrafficMin, "#855D00");
    dot("traffic-zoom", kTrafficZoom, "#1B7A2E");
    css << "#win-btns.signs .traffic label { color: alpha(#000000, 0.55); }\n"
        << "#win-btns .traffic:active { opacity: 0.7; }\n"
        << "#win-btns .traffic:backdrop label { background-color: " << border << "; box-shadow: none; }\n";
    // Motion: 120ms ease-out on controls, 160ms on popovers; none at all when the user reduces motion.
    if (animations_enabled()) {
        css << ".icon-btn, .plain-btn, .tab-item, .tab-close, .tab-mute, .menu-row, .ws-pill, .ws-dot, #url-entry, #sec-badge { transition: background-color 120ms ease-out, color 120ms ease-out,"
            << " border-color 120ms ease-out, box-shadow 120ms ease-out, opacity 120ms ease-out; }\n"
            // New tab: the opacity fade runs with the 180ms revealer slide (open_tab).
            << ".tab-item { transition: background-color 120ms ease-out, color 120ms ease-out, border-color 120ms ease-out,"
            << " box-shadow 120ms ease-out, opacity 180ms ease-out; }\n"
            << ".tab-item.tab-new { opacity: 0; }\n"
            << "popover, popover.menu-popover { transition: opacity 160ms ease-out; }\n"
            // A page of the three-dot menu comes in.
            << "#menu-pop .menu-page { transition: opacity 160ms ease-out; }\n"
            << "#menu-pop .menu-page.menu-page-new { opacity: 0; }\n"
            << "#win-btns .traffic, #win-btns .traffic label { transition: background-color 120ms ease-out, color 120ms ease-out, opacity 120ms ease-out; }\n";
        if (cfg.suggestion_animation_enabled) {
            css << ".suggest-row { transition: background-color 120ms ease-out, color 120ms ease-out, border-color 120ms ease-out, opacity 160ms ease-out; }\n"
                << ".suggest-row.suggest-new { opacity: 0; }\n";
        } else {
            css << "popover.suggest-popover, .suggest-row { transition: none; }\n";
        }
    } else {
        css << ".icon-btn, .plain-btn, .tab-item, .tab-close, .tab-mute, .menu-row, .ws-pill, .ws-dot, #url-entry, #sec-badge, popover, popover.menu-popover,"
            << " #win-btns .traffic, #win-btns .traffic label, .suggest-row { transition: none; }\n";
    }
    if (layout_on) css << build_beta_css(cfg, pal, tc, px);
    css << corners::gtk_css(cfg.corner_style, cfg.ui_scale, reskin_control_radius(cfg), cfg.beta.get(beta::kTabStyle) != "classic");
    return css.str();
}

}  // namespace horeyeus
