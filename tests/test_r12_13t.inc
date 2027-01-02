// The states of one tab (tab_marks.hpp): which mark, the name for screen readers, the tooltip. Included by
// tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/tab_marks.hpp"

static int run_r12_13t_tests() {
    namespace tm = horeyeus::tab_marks;
    auto say = [](const std::string& t) { return t; };

    tm::State s;
    CHECK(tm::mark_of(s) == tm::Mark::None, "r12-13t: a plain tab has no mark");
    CHECK(tm::accessible_name("News", s, say) == "News", "r12-13t: a plain tab is named by its title");
    CHECK(tm::tooltip("News", "https://example.com/", s, say) == "News\nhttps://example.com/", "r12-13t: title, then address");
    CHECK(tm::tooltip("", "", s, say).empty(), "r12-13t: nothing at all");

    s.sleeping = true;
    CHECK(tm::mark_of(s) == tm::Mark::Sleeping && std::string(tm::icon_of(tm::mark_of(s))) == "moon", "r12-13t: sleeping has the moon");
    s.isolated = true;
    CHECK(tm::mark_of(s) == tm::Mark::Isolated, "r12-13t: isolated before sleeping");
    s.tor = true;
    CHECK(tm::mark_of(s) == tm::Mark::Tor, "r12-13t: Tor before isolated");
    s.active = s.split = s.pinned = s.loading = true;
    s.group = "Work";
    CHECK(tm::accessible_name("News", s, say) == "News, selected, Tor, isolated, sleeping, in the split screen, group Work, pinned, loading",
          "r12-13t: every state is named");
    CHECK(tm::tooltip("News", "News", s, say) == "News\nTor, Isolated, Sleeping: loads again when you open it",
          "r12-13t: the third line says the states; an address equal to the title once");
    return 0;
}
