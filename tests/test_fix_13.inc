// Tests of fix 13. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/find_list.hpp"
#include "../src/ui_keys.hpp"

static int run_fix_13_tests() {
    using horeyeus::find_list::bar_number;
    CHECK(bar_number(0, 13) == 1 && bar_number(2, 13) == 3 && bar_number(12, 13) == 13, "fix 13: the bar shows the place of the chosen line");
    CHECK(bar_number(20, 13) == 13, "fix 13: never more than the bar has counted");
    CHECK(bar_number(3, 0) == 0 && bar_number(-1, 13) == 0, "fix 13: no count, no number");
    CHECK(horeyeus::find_step_index(bar_number(2, 13), 13, true) == 4 && horeyeus::find_step_index(bar_number(2, 13), 13, false) == 2,
          "fix 13: F3 and Shift+F3 count on from there");
    using horeyeus::find_list::line_of_bar;
    CHECK(line_of_bar(1, 13, 13) == 0 && line_of_bar(4, 13, 13) == 3, "fix 13: the marked line follows a step of the bar");
    CHECK(line_of_bar(4, 13, 12) == -1 && line_of_bar(0, 13, 13) == -1 && line_of_bar(0, 0, 0) == -1,
          "fix 13: it stays when the list and the bar hold different matches");
    return 0;
}
