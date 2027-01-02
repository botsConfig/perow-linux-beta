#pragma once
// How often a browser window may draw: pure logic, no GTK in here. The GTK side is gtk_frame_rate.hpp.

#include <cstdint>
#include <cstring>

namespace horeyeus::frame_rate {

constexpr int64_t kDefaultIntervalUs = 16667;  // what GDK takes when it does not know the monitor
constexpr int64_t kHiddenAfterUs = 100000;     // no answer from the compositor for this long: the window is not on show

// Microseconds of one picture on a monitor with this rate (in 1/1000 Hz, as GDK gives it). 0: unknown or not believable.
inline int64_t interval_us(int millihertz) {
    if (millihertz < 20000 || millihertz > 1000000) return 0;
    return 1000000000LL / millihertz;
}

// The same while drawing is limited (on battery): a faster monitor gets 60 pictures a second, one at about 60 Hz or
// slower keeps its own rate.
inline int64_t interval_us(int millihertz, bool limited) {
    const int64_t own = interval_us(millihertz);
    return limited && own && millihertz > 61000 ? kDefaultIntervalUs : own;
}

// What is known about the power supply; filled by gtk_power.hpp. A port that does not ask has no battery.
struct Power {
    bool battery = false;     // the computer has one
    bool on_battery = false;  // and runs on it now
};
inline Power& power() {
    static Power p;
    return p;
}
inline bool has_battery() { return power().battery; }

// Whether a window draws less often: the setting is on, the computer runs on its battery, and no page fills the screen.
inline bool limits(bool setting, const Power& p, bool full_screen_page) {
    return setting && p.battery && p.on_battery && !full_screen_page;
}

// Whether the frame clock needs help. On X11 GDK asks the window manager, and there it is right already.
inline bool helps_on(const char* display_type) {
    return display_type && std::strcmp(display_type, "GdkWaylandDisplay") == 0;
}

// A window that is covered, minimised or on another workspace gets no answer to its frame requests.
// Such a window keeps GDK's own slow pace: nobody sees more.
struct OnShow {
    bool waiting = false;
    int64_t asked_us = 0;
    bool must_ask() const { return !waiting; }
    void asked(int64_t now) { waiting = true; asked_us = now; }
    void answered() { waiting = false; }
    bool yes(int64_t now) const { return !waiting || now - asked_us < kHiddenAfterUs; }
};

// GDK has no function to set the interval of a frame, only one to read it. `words` is its GdkFrameTimings seen as
// 64-bit words: [1] frame counter, [3] frame time, then the interval at [7] (GTK 3.24 with smoothed times) or [6]
// (before). Nothing is written unless the known values stand where they are expected and the place is still empty,
// and a write that the read function does not confirm is taken back. False: the layout is not known.
template <typename ReadInterval>
bool put_interval(int64_t* words, int64_t counter, int64_t frame_time, int64_t interval, ReadInterval read) {
    if (!words || interval <= 0 || frame_time == 0 || words[1] != counter || words[3] != frame_time) return false;
    if (read() != 0) return true;  // GDK knows it by itself
    for (const int place : {7, 6}) {
        if (words[place] != 0) continue;
        words[place] = interval;
        if (read() == interval) return true;
        words[place] = 0;
    }
    return false;
}

}  // namespace horeyeus::frame_rate
