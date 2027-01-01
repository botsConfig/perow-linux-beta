#pragma once
// Saved passwords in web pages on macOS, the part that needs no Apple class (by roman a. s. arco): the script of the
// save offer, what the list holds, its keyboard rules and the check of who sent a message. The scripts, the choice of
// fields and the words are those of sign_in.hpp and save_login.hpp, used as on Linux and Windows.

#include "save_login.hpp"
#include "save_login_waiting.hpp"
#include "sign_in.hpp"
#include "sign_in_port.hpp"

#include <string>
#include <utility>
#include <vector>

namespace horeyeus::mac_sign_in {

inline constexpr const char* kSaveHandler = "perowVault";  // the message handler of the save listener, in its world

// The save listener of the main frame, for the vault's script world. It scans after a submit nothing cancelled and
// hands the answer (which holds the password) to the browser's handler of that world, which page scripts cannot reach.
inline std::string offer_script() {
    return std::string("window.") + sign_in_port::kOfferBinding + "=function(j){try{window.webkit.messageHandlers." +
           kSaveHandler + ".postMessage(j);}catch(e){}};" + sign_in_port::offer_script();
}

// A tab whose pages get no watcher and no save listener, and whose messages are not listened to.
inline bool private_tab(bool isolated, bool tor_tab, bool tor_whole_browser, bool goudp) {
    return isolated || tor_tab || tor_whole_browser || goudp;
}

// The origin WebKit reports for the frame that sent a message against the address the tab shows. WebKit writes the
// standard port as 0 and may leave the brackets of an IPv6 host out.
inline bool origin_matches(const std::string& protocol, const std::string& host, long port, const std::string& uri) {
    if ((protocol != "https" && protocol != "http") || host.empty() || port < 0 || port > 65535) return false;
    const bool bare6 = host.find(':') != std::string::npos && host.front() != '[';
    const std::string sender = save_login::origin_of(protocol + "://" + (bare6 ? "[" + host + "]" : host) +
                                                     (port > 0 ? ":" + std::to_string(port) : std::string()));
    return !sender.empty() && sender == save_login::origin_of(uri);
}

// What the key button shows. `tip` is translated already.
struct KeyState {
    bool shown = false;  // the password manager is on
    bool dot = false;    // this page has a sign-in field and the list did not come by itself
    bool open = false;   // the list under the button is open
    std::string tip;
};

// ==================== WHAT THE LIST HOLDS ====================
enum class Kind { Heading, Note, Login, Entry, Button, Error, Separator, Foot };
enum class Act { None, Fill, Manage, Lock, Unlock, SetUp };
struct Item {
    Kind kind = Kind::Note;
    std::string text;  // English, translated when drawn; a user name is shown as it is
    std::string id;    // of the login
    Act act = Act::None;
    bool muted = false, enabled = true, name = false;  // name: `text` is a user name, never translated
    bool action() const { return enabled && (kind == Kind::Login || kind == Kind::Button || kind == Kind::Foot); }
};

inline std::string heading_for(const sign_in::State& state, const std::string& site) {
    if (!state.vault) return "No passwords are saved yet.";
    return state.unlocked ? sign_in::title_for(site) : std::string("Unlock your passwords to sign in");
}

inline std::vector<Item> items(const sign_in::State& state, const std::string& site,
                               const std::vector<sign_in::Row>& logins, bool by_hand) {
    std::vector<Item> out;
    const auto add = [&out](Kind kind, const std::string& text, Act act = Act::None) {
        Item item;
        item.kind = kind;
        item.text = text;
        item.act = act;
        out.push_back(std::move(item));
    };
    if (!state.vault) {
        add(Kind::Note, heading_for(state, site));
        add(Kind::Button, "Set up", Act::SetUp);
        return out;
    }
    if (!state.unlocked) {
        add(Kind::Heading, heading_for(state, site));
        add(Kind::Entry, "Master password");
        add(Kind::Button, "Unlock", Act::Unlock);
        out.back().enabled = false;  // until something is typed
        add(Kind::Error, "");
    } else if (logins.empty()) {
        add(Kind::Note, sign_in::nothing_for(site));
        out.back().muted = true;
    } else {
        add(Kind::Heading, heading_for(state, site));
        for (const sign_in::Row& row : logins) {
            const bool unnamed = row.name.empty();
            add(Kind::Login, unnamed ? std::string("(no username)") : row.name, Act::Fill);
            out.back().id = row.id;
            out.back().muted = unnamed;
            out.back().name = !unnamed;
        }
    }
    if (by_hand) {
        add(Kind::Separator, "");
        add(Kind::Foot, "Open passwords", Act::Manage);
        add(Kind::Foot, "Lock", Act::Lock);
        out.back().enabled = state.unlocked;
    }
    return out;
}

// What Up, Down and Tab go through, as positions in `list`.
inline std::vector<int> stops(const std::vector<Item>& list, bool busy) {
    std::vector<int> out;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].action() || (list[i].kind == Kind::Entry && !busy)) out.push_back(static_cast<int>(i));
    return out;
}

// ==================== KEYS ====================
enum class Key { Other, Escape, Up, Down, Tab, Enter, Space };
// The key codes of a Mac keyboard: they name the key, whatever the layout.
inline Key key_of(unsigned short code) {
    switch (code) {
        case 53: return Key::Escape;
        case 126: return Key::Up;
        case 125: return Key::Down;
        case 48: return Key::Tab;
        case 36:
        case 76: return Key::Enter;  // Return and the keypad's Enter
        case 49: return Key::Space;
        default: return Key::Other;
    }
}

// A row or button is chosen when a key that went down on it comes up again: a held Enter chooses nothing, and the page
// that gets the keyboard back after a fill sees no repeat of it.
struct PressArm {
    int item = -1;
    Key key = Key::Other;
    void down(Key k, int focus, bool on_action, bool repeat) {
        if (!sign_in_port::press_arms(repeat, on_action)) return;
        item = focus;
        key = k;
    }
    // The position to act on, -1 for none.
    int up(Key k, int focus) {
        if (item < 0 || k != key) return -1;
        const int at = item;
        item = -1;
        return at == focus ? at : -1;
    }
};

}  // namespace horeyeus::mac_sign_in
