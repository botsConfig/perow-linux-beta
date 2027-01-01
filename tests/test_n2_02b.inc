// Tests of item n2_02b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/download_resume_state.hpp"

static int run_n2_02b_tests() {
    using namespace horeyeus;
    using dl_pause::Event;
    using dl_pause::Phase;
    using dl_pause::State;
    auto run = [](State s, std::initializer_list<Event> events) {
        for (Event e : events) s = dl_pause::step(s, e);
        return s;
    };

    {   // The states of a row
        const State loading{Phase::Running, true};
        CHECK(dl_pause::pausable(loading) && !dl_pause::resumable(loading), "a running download with a kept part can be paused");
        CHECK(run({Phase::Running, false}, {Event::Pause}).phase == Phase::Running, "without a part there is no Pause");  // nothing kept: no Pause
        const State pausing = run(loading, {Event::Pause});
        CHECK(std::string(dl_pause::status_of(pausing.phase)) == "paused" && !dl_pause::resumable(pausing), "pausing reads as paused and cannot be continued yet");
        const State paused = run(pausing, {Event::Broke, Event::Kept});
        CHECK(paused.phase == Phase::Paused && dl_pause::resumable(paused), "paused after the cancel");  // the cancel that follows Pause changes nothing
        const State asking = run(paused, {Event::Continue});
        CHECK(std::string(dl_pause::status_of(asking.phase)) == "downloading" && !dl_pause::pausable(asking), "continuing reads as running, without Pause");
        const State rest = run(asking, {Event::Answered});
        CHECK(dl_pause::pausable(rest), "the rest can be paused again");
        CHECK(run(rest, {Event::Received}).phase == Phase::Joining, "the rest arrived: join");
        CHECK(run(rest, {Event::Received, Event::Cancel}).phase == Phase::Joining, "Cancel is off while joining");  // no Cancel while joining
        CHECK(run(rest, {Event::Received, Event::Joined}).phase == Phase::Done, "joined");
        CHECK(run(rest, {Event::Received, Event::NotJoined}).phase == Phase::Dead, "joining failed");
        const State stopped = run(loading, {Event::Broke, Event::Kept});
        CHECK(std::string(dl_pause::status_of(stopped.phase)) == "stopped" && dl_pause::resumable(stopped), "a broken connection reads as stopped and can be continued");
        CHECK(run(asking, {Event::Rejected}).phase == Phase::Dead, "another file on the server ends it");  // the file on the server changed
        CHECK(run(asking, {Event::NoAnswer}).phase == Phase::Stopped && run(asking, {Event::NoAnswer}).part, "no answer: stopped, the part stays");
        CHECK(run(pausing, {Event::Complete}).phase == Phase::Done, "finished before the cancel");
        const State lost = run(paused, {Event::ContextGone});  // the private tab was closed
        CHECK(lost.phase == Phase::Stopped && !dl_pause::resumable(lost) && dl_pause::cancel_removes_row(lost), "the private tab closed: only removal or a new start");
        CHECK(!dl_pause::cancel_removes_row(paused) && !dl_pause::cancel_removes_row(stopped), "Cancel keeps a row that could be continued");
        CHECK(run(lost, {Event::Continue}).phase == Phase::Stopped, "nothing to continue after the tab is gone");
        CHECK(run(paused, {Event::Cancel}).phase == Phase::Cancelled && !run(paused, {Event::Cancel}).part, "Cancel drops the part");
    }

    {   // The remembered list
        std::vector<DownloadItemInfo> list(5);
        const char* words[] = {"downloading", "paused", "completed", "stopped", "finishing"};
        for (size_t i = 0; i < list.size(); ++i) { list[i].id = i + 1; list[i].status = words[i]; }
        std::vector<DownloadItemInfo> logged;
        dl_pause::as_logged(list, logged);
        CHECK(logged.size() == 5 && logged[1].status == "canceled" && logged[3].status == "canceled" && logged[0].status == "downloading",
              "the remembered list stores paused and stopped as cancelled");
        CHECK(logged[4].status == "downloading" && logged[2].status == "completed", "a row being put together reads as running");
        CHECK(list[1].status == "paused", "the list on screen keeps its word");
        CHECK(std::string(dl_pause::status_of(Phase::Joining)) == "finishing", "joining reads as finishing");
        CHECK(dl_pause::ended_status(dl_pause::kChanged) && dl_pause::ended_status(dl_pause::kGone) && !dl_pause::ended_status("failed: Network problem"),
              "only our own reasons offer removal");
    }

    {   // The second answer is about the same file
        CHECK(dl_pause::same_file("\"v1\"", "\"v1\"", "Wed", ""), "the same ETag");
        CHECK(dl_pause::same_file("Wed", "", "Wed", ""), "the same date");
        CHECK(!dl_pause::same_file("\"v1\"", "\"v2\"", "Wed", ""), "another ETag");
        CHECK(!dl_pause::same_file("\"v1\"", "\"v1\"", "Wed", "gzip"), "an encoded answer is not the file's bytes");
        CHECK(!dl_pause::same_file("", "", "", ""), "nothing to compare");
    }

    {   // Names and joining on the disk
        namespace sfs = std::filesystem;
        const std::string part = "/d/a.zip.perow-part";  // the old form of a name, still read
        CHECK(dl_pause::part_name("/d/a.zip", "0a1b2c3d") == "/d/a.zip.0a1b2c3d.perow-part", "part names");
        CHECK(dl_pause::rest_name(part) == "/d/a.zip.perow-rest" && dl_pause::keep_name(part) == "/d/a.zip.perow-keep", "rest and second name");
        CHECK(dl_pause::rest_name("/d/a.zip").empty(), "only for part files");
        // generic_string: the same text on Linux; on Windows a joined path has a backslash.
        const auto slashes = [](const std::string& p) { return sfs::path(p).generic_string(); };
        const auto taken = [&slashes](const std::string& p) { return slashes(p) == "/d/a.zip" || slashes(p) == "/d/a (2).zip"; };
        CHECK(dl_pause::free_name("/d/b.zip", taken) == "/d/b.zip", "a free name stays");
        CHECK(slashes(dl_pause::free_name("/d/a.zip", taken)) == "/d/a (3).zip", "a taken name gets a number");
        const sfs::path dir = sfs::path(test_tmp_path("dl_pause_join"));
        sfs::remove_all(dir);
        sfs::create_directories(dir);
        const std::string into = (dir / "into").string(), from = (dir / "from").string();
        std::ofstream(into, std::ios::binary) << "abcdeXX";  // two bytes of an append that broke off
        std::ofstream(from, std::ios::binary) << "fgh";
        CHECK(dl_pause::append_file(into, from, 5), "the append cuts the broken rest first");
        CHECK(download_log::read_file(into) == "abcdefgh", "joined bytes");
        CHECK(!dl_pause::append_file(into, (dir / "none").string(), 8), "a missing piece fails");
        CHECK(!dl_pause::append_file(into, from, 100), "a part that is too short fails");
        CHECK(download_log::read_file(into) == "abcdefgh", "the part is unchanged after a failure");
        sfs::remove_all(dir);
    }

    {   // What is kept for a restart
#if defined(_WIN32)
        const std::string drive = "C:";  // without a drive a path is not absolute on Windows
#else
        const std::string drive;
#endif
        dl_pause::Saved one;
        one.pid = 7;
        one.when = 1000;
        one.status = "paused";
        one.have = 120;
        one.total = 700;
        one.validator = "\"v1\"";
        one.url = "https://example.org/a.zip";
        one.target = drive + "/d/a.zip";
        one.part = drive + "/d/a.zip.perow-part";
        CHECK(dl_pause::usable(one), "a normal entry is kept");
        const std::vector<dl_pause::Saved> back = dl_pause::parse(dl_pause::serialize({one}));
        CHECK(back.size() == 1 && back[0].pid == 7 && back[0].when == 1000 && back[0].status == "paused" && back[0].have == 120 &&
                  back[0].total == 700 && back[0].validator == one.validator && back[0].url == one.url && back[0].target == one.target &&
                  back[0].part == one.part,
              "the entry comes back as written");
        std::string cut = dl_pause::serialize({one});
        cut.pop_back();
        CHECK(dl_pause::parse(cut).empty(), "a cut last line is not trusted");
        auto bad = [&](const std::function<void(dl_pause::Saved&)>& change) {
            dl_pause::Saved s = one;
            change(s);
            return !dl_pause::usable(s) && dl_pause::serialize({s}).empty();
        };
        CHECK(bad([&drive](dl_pause::Saved& s) { s.part = drive + "/d/a.zip"; }), "only a part file of ours may be cut or removed");
        CHECK(bad([&drive](dl_pause::Saved& s) { s.part = drive + "/etc/a.perow-part"; }), "the part stands beside the target");
        CHECK(bad([](dl_pause::Saved& s) { s.target = "a.zip"; s.part = "a.zip.perow-part"; }), "paths are absolute");
        CHECK(bad([](dl_pause::Saved& s) { s.validator = "\"v\"\r\nCookie: x"; }), "a validator cannot add a header line");
        CHECK(bad([](dl_pause::Saved& s) { s.url = "file:///etc/passwd"; }), "only web addresses");
        CHECK(bad([](dl_pause::Saved& s) { s.url = "https://u:p@example.org/a.zip"; }), "no user name or password on disk");
        CHECK(bad([](dl_pause::Saved& s) { s.have = 701; }), "a part is not larger than the file");
        dl_pause::Saved theirs = one, old_mine = one;
        theirs.pid = 9;
        theirs.part = drive + "/d/b.perow-part";
        theirs.target = drive + "/d/b";
        old_mine.part = drive + "/d/c.perow-part";
        const auto merged = dl_pause::merge({theirs, old_mine}, {one}, 7);
        CHECK(merged.size() == 2 && merged[0].part == one.part && merged[1].part == theirs.part,
              "another window's entry stays, a removed one of this window goes");
        CHECK(dl_pause::merge({theirs}, {}, 7).size() == 1, "a window with nothing paused removes nothing of others");
        CHECK(dl_pause::too_old(0, dl_pause::kKeepSeconds + 1) && !dl_pause::too_old(0, dl_pause::kKeepSeconds), "30 days");
    }
    return 0;
}
