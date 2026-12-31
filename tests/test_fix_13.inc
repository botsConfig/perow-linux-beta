// Tests of fix 13. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/find_list.hpp"

static int run_fix_13_tests() {
    using horeyeus::find_list::bar_number;
    CHECK(bar_number(0, 13) == 1 && bar_number(2, 13) == 3 && bar_number(12, 13) == 13, "fix 13: the bar shows the place of the chosen line");
    CHECK(bar_number(20, 13) == 13, "fix 13: never more than the bar has counted");
    CHECK(bar_number(3, 0) == 0 && bar_number(-1, 13) == 0, "fix 13: no count, no number");
    CHECK(horeyeus::find_step_index(bar_number(2, 13), 13, true) == 4 && horeyeus::find_step_index(bar_number(2, 13), 13, false) == 2,
          "fix 13: F3 and Shift+F3 count on from there");
    return 0;
}
