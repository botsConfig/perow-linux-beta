// Tests of fix fix2_12. Included by tests/test_suite.cpp after the CHECK macro.
// Paused downloads: private sessions, the addresses Continue asks, deleting, part files, crash points, sizes, texts.
#include "../src/clear_data_form.hpp"
#include "../src/close_guard.hpp"
#include "../src/download_resume.hpp"
#include "../src/download_resume_state.hpp"
#include "../src/gtk_close_ask.hpp"
#include "../src/port_common.hpp"
#if defined(__linux__)
#include "../src/gtk_download_resume.hpp"

namespace horeyeus {
struct DownloadResumeProbe {
    using Item = DownloadResume::Item;
    static std::map<uint64_t, Item>& items(DownloadResume& e) { return e.items_; }
    static void save(DownloadResume& e) { e.save(); }
    static bool may_ask(DownloadResume& e, const Item& it, const std::string& from, const std::string& url) {
        return e.may_ask(it, from, url);
    }
    static bool may_load_again(DownloadResume& e, uint64_t id) { return e.may_load_again(e.items_[id]); }
    static void late_append(DownloadResume& e, uint64_t id, const std::string& part) { e.appended(id, 1, part); }
};
}  // namespace horeyeus

// A window of the browser as far as the engine needs one, on a folder of its own.
struct Fix212Window {
    std::vector<horeyeus::DownloadItemInfo> rows;
    uint64_t next_id = 1;
    std::set<uint64_t> private_ids;
    horeyeus::DownloadLiveMap live;
    horeyeus::UserConfig config;
    int held = 0;  // references to private sessions
    horeyeus::DownloadResume engine;

    void start(const std::filesystem::path& data, const std::filesystem::path& folder) {
        horeyeus::DownloadResumeHost host;
        host.data_root = data.string();
        host.rows = &rows;
        host.next_id = &next_id;
        host.private_ids = &private_ids;
        host.live = &live;
        host.config = &config;
        host.folder = [folder]() { return folder.string(); };
        host.hold = [this](WebKitWebContext*) {
            ++held;
            return std::shared_ptr<void>(static_cast<void*>(&held), [this](void*) { --held; });
        };
        engine.start(std::move(host));
    }
};
#endif

static int run_fix2_12_tests() {
    using namespace horeyeus;
    namespace sfs = std::filesystem;
    auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };

    {   // Point 9: "loaded of total" shows the full size only when everything is there
        const uint64_t mb = 1024 * 1024;
        CHECK(download_progress_text(20 * mb - 65536, 20 * mb, 0) == "19 MB of 20 MB", "fix2_12: 64 KiB missing is not the full size");
        CHECK(download_progress_text(20 * mb, 20 * mb, 0) == "20 MB of 20 MB", "fix2_12: all bytes read as the full size");
        CHECK(download_progress_text(21076378, 21390951, 0) == "19 MB of 20 MB", "fix2_12: 20.1 of 20.4 MB does not read like the total");
        CHECK(download_progress_text(mb - 1, mb, 0) == "1023 KB of 1 MB", "fix2_12: one byte short of a unit");
        DownloadItemInfo row;
        row.status = "paused";
        row.bytes = 20 * mb - 65536;
        DownloadLive live;
        live.total = 20 * mb;
        CHECK(download_rows::words(row, &live).lead == "Paused, 19 MB of 20 MB", "fix2_12: a paused row rounds the same way");
        CHECK(download_human_bytes(static_cast<double>(20 * mb - 65536)) == "20 MB", "fix2_12: a plain size is rounded as before");
    }

    {   // Points 7 and 8 and the texts of point 3
        std::vector<DownloadItemInfo> list(1);
        list[0].id = 1;
        list[0].status = "paused";
        const close_guard::Running paused_only = close_guard::running(list, {1});
        CHECK(std::string(close_title(close_guard::detail(paused_only))) == "Paused downloads", "fix2_12: nothing runs, the title says paused");
        list.push_back(list[0]);
        list[1].id = 2;
        list[1].status = "downloading";
        CHECK(std::string(close_title(close_guard::detail(close_guard::running(list, {1})))) == "Downloads still running",
              "fix2_12: running and paused together keep the old title");
        CHECK(has(fix_01_source("gtk_close_ask.hpp"), "say(close_title(detail))"), "fix2_12: the question takes that title");
        UserConfig cfg;
        cfg.remember_downloads = false;
        CHECK(has(build_downloads_page_html({}, cfg, "/d"), "This list clears when PEROW closes. Paused downloads stay. Your files stay in "),
              "fix2_12: the note says that paused downloads stay");
        cfg.tor_whole_browser = true;
        CHECK(!has(build_downloads_page_html({}, cfg, "/d"), "Paused downloads stay."), "fix2_12: not under Tor for the whole browser");
        CHECK(has(clear_data_form::things()[3].sentence, "paused or stopped downloads"), "fix2_12: the delete page names paused downloads");
    }

    {   // Point 3: deleting takes paused and stopped rows, "Clear list" keeps them
        std::vector<DownloadItemInfo> list(5);
        const char* words[] = {"downloading", "paused", "completed", "stopped", "finishing"};
        for (size_t i = 0; i < 5; ++i) list[i].status = words[i];
        port::drop_deleted_downloads(list);
        CHECK(list.size() == 2 && list[0].status == "downloading" && list[1].status == "finishing", "fix2_12: only running downloads stay");
        const std::string window = fix_01_source("browser_ui.cpp");
        CHECK(has(window, "port::drop_deleted_downloads(app->downloads_);") && has(window, "DownloadResume::instance().delete_held();"),
              "fix2_12: deleting the data asks for that");
    }

    {   // Point 2: the addresses Continue may ask
        using dl_pause::hop_allowed;
        CHECK(hop_allowed("", "http://a.example/f", false) && hop_allowed("http://a.example/f", "https://b.example/f", false),
              "fix2_12: web addresses, also from http to https");
        CHECK(!hop_allowed("https://a.example/f", "http://a.example/f", false) && !hop_allowed("HTTPS://a.example/", "HTTP://b.example/", false),
              "fix2_12: never from https on to http");
        CHECK(!hop_allowed("", "http://a.example/f", true) && hop_allowed("", "https://a.example/f", true), "fix2_12: only secure connections");
        for (const char* bad : {"perow://downloads/", "file:///etc/passwd", "data:text/plain,x", "goudp://x", "", "https://"})
            CHECK(!hop_allowed("", bad, false), std::string("fix2_12: not asked: ") + bad);
        CHECK(dl_pause::server_of("https://u:p@Example.org:443/a?b") == "example.org" &&
                  dl_pause::server_of("http://example.org:80") == "example.org",
              "fix2_12: the same server, however it is written");
        CHECK(dl_pause::server_of("https://example.org.evil.test/a") != "example.org" &&
                  dl_pause::server_of("https://example.org@evil.test/a") == "evil.test" &&
                  dl_pause::server_of("https://example.org:8443/a") != "example.org",
              "fix2_12: another server gets no Referer and no If-Range");
        const std::string engine = fix_01_source("gtk_download_resume.hpp");
        CHECK(!has(engine, "if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) return 0;") &&
                  has(engine, "if (++it.hops > dl_pause::kMaxHops || !may_ask(it, it.hop, next))") &&
                  has(engine, "if (dl_pause::server_of(url) == dl_pause::server_of(it.url)) {"),
              "fix2_12: a redirect is checked before it is followed");
        CHECK(dl_pause::ended_status(dl_pause::kBlocked) &&
                  std::string(download_rows::offer(download_state(dl_pause::kBlocked))) == "again",
              "fix2_12: a refused address leaves Start again");
    }

#if defined(__linux__)
    using Probe = DownloadResumeProbe;
    auto put = [](const std::string& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; };
    auto read = [](const std::string& path) { return download_log::read_file(path); };
    auto there = [](const std::string& path) { return sfs::exists(sfs::symlink_status(path)); };
    auto fresh = [](const char* name) {
        const sfs::path dir = sfs::path(test_tmp_path(name));
        sfs::remove_all(dir);
        sfs::create_directories(dir / "data");
        sfs::create_directories(dir / "files");
        return dir;
    };
    const long long dead = 999999999, alive = static_cast<long long>(getppid());
    const std::string whole = "0123456789ABCDEF";
    auto saved = [&](long long pid, const char* status, uint64_t have, const std::string& target, const std::string& part) {
        dl_pause::Saved s;
        s.pid = pid;
        s.when = static_cast<int64_t>(std::time(nullptr));
        s.status = status;
        s.have = have;
        s.total = whole.size();
        s.validator = "\"v1\"";
        s.url = "https://example.org/big.bin";
        s.target = target;
        s.part = part;
        return s;
    };
    auto store = [](const sfs::path& dir) { return (dir / "data" / "downloads-paused.tsv").string(); };

    {   // Point 2 in the engine: the setting and the filter list count
        const sfs::path dir = fresh("fix212_ask");
        Fix212Window w;
        w.start(dir / "data", dir / "files");
        Probe::Item it;
        CHECK(Probe::may_ask(w.engine, it, "", "http://example.org/f"), "fix2_12: http is asked while the setting is off");
        w.config.https_only = true;
        CHECK(!Probe::may_ask(w.engine, it, "", "http://example.org/f"), "fix2_12: Only secure connections refuses http");
        it.private_ = true;
        it.allowed.insert("example.org");
        CHECK(Probe::may_ask(w.engine, it, "", "http://example.org/f"), "fix2_12: a host the private tab continued to");
        DownloadResumeHost host;
        host.data_root = (dir / "data").string();
        host.blocked = [](const std::string& url, const std::string& site, bool) {
            return url == "https://ads.example/f" && site == "news.example";
        };
        DownloadResume blocking;
        blocking.start(std::move(host));
        Probe::Item from_page;
        from_page.site = "news.example";
        CHECK(!Probe::may_ask(blocking, from_page, "", "https://ads.example/f") &&
                  Probe::may_ask(blocking, from_page, "", "https://files.example/f"),
              "fix2_12: the filter list of the tab's website holds");
    }

    {   // Point 1: a private session is held while it has a view, pop-ups included, and not one step longer
        const sfs::path dir = fresh("fix212_ctx");
        Fix212Window w;
        w.start(dir / "data", dir / "files");
        int token = 0;
        WebKitWebContext* ctx = reinterpret_cast<WebKitWebContext*>(&token);
        w.engine.view_opened(ctx);  // the tab
        w.engine.view_opened(ctx);  // its pop-up
        DownloadItemInfo row;
        row.id = 5;
        row.status = "paused";
        w.rows.push_back(row);
        const std::string part = (dir / "files" / "a.0a1b2c3d.perow-part").string();
        put(part, "abc");
        Probe::Item it;
        it.state = {dl_pause::Phase::Paused, true};
        it.private_ = true;
        it.part = part;
        it.target = (dir / "files" / "a").string();
        it.url = "https://secret.example/a";
        it.validator = "\"v\"";
        it.have = 3;
        it.total = 9;
        it.own_ctx = std::shared_ptr<void>(static_cast<void*>(&token), [&w](void*) { --w.held; });
        w.held = 1;
        Probe::items(w.engine)[5] = std::move(it);
        Probe::save(w.engine);
        const std::string self = std::to_string(platform::current_pid());
        CHECK(read(store(dir)) == self + "\tprivate\t" + part + "\n",
              "fix2_12: the line of a private part holds the process and the part, nothing else: " + read(store(dir)));
        w.engine.view_closed(ctx);
        CHECK(w.held == 1 && there(part) && Probe::may_load_again(w.engine, 5), "fix2_12: the pop-up keeps the session like a tab");
        w.engine.view_closed(ctx);
        CHECK(w.held == 0, "fix2_12: the reference goes with the last view");
        CHECK(!there(part) && !there(store(dir)), "fix2_12: the private part and its line go with it");
        CHECK(!Probe::may_load_again(w.engine, 5), "fix2_12: a session without a view is never used again");
        const std::string window = fix_01_source("browser_ui.cpp");
        CHECK(has(window, "DownloadResume::instance().view_opened(tab->own_ctx);") &&
                  has(window, "DownloadResume::instance().view_closed(tab->own_ctx);") &&
                  has(window, "DownloadResume::instance().popup_opened(popup_wv, t->own_ctx);"),
              "fix2_12: the window counts tabs and pop-ups");
    }

    {   // Point 10: a private part left by a crash is removed at the next start, never offered again
        const sfs::path dir = fresh("fix212_private");
        const std::string part = (dir / "files" / "s.00ff00ff.perow-part").string();
        put(part, "secret");
        dl_pause::Saved s;
        s.pid = dead;
        s.status = "private";
        s.part = part;
        put(store(dir), dl_pause::serialize({s}));
        CHECK(read(store(dir)) == "999999999\tprivate\t" + part + "\n", "fix2_12: what a private line holds");
        Fix212Window w;
        w.start(dir / "data", dir / "files");
        CHECK(!there(part) && !there(store(dir)) && w.rows.empty(), "fix2_12: the start after a crash removes part and line");
    }

    {   // Point 4: every download has part files of its own
        const std::string target = "/d/a.zip";
        const std::string one = dl_pause::part_name(target, dl_pause::new_tag()), two = dl_pause::part_name(target, dl_pause::new_tag());
        CHECK(one != two && one.size() == target.size() + 9 + dl_pause::kPartEnd.size() && dl_pause::rest_name(one) != dl_pause::rest_name(two),
              "fix2_12: a random piece in every part name: " + one);
        const sfs::path dir = fresh("fix212_late");
        Fix212Window w;
        w.start(dir / "data", dir / "files");
        const std::string file = (dir / "files" / "a.zip").string();
        const std::string old_part = dl_pause::part_name(file, "11111111"), new_part = dl_pause::part_name(file, "22222222");
        put(old_part, "old");
        put(new_part, "new");
        Probe::late_append(w.engine, 77, old_part);  // the worker of a cancelled download comes back
        CHECK(!there(old_part) && read(new_part) == "new", "fix2_12: it removes its own files only");
        dl_pause::Saved legacy = saved(dead, "paused", 3, file, file + ".perow-part");
        CHECK(dl_pause::parse(dl_pause::serialize({legacy})).size() == 1, "fix2_12: the old part names are still read");
    }

    {   // Point 5: only recorded files are removed
        const sfs::path dir = fresh("fix212_foreign");
        const std::string files = (dir / "files").string();
        const std::string foreign = files + "/x.perow-part", other = files + "/y.perow-keep";
        const std::string running = files + "/big.bin.12345678.perow-part", engines = files + "/big.bin.wkdownload";
        put(foreign, "mine");
        put(other, "mine too");
        const auto month = sfs::file_time_type::clock::now() - std::chrono::hours(24 * 40);
        sfs::last_write_time(foreign, month);
        sfs::last_write_time(other, month);
        put(engines, "0123");
        sfs::create_hard_link(engines, running);
        put(store(dir), dl_pause::serialize({saved(dead, "running", 0, files + "/big.bin", running)}));
        Fix212Window w;
        w.start(dir / "data", dir / "files");
        CHECK(there(foreign) && there(other), "fix2_12: a file nobody recorded stays, whatever its name and age");
        CHECK(!there(running) && !there(store(dir)) && read(engines) == "0123" && w.rows.empty(),
              "fix2_12: a part that was still being written when the window died is removed with its line, nothing else");

        // The line stands while the part does, from the first transfer on.
        Probe::Item it;
        it.state = {dl_pause::Phase::Running, true};
        it.url = "https://example.org/big.bin";
        it.validator = "\"v1\"";
        it.total = whole.size();
        it.target = files + "/big.bin";
        it.part = running;
        Probe::items(w.engine)[9] = std::move(it);
        Probe::save(w.engine);
        const auto lines = dl_pause::parse(read(store(dir)));
        CHECK(lines.size() == 1 && lines[0].status == "running" && lines[0].part == running && lines[0].pid == platform::current_pid(),
              "fix2_12: a running part is recorded with the process");
        Probe::items(w.engine)[9].tor_whole = true;
        Probe::save(w.engine);
        CHECK(read(store(dir)) == std::to_string(platform::current_pid()) + "\tprivate\t" + running + "\n",
              "fix2_12: a download through Tor leaves no address on disk");
    }

    {   // Point 3 in the engine: also what a closed window and another open window hold
        const sfs::path dir = fresh("fix212_delete");
        const std::string files = (dir / "files").string();
        const std::string mine = files + "/a.aaaaaaaa.perow-part", left = files + "/b.bbbbbbbb.perow-part",
                          theirs = files + "/c.cccccccc.perow-part";
        put(mine, "abc");
        put(store(dir), dl_pause::serialize({saved(dead, "paused", 3, files + "/a", mine)}));
        const std::string kept_line = read(store(dir));
        sfs::remove(store(dir));
        Fix212Window w, second;
        second.start(dir / "data", dir / "files");
        put(store(dir), kept_line);
        w.start(dir / "data", dir / "files");
        CHECK(w.rows.size() == 1 && second.rows.empty(), "fix2_12: one window holds the paused download");
        put(left, "def");
        put(theirs, "ghi");
        auto lines = dl_pause::parse(read(store(dir)));
        lines.push_back(saved(dead, "stopped", 3, files + "/b", left));
        lines.push_back(saved(alive, "paused", 3, files + "/c", theirs));
        put(store(dir), dl_pause::serialize(lines));
        port::drop_deleted_downloads(second.rows);
        second.engine.delete_held();
        CHECK(!there(left), "fix2_12: the part a closed window left is deleted");
        CHECK(there(theirs) && there(mine), "fix2_12: an open window deletes its own");
        w.engine.follow();
        CHECK(!there(mine) && w.rows.empty(), "fix2_12: that window deletes it when it sees the mark");
        const auto after = dl_pause::parse(read(store(dir)));
        CHECK(after.size() == 1 && after[0].part == theirs, "fix2_12: the lines of what was deleted are gone");
    }

    {   // Point 6: a file with a second name, or a whole one, is never cut
        const sfs::path dir = fresh("fix212_cut");
        const std::string part = (dir / "files" / "p.perow-part").string(), name = (dir / "files" / "p").string(),
                          rest = (dir / "files" / "r").string();
        put(part, "abcdefXX");
        put(rest, "gh");
        CHECK(dl_pause::may_cut(part, 100) && !dl_pause::may_cut(part, 8), "fix2_12: a whole file is not cut");
        sfs::create_hard_link(part, name);
        CHECK(!dl_pause::may_cut(part, 100), "fix2_12: a file with two names is not cut");
        CHECK(!dl_pause::append_file(part, rest, 6, 100) && read(name) == "abcdefXX", "fix2_12: nor through the append");
        CHECK(!download_resume::join_parts(part, rest, name + "2", 10).empty() && read(name) == "abcdefXX",
              "fix2_12: nor through the join");
    }

    // Point 6: every state a crash can leave behind. After the next start there is the whole file, or a part that goes on,
    // and no finished file is shorter.
    struct Step {
        const char* after;
        size_t part;     // length of the part; 0: no part name
        bool target;     // the final name is there
        bool linked;     // as a second name of the part
        const char* line;  // "" : no line
        uint64_t have;
        bool complete;   // expected: the whole file under its name
    };
    const Step steps[] = {
        {"the rest arrived", 6, false, false, "continued", 6, false},
        {"half of the rest was appended", 11, false, false, "continued", 6, false},
        {"all was appended", 16, false, false, "continued", 6, true},
        {"the line says joining", 16, false, false, "joining", 16, true},
        {"the final name was made", 16, true, true, "joining", 16, true},
        {"the final name was made, the line was still old", 16, true, true, "continued", 6, true},
        {"the part name was removed", 0, true, false, "joining", 16, true},
        {"the line was removed", 0, true, false, "", 0, true},
        {"the first transfer was renamed by the engine", 16, true, true, "running", 0, true},
        {"paused while the engine had not removed its file", 9, false, false, "paused", 6, false},
    };
    int n = 0;
    for (const Step& step : steps) {
        const sfs::path dir = fresh(("fix212_crash" + std::to_string(++n)).c_str());
        const std::string target = (dir / "files" / "big.bin").string(), part = dl_pause::part_name(target, "0a1b2c3d");
        const std::string at = std::string("fix2_12: after \"") + step.after + "\": ";
        if (step.part) put(part, whole.substr(0, step.part));
        if (step.target && step.linked) sfs::create_hard_link(part, target);
        else if (step.target) put(target, whole);
        if (step.part && step.part < whole.size()) put(dl_pause::rest_name(part), whole.substr(6));
        if (*step.line) put(store(dir), dl_pause::serialize({saved(dead, step.line, step.have, target, part)}));
        Fix212Window w;
        w.start(dir / "data", dir / "files");
        if (step.complete) {
            CHECK(read(target) == whole && !there(part) && !there(store(dir)), at + "the whole file, no part, no line");
            CHECK(w.rows.empty() || (w.rows[0].status == "completed" && w.rows[0].dest_path == target), at + "the row is completed");
        } else {
            CHECK(!there(target) && read(part) == whole.substr(0, read(part).size()) && read(part).size() >= 6, at + "a part that goes on");
            CHECK(w.rows.size() == 1 && w.rows[0].status == "paused" && w.rows[0].bytes == read(part).size(), at + "offered again");
        }
    }

    {   // The same with other names in the way
        const sfs::path dir = fresh("fix212_taken");
        const std::string target = (dir / "files" / "big.bin").string(), part = dl_pause::part_name(target, "0a1b2c3d");
        put(part, whole);
        put(target, "somebody else's, 16");
        put(store(dir), dl_pause::serialize({saved(dead, "joining", 16, target, part)}));
        Fix212Window w;
        w.start(dir / "data", dir / "files");
        CHECK(read(target) == "somebody else's, 16" && read((dir / "files" / "big (2).bin").string()) == whole && !there(part),
              "fix2_12: a file that took the name stays, the download gets another");

        const sfs::path two = fresh("fix212_wk");
        const std::string aim = (two / "files" / "big.bin").string(), piece = dl_pause::part_name(aim, "0a1b2c3d");
        put(aim + ".wkdownload", whole.substr(0, 9));
        sfs::create_hard_link(aim + ".wkdownload", piece);
        put(store(two), dl_pause::serialize({saved(dead, "paused", 6, aim, piece)}));
        Fix212Window x;
        x.start(two / "data", two / "files");
        CHECK(read(aim + ".wkdownload") == whole.substr(0, 9) && read(piece) == whole.substr(0, 9) && x.rows.size() == 1 && x.rows[0].bytes == 9,
              "fix2_12: a part with a second name is taken as long as it is, not cut");
    }
#endif
    return 0;
}
