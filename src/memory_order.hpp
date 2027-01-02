// Which tabs give their memory back when the system runs short of it, and in which order. Pure logic; the Linux side
// is gtk_low_memory.hpp and BrowserApp::memory_pressure.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace horeyeus::memory_order {

// The warning levels of GMemoryMonitor.
inline constexpr int kLow = 50;
inline constexpr int kMedium = 100;
inline constexpr int kCritical = 255;

inline constexpr int64_t kGapSeconds = 10;  // between two rounds

struct Tab {
    uint64_t id = 0;
    int64_t last_used = 0;         // larger = used later
    bool front_workspace = false;  // in the workspace that is shown
    // Each of these is a reason to stay loaded.
    bool in_front = false;
    bool split = false;
    bool typed = false;      // text typed in and not saved
    bool sound = false;
    bool capture = false;    // camera, microphone or screen in use
    bool download = false;   // a download it started is running
    bool pinned = false;
    bool isolated = false;   // the page would be lost
    bool tor = false;        // the page would be lost
    bool goudp = false;
    bool builtin = false;    // not a web page
    bool loading = false;
    bool fullscreen = false;
    bool held = false;       // its view is shown outside the tab area
    bool reloads = false;    // "Reload by itself"
    bool asleep = false;
    bool never_loaded = false;
};

inline bool stays(const Tab& t) {
    return t.in_front || t.split || t.typed || t.sound || t.capture || t.download || t.pinned || t.isolated || t.tor ||
           t.goudp || t.builtin || t.loading || t.fullscreen || t.held || t.reloads || t.asleep || t.never_loaded;
}

// The tabs that may be unloaded, the first to go first: other workspaces before the shown one, then the longest unused.
inline std::vector<uint64_t> order(std::vector<Tab> tabs) {
    tabs.erase(std::remove_if(tabs.begin(), tabs.end(), [](const Tab& t) { return stays(t); }), tabs.end());
    std::stable_sort(tabs.begin(), tabs.end(), [](const Tab& a, const Tab& b) {
        if (a.front_workspace != b.front_workspace) return !a.front_workspace;
        return a.last_used < b.last_used;
    });
    std::vector<uint64_t> out;
    for (const Tab& t : tabs) out.push_back(t.id);
    return out;
}

// How many of the candidates a warning of this level unloads. Low: only the caches are dropped.
inline size_t how_many(int level, size_t candidates) {
    if (level >= kCritical) return candidates;
    if (level >= kMedium) return candidates == 0 ? 0 : std::max<size_t>(1, candidates / 2);
    return 0;
}

// One warning's round: which tabs to ask next. A tab that refuses (typed text, or it changed meanwhile) is left out of
// the number to reach and the next candidate takes its place.
class Round {
  public:
    Round(std::vector<uint64_t> order, int level) : order_(std::move(order)), level_(level) {}
    // The tabs to ask now; each one is answered with answer().
    std::vector<uint64_t> take() {
        std::vector<uint64_t> out;
        while (next_ < order_.size() && slept_ + waiting_ < how_many(level_, order_.size() - refused_)) {
            out.push_back(order_[next_++]);
            ++waiting_;
        }
        return out;
    }
    void answer(bool slept) {
        if (waiting_ == 0) return;
        --waiting_;
        slept ? ++slept_ : ++refused_;
    }
    // Nothing is awaited and nobody is left to ask. True once only.
    bool done() {
        if (finished_ || waiting_ > 0 || (next_ < order_.size() && slept_ < how_many(level_, order_.size() - refused_))) return false;
        return finished_ = true;
    }
    size_t slept() const { return slept_; }
    size_t candidates() const { return order_.size(); }

  private:
    std::vector<uint64_t> order_;
    int level_;
    size_t next_ = 0, waiting_ = 0, slept_ = 0, refused_ = 0;
    bool finished_ = false;
};

// `last` = time of the round before, in seconds; below 0 = there was none.
inline bool round_allowed(int64_t now, int64_t last) { return last < 0 || now - last >= kGapSeconds; }

// The message after a round that put tabs to sleep ("" = none).
inline std::string message(size_t slept) {
    if (slept == 0) return std::string();
    if (slept == 1) return "Memory is short: 1 tab was put to sleep.";
    return "Memory is short: " + std::to_string(slept) + " tabs were put to sleep.";
}

// The test help PEROW_TEST_LOW_MEMORY="<seconds>:<level>".
inline bool parse_test(const std::string& text, unsigned& seconds, int& level) {
    const size_t colon = text.find(':');
    if (colon == std::string::npos) return false;
    const std::string a = text.substr(0, colon), b = text.substr(colon + 1);
    const auto number = [](const std::string& s) {
        return !s.empty() && s.size() <= 5 && s.find_first_not_of("0123456789") == std::string::npos;
    };
    if (!number(a) || !number(b)) return false;
    seconds = static_cast<unsigned>(std::stoul(a));
    level = std::stoi(b);
    return true;
}

}  // namespace horeyeus::memory_order
