#pragma once
// The words on the pointer over the toolbar's buttons (by roman a. s. arco), the same as on Linux: which button, its
// name (a text of ui_i18n) and the key action whose first key combination follows it. Pure data for the Windows and
// macOS ports; each maps Button to its own control.

#include <cstddef>
#include <string>

namespace horeyeus::toolbar_tips {

enum class Button { Back, Forward, Reload, Home, PageInfo, Bookmark, SidePanel, Downloads, Passwords, Playing, Ai, Privacy,
                    Settings, Extensions, Menu, NewTab };

struct Tip {
    Button button;
    const char* name;    // "" for the privacy shield: privacy_name()
    const char* action;  // "" when the button has no key
};

inline constexpr Tip kTips[] = {
    {Button::Back, "Back", "back"}, {Button::Forward, "Forward", "forward"}, {Button::Reload, "Reload / stop", "reload"},
    {Button::Home, "Home", ""}, {Button::PageInfo, "Page info", ""}, {Button::Bookmark, "Bookmark this page", "bookmark"},
    {Button::SidePanel, "Side panel", "side_panel"}, {Button::Downloads, "Downloads", "downloads"},
    {Button::Passwords, "Sign in with a saved password", "sign_in"}, {Button::Playing, "What is playing", ""},
    {Button::Ai, "PEROW AI", "ai_panel"}, {Button::Privacy, "", ""}, {Button::Settings, "Settings", "settings"},
    {Button::Extensions, "Extensions", ""}, {Button::Menu, "Menu", ""}, {Button::NewTab, "New Tab", "new_tab"}};

// The privacy shield's name carries its counts.
inline std::string privacy_name(std::size_t trackers, std::size_t cookies) {
    return "Privacy shield: trackers " + std::to_string(trackers) + ", cookies " + std::to_string(cookies);
}

}  // namespace horeyeus::toolbar_tips
