// Tests of fix fix2_19. Included by tests/test_suite.cpp after the CHECK macro.
static int run_fix2_19_tests() {
    // NAT64: every IPv4 address has a name in 64:ff9b::/96 there; it is as public as that address.
    {
        namespace ai = horeyeus::ai;
        CHECK(ai::address_is_public("64:ff9b::5db8:d70e"), "fix2_19: a public website in a NAT64 network");
        CHECK(!ai::address_is_public("64:ff9b::7f00:1") && !ai::address_is_public("64:ff9b::c0a8:1") &&
                  !ai::address_is_public("64:ff9b::a9fe:a9fe") && !ai::address_is_public("64:ff9b:1::5db8:d70e"),
              "fix2_19: a private address stays private in it");
    }
#if !defined(_WIN32)
    // A removal waits for another window and then fails: the user is told. A new visit that fails is not a removal.
    {
        namespace hk = horeyeus::history_keep;
        namespace later = horeyeus::save_later;
        const fs::path dir = test_tmp_path("perow-fix2-19-late");
        fs::create_directories(dir);
        hk::append(dir, {{"https://a.example/", 1700000000}, {"https://b.example/", 1700000001}});
        std::vector<std::string> told;
        later::queue().failed = [&told](const std::string& store) { told.push_back(later::failure_text(store)); };
        later::start([] {});
        const auto without_a = [](std::vector<hk::Entry> e) {
            return hk::without(std::move(e), [](const hk::Entry& x) { return x.url == "https://a.example/"; });
        };
        const auto late = [&](bool deletion) {
            const int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY);
            ::flock(fd, LOCK_EX);
            horeyeus::platform::lock_deadline() = std::chrono::steady_clock::time_point::min();
            hk::rewrite(dir, without_a, deletion);
            ::close(fd);
            later::run();
        };
        fs::create_directories(dir / "history.txt.tmp" / "in-the-way");
        late(false);
        const bool quiet = told.empty();
        late(true);
        CHECK(quiet && told == std::vector<std::string>{"The history could not be changed."},
              "fix2_19: a removal that fails later is told");
        fs::remove_all(dir / "history.txt.tmp");
        late(true);
        CHECK(told.size() == 1 && hk::read(dir).size() == 1, "fix2_19: the next one succeeds without a word");
        later::stop(std::chrono::milliseconds(100));
        later::queue().failed = nullptr;
        later::queue().told.clear();
        horeyeus::platform::lock_deadline().reset();
        fs::remove_all(dir);
    }
#endif
    return 0;
}
