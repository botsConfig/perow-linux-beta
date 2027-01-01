#pragma once
// What a port keeps about a tab's sound (by roman a. s. arco), for a port whose engine has no "this view plays sound"
// signal: a script in every frame says when its own media start and stop (sound_watch_script), and the times of
// playing.hpp follow from that. Nothing here depends on a toolkit, and nothing is stored.

#include "playing.hpp"

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>

namespace horeyeus::playing {

inline constexpr std::size_t kMaxSoundFrames = 64;  // frames of one tab that are heard at once
inline constexpr std::size_t kMaxFrameId = 16;

// For the script world of the video tools, in every frame. Posts "<frame id>:1" when the frame starts to be heard and
// "<frame id>:0" when it stops; `handler` is the name of a message handler registered in that world only.
inline std::string sound_watch_script(const std::string& handler) {
    return "(function () {\n'use strict';\nif (window.__perowSound) return;\nwindow.__perowSound = 1;\n"
           "var id = Math.random().toString(36).slice(2, 10) || 'frame', last = false;\n"
           "function say(on) {\n"
           "  if (on === last) return;\n"
           "  last = on;\n"
           "  try { window.webkit.messageHandlers." + handler + ".postMessage(id + (on ? ':1' : ':0')); } catch (e) {}\n"
           "}\n"
           "function check() {\n"
           "  var on = false;\n"
           "  document.querySelectorAll('video,audio').forEach(function (m) {\n"
           "    if (!m.paused && !m.ended && !m.muted && m.volume > 0) on = true;\n"
           "  });\n"
           "  say(on);\n"
           "}\n"
           "['play', 'playing', 'pause', 'ended', 'volumechange', 'emptied'].forEach(function (name) {\n"
           "  document.addEventListener(name, function () { setTimeout(check, 0); }, true);\n"
           "});\n"
           "window.addEventListener('pagehide', function () { say(false); });\n"
           "window.addEventListener('pageshow', function () { check(); });\n"
           "})();";
}

// The frames of one tab that are heard.
struct SoundFrames {
    std::set<std::string> heard;

    bool audible() const { return !heard.empty(); }
    // One message of the script. False for anything else, which changes nothing.
    bool note(const std::string& message) {
        const std::size_t colon = message.find(':');
        if (colon == std::string::npos || colon == 0 || colon > kMaxFrameId || message.size() != colon + 2) return false;
        for (std::size_t i = 0; i < colon; ++i) {
            const char c = message[i];
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return false;
        }
        const char state = message[colon + 1];
        if (state != '0' && state != '1') return false;
        if (state == '0') heard.erase(message.substr(0, colon));
        else if (heard.size() < kMaxSoundFrames) heard.insert(message.substr(0, colon));
        return true;
    }
};

// A tab's sound started or stopped.
inline void sound_changed(Since& since, bool sound, std::int64_t now) {
    if (sound) {
        since.silent = 0;
        if (!since.started) since.started = now;
        return;
    }
    if (since.started && !since.silent && now - since.started >= kListAfter) since.heard = true;
    if (!since.heard) since.started = 0;  // too short to be listed: the two seconds count anew
    else if (!since.silent) since.silent = now;
}

// Time passed. True when the row ended or its media went long enough ago: what was known is to be thrown away, so that
// a new sound of the page has to last two seconds again.
inline bool settle(Since& since, const Info& info, std::int64_t now) {
    if (since.started && !since.silent && now - since.started >= kListAfter) since.heard = true;
    return since.heard && since.silent && !listed(since, info, now);
}

}  // namespace horeyeus::playing
