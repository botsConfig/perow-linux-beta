// Tests of what the help and "What is new" say on macOS (src/help_page.hpp, src/whats_new.hpp). Included by
// tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/help_page.hpp"
#include "../src/port_common.hpp"
#include "../src/whats_new.hpp"

static int run_m09_tests() {
    namespace help = horeyeus::help_page;
    // The help leaves out exactly the shortcuts the macOS port never receives when pressed with Command or Option.
    bool same = true;
    for (const std::string key : {"a", "h", "m", "q", "tab", "space", "left", "right", "up", "down", "backspace", "delete", "f3", "["})
        for (const bool cmd : {false, true})
            for (const bool option : {false, true}) {
                const std::string combo = std::string(cmd ? "ctrl+" : "") + (option ? "alt+" : "") + key;
                if (help::mac_takes(combo) != horeyeus::port::mac_key_is_reserved(cmd, false, option, key)) same = false;
            }
    CHECK(same, "m09: the help knows which keys macOS keeps");
    CHECK(help::shown_combo("history", {"ctrl+h"}, true) == "ctrl+y" && help::shown_combo("history", {"ctrl+h"}, false) == "ctrl+h",
          "m09: on macOS the history is opened with Command+Y");
    CHECK(help::shown_combo("mute", {"ctrl+m"}, true).empty() && help::shown_combo("find_next", {"ctrl+m", "f3"}, true) == "f3",
          "m09: a key macOS keeps is not promised");
    const std::string notes = horeyeus::whats_new::notes_for_mac(
        "New\n- A clearer address bar: x.\n- Preview a link first: Alt+click a link.\nFixed\n- Smoother: y.\n- Everyday use: z.\n");
    CHECK(notes == "New\n- Preview a link first: Option+click a link.\nFixed\n- Everyday use: z.\n",
          "m09: What is new on macOS leaves out what is not there and names the Option key");
    return 0;
}
