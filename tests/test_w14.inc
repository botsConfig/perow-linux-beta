// Tests of the faults of the first test round on Windows that have rules of their own. Included by
// tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/profiles.hpp"

static int run_w14_tests() {
    std::error_code ec;
    // ---- a profile that was created can be opened ----
    {
        namespace pf = horeyeus::profiles;
        const fs::path base = test_tmp_path("horeyeus_test_w14_profiles");
        fs::remove_all(base, ec);
        fs::create_directories(base, ec);
        std::string id;
        CHECK(pf::create(base.string(), "Work", id).empty() && pf::valid_id(id), "w14: a profile is created");
#if defined(__linux__) || defined(_WIN32)
        CHECK(pf::exists(base.string(), id), "w14: and the program started for it finds it");
#endif
        CHECK(!pf::exists(base.string(), "p0000000000") && !pf::exists(base.string(), ".."),
              "w14: one that is not there stays refused");
        fs::remove_all(base, ec);
    }
    return 0;
}
