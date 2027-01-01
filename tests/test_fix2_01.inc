// Tests of fix fix2_01. Included by tests/test_suite.cpp after the CHECK macro.
// Deleted history must be gone, or the caller must be able to tell the user.
#include <chrono>

static std::string fix2_01_text(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

static bool fix2_01_has(const fs::path& file, const std::string& part) {
    return fix2_01_text(file).find(part) != std::string::npos;
}

// A folder with "Keep history: as long as there is room"; returns the folder of the history files.
static fs::path fix2_01_folder(const std::string& name) {
    const fs::path dir = test_tmp_path(name);
    fs::create_directories(dir / "saved");
    { std::ofstream(dir / "config.ini") << "history_keep=max\n"; }
    return dir / "saved";
}

static int run_fix2_01_tests() {
    namespace hk = horeyeus::history_keep;
    const auto same = [](std::vector<hk::Entry> entries) { return entries; };
    std::error_code ec;

    // Only the times file cannot be replaced: the removal is told as failed and the next rewrite cleans up.
    {
        const fs::path saved = fix2_01_folder("perow-fix2-01-second");
        const fs::path times = saved / "history_times.txt";
        horeyeus::PrivacyManager pm;
        pm.init_directories(saved.string());
        pm.record_history_at("https://secret.example/page", 1700000000);
        pm.record_history_at("https://keep.example/", 1700000001);
        fs::create_directories(saved / "history_times.txt.tmp" / "in-the-way");

        const bool done = pm.remove_history_entry("https://secret.example/page");
        CHECK(!done && pm.last_removal_failed(), "fix2-01: a failed second write is told");
        CHECK(pm.history().size() == 2 && pm.history_times().size() == 2, "fix2-01: then the window keeps the entry");
        CHECK(fix2_01_has(times, "secret.example") && hk::stray_times(saved), "fix2-01: the line left over is found");
        CHECK(hk::try_rewrite(saved, same) == std::optional<bool>(false), "fix2-01: still in the way: told again");
        fs::remove_all(saved / "history_times.txt.tmp");

        CHECK(hk::try_rewrite(saved, same) == std::optional<bool>(true) && !fix2_01_has(times, "secret.example") &&
                  fix2_01_has(times, "1700000001\thttps://keep.example/") && !hk::stray_times(saved),
              "fix2-01: the next rewrite takes the line left over out");
        CHECK(pm.remove_history_entry("https://secret.example/page") && !pm.last_removal_failed() && pm.history().size() == 1,
              "fix2-01: the same removal then works");
        pm.shutdown_and_delete_cache();
    }

    // The clean up at the next start.
    {
        const fs::path saved = fix2_01_folder("perow-fix2-01-start");
        { std::ofstream(saved / "history.txt") << "https://keep.example/\n"; }
        { std::ofstream(saved / "history_times.txt") << "1700000000\thttps://secret.example/\n1700000001\thttps://keep.example/\n"; }
        horeyeus::PrivacyManager pm;
        pm.init_directories(saved.string());
        CHECK(!fix2_01_has(saved / "history_times.txt", "secret.example") &&
                  fix2_01_has(saved / "history_times.txt", "keep.example"),
              "fix2-01: a start removes the time of an address that is gone");
        pm.shutdown_and_delete_cache();
    }

    // Only times are left: the files go. A history.txt that cannot be read does not mean that everything was removed.
    {
        const fs::path saved = fix2_01_folder("perow-fix2-01-only-times");
        const fs::path times = saved / "history_times.txt";
        { std::ofstream(times) << "1700000000\thttps://secret.example/\n"; }
        const bool gone = hk::try_rewrite(saved, same) == std::optional<bool>(true) && !fs::exists(times, ec);
        { std::ofstream(times) << "1700000000\thttps://maybe.example/\n"; }
        fs::create_directories(saved / "history.txt");  // opens, but cannot be read
        const bool left = hk::try_rewrite(saved, same) == std::optional<bool>(true) && fs::exists(times, ec);
        {
            std::ifstream folder(saved / "history.txt"), missing(saved / "none"), whole(times);
            for (std::string line; std::getline(whole, line);) {}
            for (std::string line; std::getline(folder, line);) {}
            CHECK((!folder.is_open() || horeyeus::platform::read_failed(folder, saved / "history.txt")) &&
                      !horeyeus::platform::read_failed(missing, saved / "none") && !horeyeus::platform::read_failed(whole, times) && whole.eof(),
                  "fix2-01: a read that failed is told from the end of a file");
        }
        CHECK(gone && left, "fix2-01: times without any address are deleted, but not for a history.txt that cannot be read");
    }

    // Files that cannot be deleted.
    {
        const fs::path saved = fix2_01_folder("perow-fix2-01-delete");
        horeyeus::PrivacyManager pm;
        pm.init_directories(saved.string());
        pm.record_history("https://secret.example/");
        fs::create_directories(saved / "history.txt.tmp" / "in-the-way");
        CHECK(hk::try_rewrite(saved, [](std::vector<hk::Entry>) { return std::vector<hk::Entry>(); }) ==
                  std::optional<bool>(false),
              "fix2-01: an empty result with a file that stays is a failure");
        CHECK(!hk::remove_files(saved), "fix2-01: removing the files says what stayed");
        pm.clear_history();
        const bool told = pm.last_removal_failed() && pm.history().size() == 1;
        fs::remove_all(saved / "history.txt.tmp");
        pm.clear_history();
        CHECK(told && !pm.last_removal_failed() && pm.history().empty() && hk::remove_files(saved),
              "fix2-01: clear all: told while a file stays, the window keeps the entry; then it works");
        pm.shutdown_and_delete_cache();
    }

    // A website and a time range, 5000 entries, some of them known only to the file.
    {
        const fs::path saved = fix2_01_folder("perow-fix2-01-host");
        std::vector<hk::Entry> seed;
        for (int i = 0; i < 4999; ++i)
            seed.push_back({(i % 5 == 0 ? "https://gone.example/" : "https://stays.example/") + std::to_string(i), 1700000000 + i});
        hk::rewrite(saved, [&](std::vector<hk::Entry>) { return seed; });
        horeyeus::PrivacyManager pm;
        pm.init_directories(saved.string());
        hk::append(saved, {{"https://gone.example/other-window", 1700009999}});

        fs::create_directories(saved / "history.txt.tmp" / "in-the-way");
        CHECK(pm.remove_history_for_host("gone.example") == 0 && pm.last_removal_failed() && pm.history().size() == 4999,
              "fix2-01: forget a site: a failed write removes nothing");
        CHECK(pm.clear_history_since(1700002000) == 0 && pm.last_removal_failed() && pm.history().size() == 4999,
              "fix2-01: a time range: a failed write removes nothing");
        fs::remove_all(saved / "history.txt.tmp");

        const size_t removed = pm.remove_history_for_host("gone.example");
        CHECK(removed == 1001 && !pm.last_removal_failed() && pm.history().size() == 3999 && hk::read(saved).size() == 3999,
              "fix2-01: forget a site: counted in the file, the other window's page too");
        pm.shutdown_and_delete_cache();
    }

#if !defined(_WIN32)
    // Another window has the folder: the removal waits and counts as done.
    {
        const fs::path saved = fix2_01_folder("perow-fix2-01-busy");
        horeyeus::PrivacyManager pm;
        pm.init_directories(saved.string());
        pm.record_history("https://a.example/1");
        pm.record_history("https://b.example/");
        hk::append(saved, {{"https://a.example/other-window", 1700009999}});
        fs::create_directories(saved / "history.txt.tmp" / "in-the-way");
        const bool told = !pm.remove_history_entry("https://b.example/") && pm.last_removal_failed();
        fs::remove_all(saved / "history.txt.tmp");
        const int fd = ::open(saved.c_str(), O_RDONLY | O_DIRECTORY);
        ::flock(fd, LOCK_EX);
        horeyeus::save_later::start([] {});
        horeyeus::platform::lock_deadline() = std::chrono::steady_clock::time_point::min();

        const size_t removed = pm.remove_history_for_host("a.example");
        const bool waits = removed == 2 && !pm.last_removal_failed() && pm.history().size() == 1;
        ::close(fd);
        horeyeus::save_later::stop(std::chrono::milliseconds(500));
        horeyeus::platform::lock_deadline().reset();
        CHECK(told && waits && hk::read(saved).size() == 1,
              "fix2-01: after a told failure, a write that waits is none, and is written afterwards");
        pm.shutdown_and_delete_cache();
    }
#endif
    return 0;
}
