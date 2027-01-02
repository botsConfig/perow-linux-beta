// The switch "Block ads and trackers on this site" of the shield panel (gtk_site_blocking.hpp): when it is there, how it
// stands and what is written under it. Included by tests/test_unit_1.cpp; kRunOrder in tests/test_suite.cpp says when
// it runs.
#include "../src/gtk_site_blocking.hpp"

static int run_r12_03d_tests() {
    namespace gb = horeyeus::gtk_blocking;
    const std::string plain = "Cookie blocking and permissions stay as they are.";
    const std::string locked = "Always on in isolated and Tor tabs.";

    CHECK(!gb::site_switch(false, "example.org", false, false).shown, "r12-03d: hidden while the blocker is off");
    CHECK(!gb::site_switch(false, "example.org", true, false).shown, "r12-03d: hidden in a private tab too");
    CHECK(!gb::site_switch(true, "", false, false).shown && !gb::site_switch(true, "", true, false).shown,
          "r12-03d: hidden on pages that are no website");

    const gb::SiteSwitch on = gb::site_switch(true, "example.org", false, false);
    CHECK(on.shown && on.on && on.enabled && on.text == plain, "r12-03d: on for a site without a choice");
    const gb::SiteSwitch off = gb::site_switch(true, "example.org", false, true);
    CHECK(off.shown && !off.on && off.enabled && off.text == plain, "r12-03d: off for a site switched off");
    for (const bool stored : {false, true}) {
        const gb::SiteSwitch p = gb::site_switch(true, "example.org", true, stored);
        CHECK(p.shown && p.on && !p.enabled && p.text == locked, "r12-03d: always on in isolated and Tor tabs");
    }
    return 0;
}
