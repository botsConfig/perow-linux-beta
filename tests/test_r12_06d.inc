// What is unloaded when memory is short (memory_order.hpp) and the memory saver of a new profile. Included by
// tests/test_unit_4.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/changed_settings.hpp"
#include "../src/memory_order.hpp"

static int run_r12_06d_tests() {
    namespace mo = horeyeus::memory_order;

    auto tab = [](uint64_t id, int64_t used, bool front) {
        mo::Tab t;
        t.id = id;
        t.last_used = used;
        t.front_workspace = front;
        return t;
    };
    CHECK((mo::order({tab(1, 50, true), tab(2, 10, true), tab(3, 90, false), tab(4, 70, false)}) ==
           std::vector<uint64_t>{4, 3, 2, 1}),
          "other workspaces first, then the longest unused");

    for (bool mo::Tab::*reason : {&mo::Tab::in_front, &mo::Tab::split, &mo::Tab::typed, &mo::Tab::sound, &mo::Tab::capture,
                                  &mo::Tab::download, &mo::Tab::pinned, &mo::Tab::isolated, &mo::Tab::tor, &mo::Tab::goudp,
                                  &mo::Tab::builtin, &mo::Tab::loading, &mo::Tab::fullscreen, &mo::Tab::held,
                                  &mo::Tab::reloads, &mo::Tab::asleep, &mo::Tab::never_loaded}) {
        mo::Tab keep = tab(1, 1, false);
        keep.*reason = true;
        CHECK(mo::stays(keep) && mo::order({keep, tab(2, 2, true)}) == std::vector<uint64_t>{2},
              "each reason to stay keeps its tab");
    }

    CHECK(mo::how_many(mo::kLow, 8) == 0, "low: only the caches");
    CHECK(mo::how_many(mo::kMedium, 8) == 4 && mo::how_many(mo::kMedium, 5) == 2 && mo::how_many(mo::kMedium, 1) == 1 &&
              mo::how_many(mo::kMedium, 0) == 0,
          "medium: half, at least one");
    CHECK(mo::how_many(mo::kCritical, 7) == 7, "critical: all");
    {
        mo::Round r({1, 2, 3, 4, 5}, mo::kMedium);  // tab 1 has typed text
        CHECK((r.take() == std::vector<uint64_t>{1, 2}), "medium: half of five are asked");
        r.answer(false);
        CHECK((r.take() == std::vector<uint64_t>{3}) && !r.done(), "a refused tab is replaced by the next one");
        r.answer(true);
        r.answer(true);
        CHECK(r.take().empty() && r.done() && !r.done() && r.slept() == 2, "4 idle and 1 typed: 2 asleep, said once");
        mo::Round all({1, 2}, mo::kCritical);
        CHECK(all.take().size() == 2, "critical asks all");
        all.answer(false);
        all.answer(false);
        CHECK(all.take().empty() && all.done() && all.slept() == 0, "critical: refused ones have no replacement");
        mo::Round low({1, 2}, mo::kLow);
        CHECK(low.take().empty() && low.done(), "low asks none");
    }
    CHECK(mo::round_allowed(100, -1) && !mo::round_allowed(109, 100) && mo::round_allowed(110, 100), "10 s between rounds");
    CHECK(mo::message(0).empty() && mo::message(1) == "Memory is short: 1 tab was put to sleep." &&
              mo::message(4) == "Memory is short: 4 tabs were put to sleep.",
          "the message has the real number");
    unsigned seconds = 0;
    int level = 0;
    CHECK(mo::parse_test("5:255", seconds, level) && seconds == 5 && level == 255 && !mo::parse_test("5", seconds, level) &&
              !mo::parse_test("a:1", seconds, level),
          "the test help is read strictly");

    const std::filesystem::path folder = std::filesystem::path(horeyeus::platform::temp_root_dir()) / "r12_06d";
    std::error_code ec;
    std::filesystem::remove_all(folder, ec);
    std::filesystem::create_directories(folder / "old", ec);
    {
        horeyeus::UserConfig fresh;
        fresh.load_at_start((folder / "config.ini").string());
#ifdef __linux__
        CHECK(fresh.unload_idle_tabs_minutes == 60, "a new profile frees memory after 1 hour");
        bool listed = false;
        for (const auto& row : horeyeus::changed_settings::changed(fresh))
            if (row.key == "unload_idle_tabs_minutes") listed = true;
        CHECK(!listed, "the new profile's 1 hour is not a setting the user changed");
        fresh.unload_idle_tabs_minutes = 15;
        for (const auto& row : horeyeus::changed_settings::changed(fresh))
            if (row.key == "unload_idle_tabs_minutes") listed = true;
        CHECK(listed, "another time is listed");
#else
        CHECK(fresh.unload_idle_tabs_minutes == 0, "the new default is for Linux only");
#endif
    }
    {
        const std::filesystem::path file = folder / "old" / "config.ini";
        std::ofstream(file) << "mouse_gestures=1\n";
        horeyeus::UserConfig old;
        old.load_at_start(file.string());
        CHECK(old.unload_idle_tabs_minutes == 0, "a profile without the key keeps the memory saver off");
    }
    std::filesystem::remove_all(folder, ec);
    return 0;
}
