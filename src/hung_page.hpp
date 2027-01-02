#pragma once
// A page that does not answer: the states of a tab, the times and the words (by roman a. s. arco). No GTK here.
//
//  * The engine needs about 5 seconds before it says that a page hangs, so the tab in front shows the bar at once.
//    A tab reported in the background shows it kChosenMs after it is chosen.
//  * Only a process ended by the browser itself, in a tab that was being stopped, counts as stopped. The rest are crashes.
//  * Nothing is written down.

#include "page_question.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace horeyeus::hung_page {

constexpr long long kChosenMs = 5000;   // a reported tab is chosen: this long until the bar
constexpr long long kPutOffMs = 20000;  // after "Wait"
constexpr std::size_t kMaxTitle = 24;   // characters of another tab's title

// The numbers of WebKitWebProcessTerminationReason.
constexpr int kCrashed = 0, kMemory = 1, kEndedByUs = 2;

enum class State { Fine, Waiting, Shown, PutOff, Stopping, Stopped };

// One per tab. Times are milliseconds of any clock that only goes forward.
struct Tab {
    State state = State::Fine;
    bool front = false;     // the chosen tab of its window
    bool debugger = false;  // developer tools are open for this tab
    bool together = false;  // stopped because another tab of its process was
    long long due = -1;     // when tick() has something to do; -1: no timer is needed

    bool may_show() const { return front && !debugger; }
    bool bar_visible() const { return state == State::Shown || (state == State::Stopping && front && !together); }
    bool buttons_enabled() const { return state == State::Shown; }
    bool stopped() const { return state == State::Stopped; }  // reload means "Load again"

    // ---- the engine ----
    void not_responsive() {
        if (state != State::Fine && state != State::Stopped) return;  // a stopped page that hangs is a new page
        together = false;
        due = -1;
        state = may_show() ? State::Shown : State::Waiting;
    }
    void responsive() {
        if (state == State::Waiting || state == State::Shown || state == State::PutOff) reset();
    }

    // ---- the window ----
    void comes_front(long long now) {
        if (front) return;
        front = true;
        if (state == State::Waiting && !debugger) due = now + kChosenMs;
    }
    void leaves_front() {
        front = false;
        hide();
    }
    void set_debugger(bool open, long long now) {
        if (debugger == open) return;
        debugger = open;
        if (open) hide();
        else if (state == State::Waiting && front) due = now + kChosenMs;
    }

    // Call when `due` is reached (earlier calls do nothing). True when the state changed.
    bool tick(long long now) {
        if (due < 0 || now < due) return false;
        due = -1;
        const State before = state;
        if (state == State::Waiting || state == State::PutOff) state = may_show() ? State::Shown : State::Waiting;
        return state != before;
    }

    // ---- the bar ----
    void wait_pressed(long long now) {
        if (state != State::Shown) return;
        state = State::PutOff;
        due = now + kPutOffMs;
    }
    // True once: end the process now. Then stopped_with_another() for the other tabs of the process.
    bool stop_pressed() {
        if (state != State::Shown) return false;
        state = State::Stopping;
        together = false;
        due = -1;
        return true;
    }
    void stopped_with_another() {
        if (state == State::Stopping) return;
        state = State::Stopping;
        together = true;
        due = -1;
    }

    // ---- the end ----
    // The web process has ended. True: show the stopped page. False: a crash, handled as always.
    bool process_ended(int reason) {
        due = -1;
        if (reason == kEndedByUs && state == State::Stopping) {
            state = State::Stopped;
            return true;
        }
        reset();
        return false;
    }
    // "Load again", reload, or any other page is loaded in the tab. True when the tab showed the stopped page.
    bool load_again() {
        const bool was = stopped();
        reset();
        return was;
    }

  private:
    void hide() {  // out of sight: no bar and no waiting for one; "Wait" goes on counting
        if (state == State::Shown) state = State::Waiting;
        if (state == State::Waiting) due = -1;
    }
    void reset() {
        state = State::Fine;
        together = false;
        due = -1;
    }
};

// ==================== WORDS ====================
// English, for ui_i18n::say(). Titles are plain text: a label takes them as text, never as markup.
inline const char* bar_text() { return "This page is not answering."; }
inline const char* alert_text() { return "This page is not answering. Wait or stop the page."; }
inline const char* wait_button() { return "Wait"; }
inline const char* stop_button() { return "Stop the page"; }

inline std::string short_title(const std::string& title) { return page_question::clean(title, false, true, kMaxTitle); }

// The line about the other tabs of the process; empty when there are none. `titles`: one for every such tab.
inline std::string also_stops(const std::vector<std::string>& titles) {
    const std::size_t n = titles.size();
    if (!n) return {};
    const std::string first = "\"" + short_title(titles[0]) + "\"";
    if (n == 1) return "This also stops 1 other tab: " + first + ".";
    const std::string second = "\"" + short_title(titles[1]) + "\"";
    const std::string start = "This also stops " + std::to_string(n) + " other tabs: " + first;
    if (n == 2) return start + " and " + second + ".";
    return start + ", " + second + " and " + std::to_string(n - 2) + " more.";
}

}  // namespace horeyeus::hung_page
