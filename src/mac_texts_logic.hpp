#pragma once
// How the macOS chrome words its texts (by roman a. s. arco). No Apple classes; unit-tested on Linux
// (tests/test_m10.inc). The words themselves come from ui_i18n.hpp.

#include "builtin_pages.hpp"  // shortcut_keys: the Mac symbols of a shortcut
#include "ui_i18n.hpp"

#include <string>

namespace horeyeus::mac_texts {

// A shortcut as keybinds::display() writes it ("Ctrl+Shift+T") as the Mac shows it, key names in the window's
// language. For labels only: what is stored, compared or parsed stays English.
inline std::string keys(const std::string& shown) {
    std::string out;
    for (const std::string& key : shortcut_keys(shown, true)) out += ui_i18n::say_keys(key);
    return out;
}

// A listed name, translated, with its keys behind it when it has any.
inline std::string tip(const std::string& name, const std::string& shown) {
    const std::string said = ui_i18n::say(name);
    return shown.empty() ? said : said + " (" + keys(shown) + ")";
}

// The refusal of a shortcut without a modifier (port_common.hpp) names the keys of a PC: the Mac's instead, in the
// translated sentence. Every other note stays as it is (the window translates it).
inline std::string modifier_words(const std::string& note) {
    if (note.find("Add Ctrl, Alt or Super") == std::string::npos) return note;
    std::string said = ui_i18n::say(note);
    const std::pair<std::string, std::string> names[] = {{ui_i18n::say_keys("Ctrl"), "\xE2\x8C\x98"}, {"Ctrl", "\xE2\x8C\x98"},
                                                       {ui_i18n::say_keys("Alt"), "\xE2\x8C\xA5"}, {"Super", "Control"}};
    for (const auto& [pc, mac] : names) {
        const size_t at = said.rfind(pc);  // the last one: the refused keys stand before the advice
        if (at != std::string::npos) said.replace(at, pc.size(), mac);
    }
    return said;
}

// "How should <host> open?". The translated list has it only as the start of Linux's question, whose answers follow
// after two spaces; the Mac asks with buttons, so only the question is taken.
inline std::string open_question(const std::string& host) {
    const std::string whole = ui_i18n::say("How should " + host + " open?  1 Isolated   2 Tor   Enter Standard   Esc Cancel");
    return whole.substr(0, whole.find("  "));
}

}  // namespace horeyeus::mac_texts
