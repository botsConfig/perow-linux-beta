// Tests of item r211_01b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/gtk_side_panel.hpp"

static int run_r211_01b_tests() {
    using horeyeus::side_panel_gtk::accepts;
    const std::string prefix = "@internal:tok123:", page = "perow://side/";
    CHECK(accepts(prefix + "side-close", prefix, page), "r211 01b: the panel's own page is heard");
    CHECK(!accepts("side-close", prefix, page), "r211 01b: a message without the prefix is refused");
    CHECK(!accepts("@internal:wrong:side-close", prefix, page), "r211 01b: another token is refused");
    CHECK(!accepts(" " + prefix + "side-close", prefix, page), "r211 01b: the prefix stands in front");
    CHECK(!accepts(prefix + "side-close", prefix, "perow://settings/"), "r211 01b: another internal page is refused");
    CHECK(!accepts(prefix + "side-close", prefix, "http://example.com/"), "r211 01b: a website is refused");
    CHECK(!accepts(prefix + "side-close", prefix, "perow://side/x"), "r211 01b: only the exact address counts");
    CHECK(!accepts(prefix + "side-close", prefix, ""), "r211 01b: a view that shows nothing yet is refused");
    CHECK(accepts(prefix + std::string(16 * 1024 - prefix.size(), 'a'), prefix, page), "r211 01b: 16 KB is taken");
    CHECK(!accepts(prefix + std::string(16 * 1024 - prefix.size() + 1, 'a'), prefix, page), "r211 01b: more than 16 KB is refused");
    return 0;
}
