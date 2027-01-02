// The repeating work of an open window as one slow step, so that an idle browser wakes as seldom as it can.
#pragma once
#include <string>

namespace horeyeus::quiet_timers {

inline constexpr unsigned kStepSeconds = 20;  // the recovery file is written at this rate
inline constexpr unsigned kMinuteSteps = 3;   // autosave and memory saver: every third step
inline constexpr unsigned kTrimMinutes = 10;

struct Step {
    bool recovery;  // keep the recovery file in step with the tabs
    bool minute;    // autosave and memory saver
    bool trim;      // free memory goes back to the system: after the first minute, then every ten
};

// What the step with this number does; the first step is number 1.
inline Step step(unsigned long number) {
    const bool minute = number != 0 && number % kMinuteSteps == 0;
    return {true, minute, minute && number / kMinuteSteps % kTrimMinutes == 1};
}

// The last text written to a file: an unchanged text is not written again.
class LastText {
public:
    bool changed(const std::string& text) const { return !known_ || text != text_; }
    void wrote(const std::string& text) { text_ = text; known_ = true; }
    void forget() { known_ = false; text_.clear(); }  // the file was removed

private:
    std::string text_;
    bool known_ = false;
};

}  // namespace horeyeus::quiet_timers
