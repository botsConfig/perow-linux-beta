// Tests of item n1_04. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/capture_state.hpp"
#include "../src/shortcut_groups.hpp"

static int run_n1_04_tests() {
    namespace cs = horeyeus::capture_state;
    const auto use = [](const std::string& host, int cam, int mic, int screen, bool front, unsigned order) {
        cs::Use u;
        u.host = host;
        u.camera = cam;
        u.microphone = mic;
        u.display = screen;
        u.front = front;
        u.order = order;
        return u;
    };

    // Which use the bar shows: the page in front, else the one that started last, else none.
    std::vector<cs::Use> uses = {use("a.test", 1, 0, 0, false, 3), use("b.test", 0, 1, 0, true, 1), use("c.test", 1, 0, 0, false, 2)};
    CHECK(cs::shown(uses) && cs::shown(uses)->host == "b.test", "capture: the page in front is shown first");
    uses[1].front = false;
    CHECK(cs::shown(uses) && cs::shown(uses)->host == "a.test", "capture: without one in front, the use that started last");
    uses[0] = use("a.test", 0, 0, 0, true, 9);
    CHECK(cs::shown(uses) && cs::shown(uses)->host == "c.test", "capture: a page that uses nothing is never shown");
    CHECK(cs::shown({}) == nullptr && cs::shown({use("a.test", 0, 0, 0, true, 1)}) == nullptr, "capture: nothing in use, nothing shown");

    CHECK(cs::text(use("a.test", 1, 0, 0, true, 1), 0) == "Camera is in use by a.test", "capture: camera text");
    CHECK(cs::text(use("a.test", 0, 1, 0, true, 1), 0) == "Microphone is in use by a.test", "capture: microphone text");
    CHECK(cs::text(use("a.test", 1, 1, 0, true, 1), 0) == "Camera and microphone are in use by a.test", "capture: both devices");
    CHECK(cs::text(use("a.test", 0, 0, 1, true, 1), 0) == "Your screen is shared with a.test", "capture: screen text");
    CHECK(cs::text(use("a.test", 1, 0, 1, true, 1), 0) == "Camera is in use and your screen is shared with a.test",
          "capture: camera and screen are both named");
    CHECK(cs::text(use("a.test", 2, 0, 0, true, 1), 0) == "Camera is paused for a.test", "capture: paused camera");
    CHECK(cs::text(use("a.test", 0, 2, 0, true, 1), 0) == "Microphone is paused for a.test", "capture: paused microphone");
    CHECK(cs::text(use("a.test", 2, 2, 0, true, 1), 0) == "Camera and microphone are paused for a.test", "capture: both paused");
    CHECK(cs::text(use("a.test", 0, 0, 2, true, 1), 0) == "Your screen is paused for a.test", "capture: paused screen");
    CHECK(cs::text(use("a.test", 1, 0, 0, true, 1), 1) == "Camera is in use by a.test and 1 more", "capture: one more page");
    cs::Use iso = use("a.test", 1, 1, 0, true, 1);
    iso.isolated = true;
    CHECK(cs::text(iso, 2) == "Camera and microphone are in use by a.test, an isolated tab and 2 more",
          "capture: an isolated tab is said to be one");
    CHECK(cs::text(use("a.test", 0, 0, 0, true, 1), 0).empty(), "capture: no text without a use");
    CHECK(cs::sentence(iso) == "Camera and microphone are in use by a.test" && cs::isolated_part(iso) == ", an isolated tab" &&
              cs::others_part(iso, 2) == " and 2 more" && cs::others_part(iso, 0).empty(),
          "capture: the parts that are translated one by one");

    CHECK(!cs::paused(use("a.test", 2, 1, 0, true, 1)), "capture: one muted device of two is not paused");
    CHECK(cs::paused(use("a.test", 2, 2, 0, true, 1)) && cs::paused(use("a.test", 0, 2, 0, true, 1)), "capture: all muted is paused");
    CHECK(!cs::paused(use("a.test", 0, 0, 0, true, 1)), "capture: nothing in use is not paused");

    CHECK(cs::tab_prefix(use("a.test", 1, 1, 0, true, 1)) == "Camera on, ", "capture: tab prefix names the camera");
    CHECK(cs::tab_prefix(use("a.test", 0, 1, 0, true, 1)) == "Microphone on, ", "capture: tab prefix of a microphone");
    CHECK(cs::tab_prefix(use("a.test", 2, 1, 0, true, 1)) == "Microphone on, ", "capture: a paused camera is not on");
    CHECK(cs::tab_prefix(use("a.test", 2, 2, 0, true, 1)).empty() && cs::tab_prefix(use("a.test", 0, 0, 0, true, 1)).empty(),
          "capture: no prefix when nothing records");

    // The new action: its key is free and it stands in a group.
    const horeyeus::keybinds::Keymap km;
#if defined(__linux__)  // the question bar and its key are Linux only
    CHECK(km.match(true, true, false, false, "q") == "question_bar", "capture: Ctrl+Alt+Q goes to the bar");
#endif
    int holders = 0;
    for (const auto& a : horeyeus::keybinds::actions())
        for (const auto& c : a.defaults)
            if (c == "ctrl+alt+q") ++holders;
#if defined(__linux__)
    const int own = 1;  // question_bar
#else
    const int own = 0;
#endif
    CHECK(holders == own, "capture: no other action has Ctrl+Alt+Q");
    CHECK(std::string(horeyeus::shortcut_groups::group_of("question_bar")) == "On the page", "capture: the action has a group");
    return 0;
}
