// Tests of the run's temp folder: its name, when its run is over, and that cleaning never leaves the temp folder.
// Included by tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/session_dirs.hpp"
#include "../src/win_session_data.hpp"

static int run_w11_tests() {
    namespace sd = horeyeus::session_dirs;
    std::error_code ec;
    const fs::path base = test_tmp_path("horeyeus_test_w11");
    fs::remove_all(base, ec);
    const fs::path temp = base / "temp", outside = base / "outside";
    fs::create_directories(temp, ec);
    fs::create_directories(outside, ec);
    const auto put = [](const fs::path& file) {
        std::error_code made;
        fs::create_directories(file.parent_path(), made);
        std::ofstream(file) << "x";
    };

    CHECK(sd::session_dir_pid("perow-session-42-0a1B2c") == 42 && sd::session_dir_pid("horeyeus-base-session-7-ab") == 7,
          "w11: both names of a session folder carry the pid");
    for (const char* foreign : {"perow-session-42", "perow-session-42-", "perow-session--ab", "perow-session-x-ab",
                                "perow-session-42-ab.old", "perow-session-42-a b", "my-perow-session-42-ab",
                                "perow-data", "perow-session-12345678901-ab"})
        CHECK(sd::session_dir_pid(foreign) < 0, std::string("w11: not a session folder: ") + foreign);

    CHECK(sd::owner_gone({false, true, 0}, 100, 5), "w11: no such process: the run is over");
    CHECK(sd::owner_gone({true, false, 10}, 100, 5), "w11: the number belongs to another program now");
    CHECK(sd::owner_gone({true, true, 106}, 100, 5), "w11: a browser that started after the folder was made is another run");
    CHECK(!sd::owner_gone({true, true, 90}, 100, 5) && !sd::owner_gone({true, true, 105}, 100, 5),
          "w11: a browser older than its folder keeps it");
    CHECK(!sd::owner_gone({true, true, 0}, 100, 5) && !sd::owner_gone({true, true, 500}, 0, 5),
          "w11: a running browser keeps its folder when a time is not known");

    const fs::path dead = temp / "perow-session-1001-dead", live = temp / "perow-session-1002-live";
    const fs::path old = temp / "horeyeus-base-session-1001-old", foreign = temp / "perow-session-1001-no.t";
    const fs::path deeper = temp / "other" / "perow-session-1001-deep", file = temp / "perow-session-1001-file";
    put(dead / "data" / "EBWebView" / "Default" / "History");
    put(live / "data" / "Cookies");
    put(old / "cache" / "a");
    put(foreign / "a");
    put(deeper / "a");
    put(file);
    put(outside / "kept" / "Login Data");
    // A link named like a session folder, and a link inside a leftover one: neither is followed.
    const fs::path planted = temp / "perow-session-1001-link", inner = dead / "data" / "inner";
#if defined(_WIN32)
    const auto link = [&](const fs::path& at) {  // a junction needs no rights, unlike a symbolic link
        return std::system(("mklink /J \"" + at.string() + "\" \"" + outside.string() + "\" >nul").c_str()) == 0;
    };
#else
    const auto link = [&](const fs::path& at) {
        std::error_code made;
        fs::create_directory_symlink(outside, at, made);
        return !made;
    };
#endif
    CHECK(link(planted) && link(inner), "w11: the test links were made");
    CHECK(sd::is_link(planted) && !sd::is_link(live), "w11: a link is told from a folder");

    const auto owner = [](long long pid) { return sd::Owner{pid == 1002, true, 1}; };
    const auto made = [](const fs::path&) -> unsigned long long { return 100; };
    CHECK(sd::sweep(temp, owner, made, 5) == 2, "w11: the two leftover folders go");
    CHECK(!fs::exists(dead) && !fs::exists(old), "w11: a leftover folder goes whole, under either name");
    CHECK(fs::exists(live / "data" / "Cookies"), "w11: a running browser keeps its folder");
    CHECK(fs::exists(foreign / "a") && fs::exists(deeper / "a") && fs::exists(file),
          "w11: other names, deeper folders and files are left alone");
    CHECK(fs::exists(outside / "kept" / "Login Data") && sd::is_link(planted),
          "w11: nothing behind a link is touched");
    CHECK(sd::remove_tree(planted) && fs::exists(outside / "kept" / "Login Data"), "w11: a link is removed itself only");
    CHECK(sd::remove_tree(temp) && !fs::exists(temp) && sd::remove_tree(temp), "w11: gone, also the second time");

#if defined(_WIN32)
    namespace ws = horeyeus::win_session;
    const auto self = ws::owner_of(static_cast<long long>(::GetCurrentProcessId()));
    CHECK(self.running && self.browser && self.started != 0, "w11: this process is seen, under its own program name");
    CHECK(!ws::owner_of(0x7ffffffc).running, "w11: a number no process has");
    const fs::path mine = base / ("perow-session-" + std::to_string(::GetCurrentProcessId()) + "-mine");
    const fs::path other = base / "perow-session-1-other";
    const std::string deep(180, 'n');
    put(ws::long_path(mine / deep / deep / "f"));
    put(other / "a");
    CHECK(ws::made_at(mine) >= self.started, "w11: the folder is younger than the process that made it");
    ws::remove_session(other.string());
    ws::remove_session(mine.string());
    CHECK(!fs::exists(mine) && fs::exists(other / "a"), "w11: a run removes only its own folder, long paths too");
    {
        const fs::path held = mine / "held", free = mine / "free";
        put(held);
        put(free);
        const HANDLE h = ::CreateFileW(held.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        CHECK(h != INVALID_HANDLE_VALUE && !sd::remove_tree(mine) && fs::exists(held) && !fs::exists(free),
              "w11: a locked file stays for another try, the rest goes");
        ::CloseHandle(h);
        CHECK(sd::remove_tree(mine), "w11: and goes once it is free");
    }
#endif
    fs::remove_all(base, ec);
    return 0;
}
