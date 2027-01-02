#pragma once
// The states of one tab in words: which mark it shows, its name for screen readers and its tooltip. No GTK here.
// `say` translates one English text. Written by roman a. s. arco.

#include <string>

namespace horeyeus::tab_marks {

struct State {
    bool active = false, tor = false, isolated = false, sleeping = false, split = false, pinned = false, loading = false;
    std::string group;  // the group's name; "" = in no group
};

// One mark is shown: Tor before isolated before sleeping. Names and tooltip say all of them.
enum class Mark { None, Tor, Isolated, Sleeping };

inline Mark mark_of(const State& s) {
    return s.tor ? Mark::Tor : s.isolated ? Mark::Isolated : s.sleeping ? Mark::Sleeping : Mark::None;
}
inline const char* icon_of(Mark m) { return m == Mark::Tor ? "globe" : m == Mark::Isolated ? "shield" : m == Mark::Sleeping ? "moon" : ""; }
inline const char* class_of(Mark m) { return m == Mark::Tor ? "mark-tor" : m == Mark::Isolated ? "mark-iso" : m == Mark::Sleeping ? "mark-sleep" : ""; }

// "Title, selected, Tor, ...": what a screen reader says for the tab.
template <class Say>
std::string accessible_name(const std::string& title, const State& s, Say say) {
    std::string out = title;
    auto add = [&](const std::string& word) { out += ", " + std::string(say(word)); };
    if (s.active) add("selected");
    if (s.tor) add("Tor");
    if (s.isolated) add("isolated");
    if (s.sleeping) add("sleeping");
    if (s.split) add("in the split screen");
    if (!s.group.empty()) add("group " + s.group);
    if (s.pinned) add("pinned");
    if (s.loading) add("loading");
    return out;
}

// "Tor, Isolated": the states as the tooltip and the hover card say them; "" when there is none.
template <class Say>
std::string states_line(const State& s, Say say) {
    std::string states;
    auto add = [&](const char* word) { states += (states.empty() ? "" : ", ") + std::string(say(word)); };
    if (s.tor) add("Tor");
    if (s.isolated) add("Isolated");
    if (s.sleeping) add("Sleeping: loads again when you open it");
    return states;
}

// Title, address, states: one line each, and no empty lines. "" when there is neither title nor address.
template <class Say>
std::string tooltip(const std::string& title, const std::string& address, const State& s, Say say) {
    std::string out = title;
    if (!address.empty() && address != title) out += (out.empty() ? "" : "\n") + address;
    if (out.empty()) return out;
    const std::string states = states_line(s, say);
    return states.empty() ? out : out + "\n" + states;
}

}  // namespace horeyeus::tab_marks
