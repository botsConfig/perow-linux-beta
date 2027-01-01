#pragma once
// The decisions of the macOS toolbar, side panel and downloads list that need no Apple class (by roman a. s. arco):
// where the added buttons stand, the words of the security pill, when a panel shows or closes, what may continue a
// paused download. Pure, unit tested on every system (tests/test_m06.inc).

#include "capture_state.hpp"            // capture_state::first_stop ("question_bar")
#include "command_palette.hpp"          // addrbar::Security
#include "download_resume_api.hpp"      // download_resume::facts_of
#include "downloads_panel_api.hpp"      // downloads_panel::Row
#include "download_resume_state.hpp"    // dl_pause::State, step
#include "navigation.hpp"               // clean_pasted_input
#include "side_panel_data.hpp"          // side_panel::clamp_width, kMinWindowWidth

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace horeyeus::mac_panels {

// ==================== TOOLBAR ====================
// The side panel button and "What is playing" are not part of the shared toolbar plan (chrome_layout.hpp). As on Linux
// and Windows: the side panel button stands right of the bookmark button and is not there without it; "What is playing"
// stands right of the downloads button, and before the menu in a toolbar without one. View() stands for "not there".
template <class View>
std::vector<View> with_extras(const std::vector<View>& planned, View bookmark, View downloads, View menu, View side, View playing) {
    const View none{};
    const bool has_downloads = downloads != none && std::find(planned.begin(), planned.end(), downloads) != planned.end();
    std::vector<View> out;
    for (const View& v : planned) {
        if (!has_downloads && playing != none && menu != none && v == menu) out.push_back(playing);
        out.push_back(v);
        if (side != none && bookmark != none && v == bookmark) out.push_back(side);
        if (playing != none && has_downloads && v == downloads) out.push_back(playing);
    }
    return out;
}

// How long an added button stays in a narrow window (NSStackView visibility priority, higher stays longer). Sound of a
// website never pushes the security pill out, so "What is playing" goes first.
inline constexpr float kPlayingPriority = 150, kSecurityPriority = 180, kKeyPriority = 230, kSidePriority = 240;

struct Badge {
    const char* word;  // a text of ui_i18n ("Driftline" is a name)
    bool warn;         // red, as on Linux
};
inline Badge badge_of(addrbar::Security s) {
    switch (s) {
        case addrbar::Security::Driftline: return {"Driftline", false};
        case addrbar::Security::Secure: return {"Secure", false};
        case addrbar::Security::Local: return {"Local", false};
        case addrbar::Security::NotSecure: break;
    }
    return {"Not secure", true};
}

// ==================== SIDE PANEL ====================
// `window_width` in points, `scale` the interface scale. Not shown in media full screen and in a narrow window; the
// remembered state stays.
inline bool side_panel_shows(bool open, double window_width, double scale, bool media_full_screen) {
    return open && !media_full_screen && window_width >= side_panel::kMinWindowWidth * scale;
}

// The width to remember after the edge was dragged to `points` from the panel's left side.
inline int width_after_drag(double points, double scale) {
    return side_panel::clamp_width(static_cast<int>(std::lround(points / (scale > 0 ? scale : 1.0))));
}

// ==================== PAGES ====================
// A built-in page is served under perow:// on macOS: data of the user is run only there.
inline std::string only_mac_builtin(const std::string& code) { return "if(location.protocol==='perow:'){" + code + "}"; }

// ==================== DOWNLOADS ====================
// What of the list has to be built again: another set of rows, buttons or bars. Names, lines and percents are written
// into the rows that stand, so a press in progress is not lost.
inline std::string list_shape(const std::vector<downloads_panel::Row>& rows, const std::string& asking) {
    std::string out = asking;
    for (const auto& r : rows) {
        out += '\n' + r.id + (r.warn ? "w" : "") + (r.line.empty() ? "" : "l") +
               (r.percent >= 0 ? "p" : r.running ? "r" : "") + (r.finished_behind ? "f" : "");
        for (const auto& b : r.buttons) out += '\t' + b.label + ' ' + b.message;
    }
    return out;
}

// The server broke off a download that can be continued and the engine handed over what is needed for it.
inline dl_pause::State broke(dl_pause::State s, bool has_resume_data) {
    if (s.phase != dl_pause::Phase::Running || !s.part || !has_resume_data) return s;
    return dl_pause::step(dl_pause::step(s, dl_pause::Event::Broke), dl_pause::Event::Kept);
}

// The engine's answer to Pause: with resume data the download is held, without it there is nothing to continue.
inline dl_pause::State pause_answered(dl_pause::State s, bool has_resume_data) {
    if (s.phase != dl_pause::Phase::Pausing) return s;
    if (has_resume_data) return dl_pause::step(s, dl_pause::Event::Kept);
    return {dl_pause::Phase::Dead, false};
}

// Where a held download may go on. A download of an isolated or Tor tab only in that same tab, which holds its
// cookies and its route; nothing goes on while the whole browser is set to Tor and the download did not start in one.
enum class ContinueIn { OwnView, SharedProfile, NoPrivateTab, NotOverTor };
inline ContinueIn continue_in(bool is_private, bool own_view_open, bool tor_whole_browser) {
    if (is_private) return own_view_open ? ContinueIn::OwnView : ContinueIn::NoPrivateTab;
    if (tor_whole_browser) return ContinueIn::NotOverTor;
    return own_view_open ? ContinueIn::OwnView : ContinueIn::SharedProfile;
}

// ==================== PASTE AND GO ====================
// The clipboard as the address bar takes it: at most 20,000 bytes, never cut inside a character.
inline std::string pasted_address(std::string raw) {
    if (raw.size() > 20000) {
        std::size_t cut = 20000;
        while (cut > 0 && (static_cast<unsigned char>(raw[cut]) & 0xC0) == 0x80) --cut;
        raw.resize(cut);
    }
    return clean_pasted_input(raw);
}

// ==================== FOR THE MERGER: M-03 AND M-07 ====================
// WEAK DEFAULTS of the four functions the toolbar calls. Each one uses the member of BrowserApp::Impl when it exists
// and does its default otherwise, so the packages that add them need no change here:
//   M-03  mac_key_state()        a struct with shown, dot, open and tip (its mac_sign_in::KeyState)
//         mac_key_clicked()      the key button: the list of saved logins    (default: the passwords page)
//   M-07  mac_playing_visible()  whether the "What is playing" button shows  (default: never)
//         mac_playing_clicked()  that button was pressed                     (default: nothing)
// Their lists can be anchored on Impl::mac_tb_anchor(Impl::mac_key_btn / mac_playing_btn), and a change of state is
// shown by Impl::update_toolbar_state().
// The key button: whether it is there, its dot, whether its list is open, and its own words ("" when it has none).
struct KeyLook {
    bool shown = false, dot = false, open = false;
    std::string tip;
};
template <class App>
KeyLook key_look(App& app, bool shown_alone) {  // `shown_alone`: the button without M-03
    if constexpr (requires { app.mac_key_state().dot; }) {
        const auto s = app.mac_key_state();
        return {s.shown, s.dot, s.open, s.tip};
    } else {
        return {shown_alone, false, false, {}};
    }
}
template <class App>
void key_clicked(App& app) {
    if constexpr (requires { app.mac_key_clicked(); }) app.mac_key_clicked();
    else app.mac_key_default();
}
template <class App>
bool playing_visible(App& app) {
    if constexpr (requires { app.mac_playing_visible(); }) return app.mac_playing_visible();
    else return false;
}
template <class App>
void playing_clicked(App& app) {
    if constexpr (requires { app.mac_playing_clicked(); }) app.mac_playing_clicked();
}

}  // namespace horeyeus::mac_panels
