#pragma once
// Which optional toolbar buttons are shown (by roman a. s. arco): the list, the setting "toolbar_buttons" in
// config.ini and the messages of Settings, Appearance, "Toolbar". Pure: no GTK; config.hpp includes this file.

#include <optional>
#include <string>

namespace horeyeus::toolbar_choice {

struct Button { const char* name; const char* label; };

// In the order in which the setting is written and Settings lists them.
inline constexpr Button kButtons[] = {
    {"home", "Home"},           {"side", "Side panel"},   {"downloads", "Downloads"},     {"passwords", "Passwords"},
    {"ai", "PEROW AI"},         {"shield", "Privacy shield"}, {"settings", "Settings"},   {"extensions", "Extensions"},
};

// A config.ini from before the setting has no line: the toolbar as it was. Downloads appears with the first download.
inline constexpr const char* kBefore = "home,side,passwords,ai,shield,settings,extensions";
inline constexpr const char* kShort = "downloads,extensions";  // a new profile, "Only the short toolbar"
inline constexpr const char* kAll = "home,side,downloads,passwords,ai,shield,settings,extensions";

// What gives way when the window gets narrow, first first. "playing" and "command" are buttons without a switch and
// "forward" too; Back, Reload, the address field, Settings and Menu are not listed and always stay.
inline constexpr const char* kHideOrder[] = {"playing", "ai",      "passwords", "side",   "command",
                                             "downloads", "forward", "home",      "shield", "extensions"};
inline constexpr int kHideCount = static_cast<int>(sizeof(kHideOrder) / sizeof(kHideOrder[0]));

// The narrow-window step from which this button is hidden, 1 to kHideCount; 0: never.
inline int hide_rank(const std::string& name) {
    for (int i = 0; i < kHideCount; ++i)
        if (name == kHideOrder[i]) return i + 1;
    return 0;
}

inline bool known(const std::string& name) {
    for (const Button& b : kButtons)
        if (name == b.name) return true;
    return false;
}

inline bool shown(const std::string& list, const std::string& name) {
    return known(name) && ("," + list + ",").find("," + name + ",") != std::string::npos;
}

// Known names only, each once, in the order above. "" is valid: every optional button is off.
inline std::string sanitize(const std::string& list) {
    std::string out;
    for (const Button& b : kButtons)
        if (shown(list, b.name)) out += (out.empty() ? "" : ",") + std::string(b.name);
    return out;
}

inline std::string with(const std::string& list, const std::string& name, bool on) {
    std::string out;
    for (const Button& b : kButtons)
        if (name == b.name ? on : shown(list, b.name)) out += (out.empty() ? "" : ",") + std::string(b.name);
    return out;
}

// The list after "<name>:<0|1>" of cfg_toolbar_button:, where the names "short" and "all" (with 1) are the two
// buttons under the switches. nullopt: not a message of this setting.
inline std::optional<std::string> after_message(const std::string& list, const std::string& payload) {
    const size_t colon = payload.find(':');
    if (colon == std::string::npos) return std::nullopt;
    const std::string name = payload.substr(0, colon), value = payload.substr(colon + 1);
    if (value != "0" && value != "1") return std::nullopt;
    if (value == "1" && name == "short") return std::string(kShort);
    if (value == "1" && name == "all") return std::string(kAll);
    if (!known(name)) return std::nullopt;
    return with(list, name, value == "1");
}

// The names of the buttons that are on, for "Changed settings".
inline std::string labels(const std::string& list) {
    std::string out;
    for (const Button& b : kButtons)
        if (shown(list, b.name)) out += (out.empty() ? "" : ", ") + std::string(b.label);
    return out.empty() ? std::string("None") : out;
}

}  // namespace horeyeus::toolbar_choice
