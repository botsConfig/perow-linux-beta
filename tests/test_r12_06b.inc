// The one slow step of an open window (quiet_timers.hpp). Included by tests/test_unit_4.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
#include "../src/quiet_timers.hpp"

static int run_r12_06b_tests() {
    namespace qt = horeyeus::quiet_timers;

    CHECK(qt::kStepSeconds == 20 && qt::kStepSeconds * qt::kMinuteSteps == 60, "the step is 20 s, the slow work once a minute");
    int minutes = 0;
    for (unsigned long n = 1; n <= 9; ++n) {
        CHECK(qt::step(n).recovery, "every step keeps the recovery file");
        CHECK(qt::step(n).minute == (n % 3 == 0), "every third step does the autosave and the memory saver");
        minutes += qt::step(n).minute ? 1 : 0;
    }
    CHECK(minutes == 3, "three minutes of steps, three times the slow work");

    std::string trims;
    for (unsigned long n = 0; n <= 63; ++n)
        if (qt::step(n).trim) trims += std::to_string(n) + " ";
    CHECK(trims == "3 33 63 ", "free memory goes back after the first minute and every ten minutes");

    qt::LastText last;
    CHECK(last.changed(""), "nothing written yet: even an empty text is new");
    last.wrote("one");
    CHECK(!last.changed("one"), "the same text is not written again");
    CHECK(last.changed("two"), "another text is written");
    last.forget();
    CHECK(last.changed("one"), "after the file was removed the same text is written again");
    return 0;
}
