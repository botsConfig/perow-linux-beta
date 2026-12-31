#pragma once
// Camera, microphone and screen in use (by roman a. s. arco): which use the bar shows and what it says. Pure logic;
// the Linux bar is gtk_capture_bar.hpp.

#include <cstddef>
#include <string>
#include <vector>

namespace horeyeus::capture_state {

// State of one device as the web engine reports it.
constexpr int kNone = 0;    // not used
constexpr int kActive = 1;  // recording
constexpr int kMuted = 2;   // paused: the page gets a black picture and silence

struct Use {
    std::string host;
    int camera = kNone, microphone = kNone, display = kNone;
    bool front = false;     // the page is in the tab in front
    bool isolated = false;  // an isolated tab
    unsigned order = 0;     // larger = started later
};

inline bool in_use(const Use& u) { return u.camera != kNone || u.microphone != kNone || u.display != kNone; }

// The use the bar speaks about: the page in front, otherwise the one that started last. nullptr = nothing is in use.
inline const Use* shown(const std::vector<Use>& uses) {
    const Use* best = nullptr;
    for (const Use& u : uses) {
        if (!in_use(u)) continue;
        if (u.front) return &u;
        if (!best || u.order > best->order) best = &u;
    }
    return best;
}

// Paused means that nothing is recording any more: every device that is in use is muted.
inline bool paused(const Use& u) {
    return in_use(u) && u.camera != kActive && u.microphone != kActive && u.display != kActive;
}

// The sentence on the bar about the page itself. What text() adds stands apart, so that each part can be translated.
inline std::string sentence(const Use& u) {
    if (!in_use(u)) return std::string();
    const bool cam = u.camera != kNone, mic = u.microphone != kNone, screen = u.display != kNone;
    const bool both = cam && mic;
    const std::string devices = both ? "Camera and microphone" : cam ? "Camera" : "Microphone";
    const std::string verb = both ? " are" : " is";
    std::string out;
    if (!cam && !mic)
        out = paused(u) ? "Your screen is paused for " : "Your screen is shared with ";
    else if (paused(u))
        out = devices + (screen ? " and your screen are" : verb) + " paused for ";
    else
        out = devices + verb + (screen ? " in use and your screen is shared with " : " in use by ");
    return out + u.host;
}
inline std::string isolated_part(const Use& u) { return in_use(u) && u.isolated ? ", an isolated tab" : ""; }
inline std::string others_part(const Use& u, size_t others) {
    return in_use(u) && others > 0 ? " and " + std::to_string(others) + " more" : std::string();
}

// The whole sentence on the bar. others = how many more pages use a device.
inline std::string text(const Use& u, size_t others) { return sentence(u) + isolated_part(u) + others_part(u, others); }

// Stands before the title of a tab that is recording ("" when it is not, or while it is paused).
inline std::string tab_prefix(const Use& u) {
    if (u.camera == kActive) return "Camera on, ";
    if (u.microphone == kActive) return "Microphone on, ";
    return std::string();
}

// The action "question_bar" puts the keyboard on the first of these that is on the screen, in this order.
enum class KeyStop { Permission, SaveLogin, Capture, Toast, None };
inline KeyStop first_stop(bool permission, bool save_login, bool capture, bool toast) {
    return permission ? KeyStop::Permission : save_login ? KeyStop::SaveLogin : capture ? KeyStop::Capture
           : toast ? KeyStop::Toast : KeyStop::None;
}

}  // namespace horeyeus::capture_state
