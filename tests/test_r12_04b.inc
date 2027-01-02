// Workspaces in the crash file (src/ui_life.hpp) and beside the saved session: names and colours come back, a build
// without workspaces skips the new lines, and positions follow the saved order. Included by tests/test_unit_3.cpp.
#include "../src/ui_life.hpp"
#include "../src/ui_tabs.hpp"
#include "../src/workspaces.hpp"

static int run_r12_04b_tests() {
    namespace ul = horeyeus::ui_life;
    const auto tab = [](const std::string& url, bool pinned, const std::string& name, int colour) {
        ul::RecoveryTab t{url, pinned};
        t.ws = true;
        t.ws_name = name;
        t.ws_colour = colour;
        return t;
    };
    const std::vector<ul::RecoveryTab> tabs = {tab("https://a.org/", true, "", 0), tab("https://b.org/", false, "", 0),
                                               tab("https://c.org/", false, "Trip <b>\n", 2)};
    const std::string text = ul::serialize_recovery_lock(7, 8, tabs);
    CHECK(text == "PWLOCK 1\npid 7\nstart 8\nws 0 -\npin https://a.org/\nhttps://b.org/\nws 2 54726970203c623e0a\nhttps://c.org/\n",
          "workspaces: one line per workspace in the crash file");
    const ul::RecoveryLock back = ul::parse_recovery_lock(text);
    CHECK(back.valid && back.tabs.size() == 3 && back.tabs[0].ws && back.tabs[0].ws_name.empty() && back.tabs[0].pinned &&
              back.tabs[2].ws_name == "Trip <b>\n" && back.tabs[2].ws_colour == 2 && !back.tabs[2].pinned,
          "workspaces: crash file round trip");
    CHECK(!ul::closed_tab_address_ok("ws 0 -") && !ul::closed_tab_address_ok("ws 2 54726970"),
          "workspaces: a build without them skips the line");
    const ul::RecoveryLock plain = ul::parse_recovery_lock(ul::serialize_recovery_lock(7, 8, {{"https://a.org/", false}}));
    CHECK(plain.tabs.size() == 1 && !plain.tabs[0].ws, "workspaces: none written with one workspace");
    const ul::RecoveryLock bad = ul::parse_recovery_lock("PWLOCK 1\npid 1\nstart 1\nws x -\nws 1 zz\nws 1\nhttps://a.org/\n");
    CHECK(bad.tabs.size() == 1 && !bad.tabs[0].ws, "workspaces: damaged lines cost no tab");

    // Blocks of two workspaces with a pinned tab in the hidden one: the saved order is pinned first, and reading the
    // file by the positions of that order puts every tab back where it was.
    namespace ws = horeyeus::workspaces;
    namespace ut = horeyeus::uitabs;
    ws::Workspaces w;
    const int trip = w.add("Trip");
    w.assign(1, 1);
    w.assign(2, trip);
    w.assign(3, trip);
    w.set_selected(trip, 3);
    const std::vector<uint64_t> order = ut::session_order({{1, false, true}, {2, true, true}, {3, false, true}});
    const ws::Workspaces r = ws::Workspaces::parse_by_position(w.serialize_by_position(order), {12, 11, 13});
    CHECK(r.count() == 2 && r.of(12) == 2 && r.of(11) == 1 && r.of(13) == 2 && r.find(2)->selected == 13,
          "workspaces: positions follow the saved order");
    return 0;
}
