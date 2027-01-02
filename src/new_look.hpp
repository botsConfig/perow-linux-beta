#pragma once
// The card "PEROW has a new look" of the start page (by roman a. s. arco): who is asked, what "Use the new look" sets
// and what "Undo" puts back. Pure: no GTK. config.ini keeps the answer as "new_look_asked".

#include "config.hpp"

#include <string>

namespace horeyeus::new_look {

// A profile from before the new look that was not asked yet. Not with a reskin, and not on an Ink theme already.
inline bool offer(const UserConfig& cfg) {
    return !cfg.new_look_asked && !cfg.beta.active() && cfg.theme != ThemeMode::InkNight && cfg.theme != ThemeMode::InkDay;
}

struct Before {
    ThemeMode theme;
    bool quiet_strip;
    std::string toolbar_buttons;
};

// Ink, as light or dark as the theme was, the tinted strip and the short toolbar.
inline Before use(UserConfig& cfg) {
    const Before before{cfg.theme, cfg.quiet_strip, cfg.toolbar_buttons};
    cfg.theme = cfg.palette().is_light ? ThemeMode::InkDay : ThemeMode::InkNight;
    cfg.quiet_strip = false;
    cfg.toolbar_buttons = toolbar_choice::kShort;
    cfg.new_look_asked = true;
    return before;
}

// All three back; the card stays answered.
inline void undo(UserConfig& cfg, const Before& before) {
    cfg.theme = before.theme;
    cfg.quiet_strip = before.quiet_strip;
    cfg.toolbar_buttons = before.toolbar_buttons;
}

inline void keep(UserConfig& cfg) { cfg.new_look_asked = true; }  // "Keep mine"

}  // namespace horeyeus::new_look
