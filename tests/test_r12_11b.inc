// "Screenshot of a part", what the window adds to its rules: the pages that refuse, the key, its group and its help row.
// Included by tests/test_unit_4.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/cut_out.hpp"
#include "../src/help_page.hpp"
#include "../src/shortcut_groups.hpp"

static int run_r12_11b_tests() {
    namespace cut = horeyeus::cutout;
    using cut::Refusal;

    // ---- pages that refuse ----
    {
        CHECK(cut::refusal("https://example.com/", false, false) == Refusal::None &&
                  cut::refusal("perow://home/", false, false) == Refusal::None,
              "r12-11b: a web page and the start page can be taken");
        CHECK(cut::refusal("perow://passwords/", false, false) == Refusal::Secret &&
                  cut::refusal("perow://passkeys/", false, false) == Refusal::Secret &&
                  cut::refusal("perow://act/x", false, false) == Refusal::Secret,
              "r12-11b: pages with passwords and passkeys refuse");
        CHECK(cut::refusal("goudp://room", true, false) == Refusal::Secret &&
                  cut::refusal("goudp://room", false, false) == Refusal::Secret &&
                  cut::refusal("https://example.com/", true, false) == Refusal::Secret,
              "r12-11b: Driftline tabs refuse");
        CHECK(cut::refusal("https://example.com/", false, true) == Refusal::Loading,
              "r12-11b: a page that still loads is waited for");
        CHECK(cut::refusal("perow://passwords/", false, true) == Refusal::Secret, "r12-11b: a secret page refuses while it loads");
    }

#if defined(__linux__)
    // ---- the key, its group and the help row (only the Linux window has the mode so far) ----
    {
        namespace kb = horeyeus::keybinds;
        const kb::Action* a = kb::find_action("screenshot_part");
        CHECK(a && std::string(a->label) == "Screenshot of a part of the page" && a->defaults.size() == 1 &&
                  a->defaults[0] == "ctrl+alt+x",
              "r12-11b: the action and its key");
        int uses = 0;
        for (const auto& other : kb::actions())
            for (const auto& combo : other.defaults)
                if (combo == "ctrl+alt+x") ++uses;
        CHECK(uses == 1, "r12-11b: no other action has Ctrl+Alt+X");
        kb::Keymap keys;
        CHECK(keys.match(true, true, false, false, "X") == "screenshot_part", "r12-11b: Ctrl+Alt+X leads to it");
        CHECK(std::string(horeyeus::shortcut_groups::group_of("screenshot_part")) == "On the page", "r12-11b: its group");

        const horeyeus::help_page::Entry* row = nullptr;
        for (const auto& e : horeyeus::help_page::entries())
            if (std::string(e.ours) == "Screenshot of a part") row = &e;
        CHECK(row && std::string(row->action) == "screenshot_part" &&
                  std::string(row->menu) == "Menu, Page tools, Screenshot of a part",
              "r12-11b: the help row");
    }
#endif
    return 0;
}
