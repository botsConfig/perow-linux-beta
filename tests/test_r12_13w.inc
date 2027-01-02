// The narrow toolbar (toolbar_choice.hpp). Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says
// when it runs.

static int run_r12_13w_tests() {
    namespace tb = horeyeus::toolbar_choice;

    // ---- What gives way first ----
    CHECK(tb::hide_rank("playing") == 1 && tb::hide_rank("ai") == 2 && tb::hide_rank("passwords") == 3 && tb::hide_rank("side") == 4,
          "13w: Playing, AI, Passwords, Side panel go first, in this order");
    CHECK(tb::hide_rank("command") == 5 && tb::hide_rank("downloads") == 6 && tb::hide_rank("forward") == 7 && tb::hide_rank("home") == 8 &&
              tb::hide_rank("shield") == 9 && tb::hide_rank("extensions") == tb::kHideCount,
          "13w: then Command bar, Downloads, Forward, Home, Shield, Extensions");
    CHECK(tb::hide_rank("settings") == 0 && tb::hide_rank("back") == 0 && tb::hide_rank("reload") == 0 && tb::hide_rank("menu") == 0,
          "13w: Back, Reload, Settings and Menu stay");
    return 0;
}
