// The widths of the tabs in the Linux strip: the room comes from the strip itself, not from the tabs. Included by
// tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/chrome_layout.hpp"

static int run_r12_13f_tests() {
    namespace cl = horeyeus::chrome;

    // Window buttons, "+", tab search, profile name and the free 40 px; the strip's padding is 8.
    const std::vector<int> others{72, 36, 36, 60, 40};
    CHECK(cl::strip_tab_room(1280, 8, others, 4) == 1000, "13f: room at 1280");
    CHECK(cl::strip_tab_room(640, 8, others, 4) == 360, "13f: room at 640");
    CHECK(cl::strip_tab_room(100, 8, others, 4) == 1, "13f: never below one pixel");

    // Tab and active tab with their 2 px margin, for 1, 2, 5, 7 and 20 tabs.
    struct Row { std::size_t n; int width, tab, active; };
    const Row rows[] = {{1, 1280, 210, 210}, {2, 1280, 210, 210}, {5, 1280, 198, 198}, {7, 1280, 141, 141}, {20, 1280, 44, 120},
                        {1, 640, 210, 210},  {2, 640, 179, 179},  {5, 640, 58, 120},   {7, 640, 38, 120},   {20, 640, 38, 120}};
    for (const Row& r : rows) {
        const cl::TabFit fit = cl::tab_fit_pinned(r.n, 0, cl::strip_tab_room(r.width, 8, others, 4), 2, 40, 38, 210, 120);
        CHECK(fit.tab == r.tab && fit.active == r.active, "13f: tab widths");
    }
    return 0;
}
