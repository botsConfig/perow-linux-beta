// Address bar, updater package, Go pages, suggestions, themes, privacy, bookmarks, config export.
static int run_core_address_tests() {
    const fs::path& tmp_root = g_tmp_root;
    std::error_code ec;
    // ==================== ADDRESS BAR INPUT ====================
    // Shared native address-bar behavior: direct navigation, search shortcuts and unsafe schemes.
    {
        horeyeus::UserConfig cfg;
        for (const auto& [input, expected] : std::vector<std::pair<std::string, std::string>>{
                 {"  ", "perow://home/"}, {"ABOUT:NOTES", "perow://notes/"},
                 {"about:settings", "perow://settings/"}, {"perow://extensions", "perow://extensions/"},
                 {"HTTPS://example.org/path", "HTTPS://example.org/path"}, {"about:blank", "about:blank"},
                 {"example.org/path?q=1", "https://example.org/path?q=1"},
                 {"localhost:8080/test", "http://localhost:8080/test"},
                 {"127.0.0.1:9000", "http://127.0.0.1:9000"},
                 {"[::1]:8080/test", "http://[::1]:8080/test"},
                 {"[2001:db8::1]:443", "https://[2001:db8::1]:443"},
                 {"?W   privacy & notes", "https://en.wikipedia.org/w/index.php?search=privacy%20%26%20notes"},
                 {"?sp quiet browsing", "https://www.startpage.com/sp/search?query=quiet%20browsing"}}) {
            CHECK(horeyeus::normalize_browser_input(input, cfg) == expected, "Native navigation should resolve " + input);
        }
        for (const std::string input : {"javascript:alert(document.cookie)", "data:text/html,example.org", "vbscript:example.org",
                 "example.org:0", "example.org:65536", "example..org", "-example.org", "[:::]", "[1234]", "?unknown"}) {
            CHECK(horeyeus::normalize_browser_input(input, cfg) == cfg.search_url_for(horeyeus::url_encode(input)),
                  "Invalid or executable address must become a search: " + input);
        }
        CHECK(horeyeus::is_browser_ipv6_host("[::ffff:127.0.0.1]") &&
              !horeyeus::is_browser_ipv6_host("[::ffff:127.0.0.999]"), "IPv4-mapped IPv6 addresses should validate octets");
        cfg.search_engine = "brave";
        CHECK(horeyeus::normalize_browser_input("a useful question", cfg) == cfg.search_url_for("a%20useful%20question"),
              "Plain queries should use the configured search engine");
    }

#if !defined(_WIN32)
    // ==================== UPDATER PACKAGE APPLY ====================
    // An installed 2.1.0 launcher applies the Linux tar.gz with apply_update_package. HOREYEUS_TEST_PACKAGE
    // (make test-package) is the built one; otherwise a stand-in with the same layout.
    {
        namespace up = horeyeus::updater;
        const fs::path root = horeyeus::platform::temp_root_dir() / ("horeyeus-pkg-test-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
        const fs::path data = root / "data";
        fs::create_directories(data / "app");
        std::ofstream(data / "app" / "perow") << "old";
        std::vector<std::string> files = {"perow", "perow-launcher"};
        const char* built = std::getenv("HOREYEUS_TEST_PACKAGE");
        fs::path package = built ? fs::path(built) : root / "stand-in.tar.gz";
        if (built) {
            files.push_back("goruntime.wasm");
            files.push_back("horeyeus-udp");
        } else {
            fs::create_directories(root / "tree" / "perow-linux" / "assets");
            for (const auto& f : files) std::ofstream(root / "tree" / "perow-linux" / f) << "updated";
            CHECK(up::detail::run_argv({"tar", "-czf", package.string(), "-C", (root / "tree").string(), "perow-linux"},
                                       nullptr, nullptr), "build a stand-in package");
        }
        const fs::path downloaded = root / "download.tar.gz";  // apply may delete what it is given
        fs::copy_file(package, downloaded);
        const up::ReleaseManifest man{up::kHorEyeUsVersion, "https://horeyeus.com/p", up::sha256_file(downloaded), "p.tar.gz"};
        std::string err;
        CHECK(up::apply_update_package(downloaded, man, root / "launcher-dir", data.string(), err), "package applies: " + err);
        for (const auto& f : files) CHECK(fs::is_regular_file(data / "app" / f), "updated app has " + f);
        if (built)
            CHECK(fs::is_regular_file(data / "app" / "horeyeus-base") && fs::is_regular_file(data / "app" / "horeyeus-launcher"),
                  "the package still has the earlier program names, for installed copies");
        CHECK(fs::file_size(data / "app" / "perow") != 3, "old binary replaced");
        CHECK((fs::status(data / "app" / "perow").permissions() & fs::perms::owner_exec) != fs::perms::none,
              "updated browser is executable");
        CHECK(up::resolve_browser_binary(root / "launcher-dir", data.string()) == data / "app" / "perow",
              "the updated binary is the one started");
        CHECK(up::write_installed_version(data.string(), "2.1.0", man.sha256) &&
              up::resolve_browser_binary(root / "launcher-dir", data.string()) == root / "launcher-dir" / "perow",
              "a download older than the installed browser is not started");

        // The public channel still ships the earlier names: such a package applies and its programs are started.
        fs::create_directories(root / "old-tree" / "horeyeus-base-linux");
        for (const char* f : {"horeyeus-base", "horeyeus-launcher"}) std::ofstream(root / "old-tree" / "horeyeus-base-linux" / f) << "older names";
        const fs::path old_package = root / "old.tar.gz";
        CHECK(up::detail::run_argv({"tar", "-czf", old_package.string(), "-C", (root / "old-tree").string(), "horeyeus-base-linux"},
                                   nullptr, nullptr), "build a package with the earlier names");
        const up::ReleaseManifest old_man{up::kHorEyeUsVersion, "https://horeyeus.com/p", up::sha256_file(old_package), "p.tar.gz"};
        CHECK(up::apply_update_package(old_package, old_man, root / "launcher-dir", data.string(), err),
              "a package with the earlier names applies: " + err);
        CHECK(up::resolve_browser_binary(root / "launcher-dir", data.string()) == data / "app" / "horeyeus-base",
              "its browser is the one started");
        fs::create_directories(root / "installed");
        std::ofstream(root / "installed" / "horeyeus-base") << "x";
        CHECK(up::resolve_browser_binary(root / "installed", (root / "no-data").string()) == root / "installed" / "horeyeus-base",
              "an installed copy with the earlier name is found");
        std::ofstream(root / "installed" / "perow") << "x";
        CHECK(up::resolve_browser_binary(root / "installed", (root / "no-data").string()) == root / "installed" / "perow",
              "the new name is looked for first");
        fs::remove_all(root);
    }
#endif

    // ==================== GO PAGES ====================
    // go:// pages (Go compiled to WebAssembly).
    {
        horeyeus::UserConfig cfg;
        CHECK(horeyeus::is_go_url("go://example.org") && horeyeus::is_go_url("GO://example.org") &&
              !horeyeus::is_go_url("https://go.dev") && !horeyeus::is_go_url("go:example.org"), "go:// prefix detection");
        for (const auto& [input, expected] : std::vector<std::pair<std::string, std::string>>{
                 {"go://example.org/app.wasm?v=1#top", "https://example.org/app.wasm?v=1#top"},
                 {"GO://example.org:8443", "https://example.org:8443"},
                 {"go://localhost:8000/app.wasm", "http://localhost:8000/app.wasm"},
                 {"go://127.0.0.1/app.wasm", "http://127.0.0.1/app.wasm"},
                 {"go://[::1]:8000/app.wasm", "http://[::1]:8000/app.wasm"},
                 {"go://localhost.example.org/a", "https://localhost.example.org/a"}}) {
            CHECK(horeyeus::go_target_url(input) == expected, "go:// target of " + input);
            CHECK(horeyeus::normalize_browser_input(input, cfg) == input, "go:// address passes through: " + input);
        }
        for (const std::string input : {"go://", "go:///app.wasm", "go://:80/", "go://localhost@evil.org/",
                 "go://exa mple.org/", "go://example.org/<x>", "go://example.org/a\\b", "go://[::1]evil.org/"}) {
            CHECK(horeyeus::go_target_url(input).empty(), "Invalid go:// address: " + input);
            CHECK(horeyeus::normalize_browser_input(input, cfg) == cfg.search_url_for(horeyeus::url_encode(input)),
                  "Invalid go:// address must become a search: " + input);
        }
        CHECK(horeyeus::go_target_url("https://example.org/").empty(), "Only go:// has a go target");
        CHECK(horeyeus::go_origin("go://Example.org:443/a?b") == "https://example.org" &&
              horeyeus::go_origin("go://localhost:8000/x") == "http://localhost:8000", "Origin of a go:// page");
        const std::string print(43, 'A');
        for (const std::string& input : {"goudp://127.0.0.1:4433/" + print, "goudp://[::1]:1/" + print}) {
            CHECK(horeyeus::normalize_browser_input(input, cfg) == input, "goudp:// address passes through: " + input);
        }
        for (const std::string& input : {std::string("goudp://"), "goudp://host/" + print, std::string("goudp://host:1/"),
                 "goudp://a@host:1/" + print, "goudp://host:1/" + print + "?x", "goudp://host:x/" + print}) {
            CHECK(horeyeus::normalize_browser_input(input, cfg) == cfg.search_url_for(horeyeus::url_encode(input)),
                  "Invalid goudp:// address must become a search: " + input);
        }
    }

    // ==================== GOUDP HELPER LINES AND COMMANDS ====================
    // goudp:// helper lines and page commands (shared by the Linux, macOS and Windows ports).
    {
        using horeyeus::go_udp_filter_line;
        using horeyeus::go_udp_command_for;
        auto id = go_udp_filter_line("ID QUJD+/=");
        CHECK(id && id->kind == "ID" && id->value == "QUJD+/=" && !id->fatal, "goudp ID line passes");
        CHECK(!go_udp_filter_line("APP not base64!"), "goudp APP with non-base64 is dropped");
        CHECK(!go_udp_filter_line("EVAL alert(1)") && !go_udp_filter_line(""), "unknown goudp lines are dropped");
        auto st = go_udp_filter_line("STATE disconnected bad\x01thing\r");
        CHECK(st && st->kind == "STATE" && st->value == "disconnected bad thing", "goudp STATE is cleaned");
        auto err = go_udp_filter_line("ERR wrong server key");
        CHECK(err && err->fatal, "goudp ERR is fatal");
        CHECK(go_udp_command_for("ready", 0) == "READY", "goudp ready");
        CHECK(go_udp_command_for("send aGk=", 0) == "MSG aGk=\n", "goudp send -> MSG");
        CHECK(go_udp_command_for("save aGk=", 0) == "SAVE aGk=\n", "goudp save -> SAVE");
        CHECK(go_udp_command_for("send a\nSAVE x", 0).empty(), "goudp send cannot inject a second line");
        CHECK(go_udp_command_for("send ", 0).empty() && go_udp_command_for("exec x", 0).empty(), "goudp junk is dropped");
        CHECK(go_udp_command_for("send " + std::string(87401, 'A'), 0).empty(), "goudp MSG over 64 KiB is dropped");
        CHECK(!go_udp_command_for("save " + std::string(1400000, 'A'), 0).empty(), "goudp SAVE up to 1 MiB passes");
        CHECK(go_udp_command_for("send aGk=", horeyeus::kGoUdpMaxQueued + 1).empty(), "goudp queue limit");
        CHECK(go_udp_command_for("dgram aGk=", 0) == "DGRAM aGk=\n", "goudp dgram -> DGRAM (call media)");
        CHECK(go_udp_command_for("dgram " + std::string(1540, 'A'), 0).empty(), "goudp dgram size limit");
        CHECK(go_udp_command_for("dgram a\nMSG x", 0).empty(), "goudp dgram rejects newlines");
        CHECK(horeyeus::go_udp_filter_line("DGRAM aGk=").has_value(), "goudp DGRAM line reaches the page");
        CHECK(!horeyeus::go_udp_filter_line("DGRAM not base64!").has_value(), "goudp DGRAM must be base64");
        CHECK(horeyeus::go_udp_js_escape("a'b\\c\n") == "a\\'b\\\\c ", "goudp JS escaping");
    }

    // ==================== HISTORY SUGGESTIONS ====================
    // Address-bar recommendations from history.
    {
        using horeyeus::suggest_from_history;
        const std::vector<std::string> h = {
            "https://www.github.com/foo", "https://news.ycombinator.com/", "perow://settings/",
            "https://docs.github.com/en/get-started", "http://example.org/git-guide", "https://www.github.com/foo",
            "about:blank", "goudp://127.0.0.1:1/AAAA", "https://gitlab.com/"};
        auto r = suggest_from_history(h, "git");
        CHECK(r.size() == 4, "history suggest: four http(s) matches for 'git' (got " + std::to_string(r.size()) + ")");
        CHECK(!r.empty() && r[0] == "https://www.github.com/foo", "history suggest: prefix + most visited first");
        CHECK(r.size() > 1 && r[1] == "https://gitlab.com/", "history suggest: other prefix match second");
        CHECK(r.size() == 4 && r[2] == "http://example.org/git-guide" && r[3] == "https://docs.github.com/en/get-started",
              "history suggest: equal word-start matches, newer first");
        auto sub = suggest_from_history({"https://a.org/legit", "https://b.org/x-git"}, "git");
        CHECK(sub.size() == 2 && sub[0] == "https://b.org/x-git", "history suggest: word start beats substring");
        CHECK(std::find(r.begin(), r.end(), "goudp://127.0.0.1:1/AAAA") == r.end(), "history suggest: only http(s)");
        CHECK(suggest_from_history(h, "  ").empty() && suggest_from_history(h, "zzz").empty(), "history suggest: no junk");
        CHECK(suggest_from_history(h, "HTTPS://WWW.GitHub").size() == 2 && suggest_from_history(h, "HTTPS://WWW.GitHub")[0] == "https://www.github.com/foo", "history suggest: scheme/www/case ignored");
        CHECK(suggest_from_history(h, "g", 2).size() == 2, "history suggest: limit");
    }

    // ==================== SIMILAR SEARCHES AND COMBINED LIST ====================
    // Similar searches and the combined address-bar list.
    {
        using namespace horeyeus;
        CHECK(search_query_from_url("https://duckduckgo.com/?q=rust+async%20book&ia=web") == "rust async book", "search query: duckduckgo + decoding");
        CHECK(search_query_from_url("https://www.startpage.com/sp/search?query=Linux%20Mint") == "Linux Mint", "search query: startpage keeps case");
        CHECK(search_query_from_url("https://en.wikipedia.org/w/index.php?search=Ada+Lovelace") == "Ada Lovelace", "search query: wikipedia");
        CHECK(search_query_from_url("https://scholar.google.com/scholar?q=quic") == "quic", "search query: scholar");
        CHECK(search_query_from_url("https://www.google.de/search?client=x&q=wetter") == "wetter", "search query: google any tld");
        CHECK(search_query_from_url("https://example.com/?q=nope").empty() && search_query_from_url("https://notduckduckgo.com/?q=x").empty(),
              "search query: other sites ignored");
        CHECK(search_query_from_url("https://duckduckgo.com/?q=%0a%0d").empty(), "search query: control characters dropped");
        const std::vector<std::string> h = {
            "https://duckduckgo.com/?q=rust+async+book", "https://github.com/rust-lang/rust",
            "https://search.brave.com/search?q=rust+borrow+checker", "https://duckduckgo.com/?q=python+async",
            "https://duckduckgo.com/?q=Rust+async+book", "https://duckduckgo.com/?q=gardening+tips",
            "https://www.rust-lang.org/learn"};
        auto s = suggest_searches(h, "rust");
        CHECK(s.size() == 2 && s[0] == "Rust async book" && s[1] == "rust borrow checker",
              "similar searches: prefix matches, repeated + newest spelling first");
        auto s2 = suggest_searches(h, "async");
        CHECK(s2.size() == 2, "similar searches: shared word matches (got " + std::to_string(s2.size()) + ")");
        {
            auto same = suggest_searches(h, "rust async book");
            bool repeated = false;
            for (const auto& x : same) if (suggest_lower(x) == "rust async book") repeated = true;
            CHECK(!repeated && same.size() == 2, "similar searches: exact typed search not repeated");
        }
        CHECK(suggest_searches(h, "zzz").empty() && suggest_searches(h, " ").empty(), "similar searches: no junk");
        auto a = suggest_for_address_bar(h, "rust", 8);
        size_t sites = 0, searches = 0;
        for (const auto& x : a) (x.search ? searches : sites)++;
        CHECK(sites == 2 && searches == 2, "address bar: visited sites + similar searches (sites " + std::to_string(sites) +
              ", searches " + std::to_string(searches) + ")");
        CHECK(!a.empty() && !a[0].search && a.back().search, "address bar: sites first, searches after");
        bool no_results_pages = true;
        for (const auto& x : a) if (!x.search && !search_query_from_url(x.value).empty()) no_results_pages = false;
        CHECK(no_results_pages, "address bar: search-result pages shown as searches, not as sites");
        CHECK(suggest_for_address_bar(h, "r", 3).size() == 3, "address bar: limit");
    }

    // ==================== SCREENSHOT FILE NAMES ====================
    {
        std::tm t{};
        t.tm_year = 126; t.tm_mon = 11; t.tm_mday = 5; t.tm_hour = 9; t.tm_min = 7; t.tm_sec = 3;
        CHECK(horeyeus::port::screenshot_file_name("https://Sub.Example.com:8443/a/b?q=1", t) == "PEROW-sub.example.com-20261205-090703.png",
              "screenshot name: lower-case host, no port or path, local time stamp");
        CHECK(horeyeus::port::screenshot_file_name("perow://home/", t) == "PEROW-page-20261205-090703.png", "screenshot name: internal page falls back to \"page\"");
        CHECK(horeyeus::port::screenshot_file_name("https://[::1]/x", t).find('[') == std::string::npos &&
              horeyeus::port::screenshot_file_name("https://[::1]/x", t).find(':') == std::string::npos, "screenshot name: no brackets or colons");
        const std::string odd = horeyeus::port::screenshot_file_name("https://a..b/../../x", t);
        CHECK(odd.find('/') == std::string::npos && odd.find("..") == std::string::npos, "screenshot name: no path tricks (" + odd + ")");
        CHECK(horeyeus::port::screenshot_file_name("https://" + std::string(300, 'a') + ".com/", t).size() < 100, "screenshot name: long hosts are cut");
        CHECK(horeyeus::port::screenshot_blocked_for("perow://passwords/") && horeyeus::port::screenshot_blocked_for("perow://passkeys/") &&
              !horeyeus::port::screenshot_blocked_for("https://example.com/"), "screenshot: password and passkey pages are blocked");
        const auto* shot = horeyeus::keybinds::find_action("screenshot");
        const auto* shot_full = horeyeus::keybinds::find_action("screenshot_full");
        const auto* later = horeyeus::keybinds::find_action("read_later");
        CHECK(shot && shot_full && later && shot->defaults[0] == "ctrl+shift+s" && shot_full->defaults[0] == "ctrl+alt+s" && later->defaults[0] == "ctrl+shift+d",
              "screenshot and read-later actions exist with their default keys");
    }

    // ==================== READING LIST ====================
    {
        using horeyeus::ReadingList;
        const fs::path dir = test_tmp_path("horeyeus_test_reading_list");
        std::error_code ec;
        fs::remove_all(dir, ec);
        {
            ReadingList rl;
            rl.init(dir.string());
            CHECK(rl.items().empty(), "reading list: starts empty");
            CHECK(rl.add("https://example.com/a", "First", 1000) == ReadingList::AddResult::Added, "reading list: add");
            CHECK(rl.add("https://example.com/a", "Again", 2000) == ReadingList::AddResult::Already && rl.items().size() == 1, "reading list: same URL is not added twice");
            CHECK(rl.add("javascript:alert(1)", "x") == ReadingList::AddResult::Rejected &&
                  rl.add("file:///etc/passwd", "x") == ReadingList::AddResult::Rejected &&
                  rl.add("perow://home/", "x") == ReadingList::AddResult::Rejected &&
                  rl.add("https://a b.com/", "x") == ReadingList::AddResult::Rejected &&
                  rl.add("https://", "x") == ReadingList::AddResult::Rejected, "reading list: only plain http and https URLs");
            rl.add("http://example.org/b", "Second\twith\ttabs\nand newline", 3000);
            CHECK(rl.items().size() == 2 && rl.items()[0].url == "http://example.org/b", "reading list: newest first");
            CHECK(rl.items()[0].title == "Second with tabs and newline", "reading list: tabs and line breaks in a title become spaces");
            CHECK(rl.unread_count() == 2 && rl.toggle_read("https://example.com/a") && rl.unread_count() == 1 && rl.items()[1].read, "reading list: toggle read");
            CHECK(!rl.toggle_read("https://nope.example/") && !rl.remove("https://nope.example/"), "reading list: unknown URL is a no-op");
            rl.add("https://example.net/", "", 4000);
            CHECK(rl.items()[0].title == "https://example.net/", "reading list: empty title falls back to the URL");
        }
        {
            ReadingList rl;
            rl.init(dir.string());
            CHECK(rl.items().size() == 3 && rl.items()[2].url == "https://example.com/a" && rl.items()[2].read && rl.items()[2].added == 1000,
                  "reading list: survives a restart (order, read flag, time)");
            CHECK(rl.remove("http://example.org/b") && rl.items().size() == 2, "reading list: remove");
            CHECK(!fs::exists(rl.file_path().string() + ".tmp"), "reading list: no temporary file is left behind");
        }
        {   // a damaged file costs the bad lines only
            std::ofstream(dir / "reading_list.tsv")
                << "garbage line without tabs\n"
                << "https://ok.example/one\tGood one\t1700000000\t0\n"
                << "javascript:alert(1)\tBad scheme\t1700000000\t0\n"
                << "https://ok.example/two\tBad time\tabc\t0\n"
                << "https://ok.example/three\tBad flag\t1700000000\t7\n"
                << "https://ok.example/one\tDuplicate\t1700000001\t1\n"
                << "https://ok.example/four\tCRLF line\t1700000002\t1\r\n"
                << "\n";
            ReadingList rl;
            rl.init(dir.string());
            CHECK(rl.items().size() == 2 && rl.items()[0].url == "https://ok.example/one" && rl.items()[1].url == "https://ok.example/four" && rl.items()[1].read,
                  "reading list: corrupt lines are skipped, the rest is kept");
        }
        {   // cap: a full list drops its oldest read item, and refuses when everything is unread
            ReadingList rl;
            fs::remove_all(dir, ec);
            rl.init(dir.string());
            for (size_t i = 0; i < ReadingList::kMaxItems; ++i) rl.add("https://cap.example/" + std::to_string(i), "t", 100 + static_cast<long long>(i));
            CHECK(rl.items().size() == ReadingList::kMaxItems, "reading list: holds 500 items");
            CHECK(rl.add("https://cap.example/extra", "t") == ReadingList::AddResult::Full && rl.items().size() == ReadingList::kMaxItems, "reading list: full of unread items refuses a new one");
            rl.set_read("https://cap.example/7", true);
            CHECK(rl.add("https://cap.example/extra", "t") == ReadingList::AddResult::Added && rl.items().size() == ReadingList::kMaxItems && !rl.contains("https://cap.example/7"),
                  "reading list: a full list drops its oldest read item");
        }
        {
            std::string long_title(1000, 'e');
            long_title += "\xC3\xA9";
            CHECK(ReadingList::clean_title(long_title).size() <= ReadingList::kMaxTitle, "reading list: long titles are cut");
            const std::string cut = ReadingList::clean_title(std::string(299, 'a') + "\xC3\xA9\xC3\xA9");
            CHECK(cut.size() == 299, "reading list: titles are cut on a character boundary");
            CHECK(horeyeus::reading_age_text(1000, 990) == "just now" && horeyeus::reading_age_text(10000, 10000 - 60) == "1 minute ago" &&
                  horeyeus::reading_age_text(1000000, 1000000 - 3 * 86400) == "3 days ago" && horeyeus::reading_age_text(100, 5000) == "just now",
                  "reading list: age text");
        }
        {   // the page
            horeyeus::UserConfig cfg;
            ReadingList rl;
            fs::remove_all(dir, ec);
            rl.init(dir.string());
            const std::string empty = horeyeus::build_reading_page_html(rl, cfg, 5000);
            CHECK(empty.find("<p class=\"empty-title\">Nothing saved yet</p><p class=\"muted\">Press " + horeyeus::shortcut_kbd("Ctrl+Shift+D") + " on a page to save it here.</p>") != std::string::npos, "reading page: empty state text");
            rl.add("https://example.com/a?x=1&y=2", "<script>alert(1)</script> \"quoted\"", 1000);
            rl.add("https://example.org/b", "Newer unread", 2000);
            rl.add("https://example.net/c", "Old read", 500);
            rl.set_read("https://example.net/c", true);
            const std::string html = horeyeus::build_reading_page_html(rl, cfg, 2000 + 3 * 86400);
            CHECK(html.find("<script>alert(1)</script>") == std::string::npos && html.find("&lt;script&gt;alert(1)&lt;/script&gt;") != std::string::npos,
                  "reading page: titles are HTML-escaped");
            CHECK(html.find("x=1&amp;y=2") != std::string::npos, "reading page: URLs are escaped in attributes");
            const size_t unread_pos = html.find("Newer unread"), read_pos = html.find("Old read");
            CHECK(unread_pos != std::string::npos && read_pos != std::string::npos && unread_pos < read_pos, "reading page: unread items come first");
            CHECK(html.find("added 3 days ago") != std::string::npos && html.find(">Read again</button>") != std::string::npos && html.find(">Done</button>") != std::string::npos &&
                  html.find("reading_toggle:") != std::string::npos && html.find("reading_remove:") != std::string::npos && html.find("reading-search") != std::string::npos,
                  "reading page: buttons, filter and age text");
            CHECK(html.find("Nothing saved yet") == std::string::npos, "reading page: no empty text when there are items");
        }
        {
            CHECK(horeyeus::normalize_browser_input("about:reading", horeyeus::UserConfig{}) == "perow://reading/", "about:reading opens the reading list");
        }
        fs::remove_all(dir, ec);
    }

    // ==================== COMBINED SUGGESTIONS ====================
    // Combined suggestions: past searches, pages, bookmarks, recommended (one ranking rule, see history_suggest.hpp).
    {
        using namespace horeyeus;
        const std::vector<std::string> h = {  // oldest first
            "https://duckduckgo.com/?q=rust+async+book", "https://www.rust-lang.org/learn", "https://example.org/learn-rust",
            "https://duckduckgo.com/?q=trust+issues", "https://duckduckgo.com/?q=gardening+tips",
            "https://search.brave.com/search?q=rust+borrow+checker", "https://example.com/trusted", "goudp://x/AAAA",
            "https://duckduckgo.com/?q=rust+async+book"};
        const std::vector<SuggestBookmark> bm = {{"https://crates.io/", "Rust crates"}, {"https://example.net/x", "Cooking"}};
        auto kinds = [](const std::vector<Suggestion>& v) {
            std::string k;
            for (const auto& s : v) k += s.kind == SuggestKind::Past ? 'S' : s.kind == SuggestKind::Page ? 'P'
                                         : s.kind == SuggestKind::Bookmark ? 'B' : 'R';
            return k;
        };
        auto r = suggest_combined(h, bm, "rust");
        CHECK(kinds(r) == "SSPBPSP", "combined: one list, best rank first, then past < page < bookmark (" + kinds(r) + ")");
        CHECK(r.size() >= 3 && r[0].value == "rust async book" && r[1].value == "rust borrow checker",
              "combined: prefix past searches first, most recent first (got " + (r.empty() ? std::string("none") : r[0].value) + ")");
        CHECK(r.size() >= 6 && r[5].value == "trust issues", "combined: substring past search after the better-ranked rows");
        bool has_bm = false, has_page_prefix = false;
        for (const auto& s : r) {
            if (s.kind == SuggestKind::Bookmark && s.value == "https://crates.io/") has_bm = true;
            if (s.kind == SuggestKind::Page && s.value == "https://www.rust-lang.org/learn") has_page_prefix = true;
        }
        CHECK(has_bm && has_page_prefix, "combined: bookmarks and visited pages included");
        size_t first_page = 99;
        for (size_t i = 0; i < r.size(); ++i) if (r[i].kind == SuggestKind::Page) { first_page = i; break; }
        CHECK(first_page != 99 && r[first_page].value == "https://www.rust-lang.org/learn",
              "combined: page prefix match before word-start/substring page matches");
        CHECK(r.size() <= 8, "combined: at most 8 rows");
        bool rec_shown = false;
        for (const auto& s : r) if (s.kind == SuggestKind::Recommended) rec_shown = true;
        CHECK(!rec_shown, "combined: no recommended rows when no starter matches the text");
        CHECK([&] { for (const auto& s : suggest_combined(h, bm, "rust async book")) if (s.kind == SuggestKind::Past && s.value == "rust async book") return false; return true; }(),
              "combined: the exact typed search is not repeated");
        CHECK(suggest_combined(h, bm, "cook").size() == 1 && suggest_combined(h, bm, "cook")[0].kind == SuggestKind::Bookmark &&
                  suggest_combined(h, bm, "cook")[0].value == "https://example.net/x",
              "combined: bookmark matched by title");
        CHECK(suggest_combined(h, bm, "https://www.crates")[0].value == "https://crates.io/", "combined: scheme/www ignored for addresses");
        CHECK(suggest_combined(h, bm, "WEATHER").size() == 1 && suggest_combined(h, bm, "WEATHER")[0].kind == SuggestKind::Recommended &&
                  suggest_combined(h, bm, "WEATHER")[0].value == "weather today",
              "combined: recommended search shown when it is the only match");
        auto fallback = suggest_combined(h, bm, "qqzz");
        CHECK(fallback.size() == 6 && kinds(fallback) == "RRRRRR", "combined: starter list when nothing matches at all");
        CHECK(suggest_combined(h, bm, "qqzz.example").empty() && suggest_combined(h, bm, "  ").empty() &&
                  suggest_combined(h, bm, "qqzz wwxx").empty(),
              "combined: no starters for addresses, multi-word searches or empty input");
        CHECK(suggest_combined(h, bm, std::string(300, 'a')).empty(), "combined: oversized input ignored");
        // Cap of 8 with many matches of every kind.
        std::vector<std::string> many;
        for (int i = 0; i < 20; ++i) many.push_back("https://duckduckgo.com/?q=alpha+" + std::to_string(i));
        for (int i = 0; i < 20; ++i) many.push_back("https://site" + std::to_string(i) + ".org/alpha");
        std::vector<SuggestBookmark> mbm;
        for (int i = 0; i < 20; ++i) mbm.push_back({"https://b" + std::to_string(i) + ".org/", "alpha " + std::to_string(i)});
        auto capped = suggest_combined(many, mbm, "alpha");
        CHECK(capped.size() == 8 && kinds(capped) == "SSSSBBBP", "combined: cap of 8, per-kind limits 4/4/3/2 on the first pass (" + kinds(capped) + ")");
        // Recommended starters are mixed in, only slightly below the user's own data.
        {
            const std::vector<std::string> wh = {"https://example.org/news/world-clock", "https://duckduckgo.com/?q=world+cup"};
            auto w = suggest_combined(wh, {}, "world");
            CHECK(kinds(w) == "SRP" && w[0].value == "world cup" && w[1].value == "world clock",
                  "combined: same rank, past search beats recommended (" + kinds(w) + ")");
            CHECK(w.size() == 3 && w[2].value == "https://example.org/news/world-clock",
                  "combined: better-ranked recommended beats worse-ranked history page");
            auto w2 = suggest_combined({"https://world.example.org/"}, {}, "world");
            CHECK(kinds(w2) == "PR", "combined: same rank, page beats recommended (" + kinds(w2) + ")");
            auto w3 = suggest_combined({"https://duckduckgo.com/?q=reclock+tips"}, {}, "clock");
            CHECK(kinds(w3) == "RS" && w3[0].value == "world clock",
                  "combined: recommended word-start match beats a substring past search (" + kinds(w3) + ")");
        }
        CHECK(capped[0].value == "alpha 19", "combined: most recent past search first");
        // Unused share goes to the next kinds.
        auto only_pages = suggest_combined({"https://a.org/zeta1", "https://a.org/zeta2", "https://a.org/zeta3", "https://a.org/zeta4",
                                            "https://a.org/zeta5", "https://a.org/zeta6", "https://a.org/zeta7", "https://a.org/zeta8",
                                            "https://a.org/zeta9"}, {}, "a.org");
        CHECK(only_pages.size() == 8, "combined: unused share goes to other kinds");
        // Only local data: entries come from history and bookmarks, the recommended list is fixed and local.
        auto ents = suggest_entries(h, bm);
        size_t nrec = 0;
        for (const auto& e : ents) if (e.kind == SuggestKind::Recommended) ++nrec;
        CHECK(nrec == suggest_recommended_queries().size() && nrec == 6, "combined: six built-in starter searches");
        bool only_web = true;
        for (const auto& e : ents) if (e.value.find("goudp://") != std::string::npos) only_web = false;
        CHECK(only_web, "combined: only http(s) pages are suggested");
    }

    // Live search suggestions (web_suggest.hpp): parser, provider address, when to ask, merge. No network here.
    {
        using namespace horeyeus;
        auto p = parse_opensearch_suggestions(R"(["youtub",["youtube","youtube music","youtube kids"]])", 8);
        CHECK(p.size() == 3 && p[0] == "youtube" && p[2] == "youtube kids", "websug: OpenSearch list is parsed");
        p = parse_opensearch_suggestions("  [ \"a\" , [ \"x\" , \"y\" ] , [\"\"], [\"https://e.org\"] ]", 8);
        CHECK(p.size() == 2 && p[1] == "y", "websug: whitespace and the extra Wikipedia lists are accepted");
        p = parse_opensearch_suggestions(R"(["q",["a \"b\" c","back\\slash","sl\/ash"]])", 8);
        CHECK(p.size() == 3 && p[0] == "a \"b\" c" && p[1] == "back\\slash" && p[2] == "sl/ash", "websug: string escapes are decoded");
        p = parse_opensearch_suggestions(R"(["q",["caf\u00e9","\u20ac uro","\ud83d\ude00 smile"]])", 8);
        CHECK(p.size() == 3 && p[0] == "caf\xC3\xA9" && p[1] == "\xE2\x82\xAC uro" && p[2] == "\xF0\x9F\x98\x80 smile",
              "websug: \\uXXXX (with surrogate pairs) becomes UTF-8");
        CHECK(parse_opensearch_suggestions("", 8).empty() && parse_opensearch_suggestions("<html>", 8).empty() &&
              parse_opensearch_suggestions(R"(["q",["a","b")", 8).empty() && parse_opensearch_suggestions(R"(["q",["a",5]])", 8).empty() &&
              parse_opensearch_suggestions(R"({"q":["a"]})", 8).empty() && parse_opensearch_suggestions(R"(["q",["a\x"]])", 8).empty() &&
              parse_opensearch_suggestions(R"(["q",["\ud83d"]])", 8).empty() && parse_opensearch_suggestions(R"(["q",[]])", 8).empty() &&
              parse_opensearch_suggestions(R"(["q","a"])", 8).empty(),
              "websug: malformed answers give no rows");
        p = parse_opensearch_suggestions("[\"q\",[\"ok\",\"" + std::string(201, 'x') + "\",\"\",\"tab\\there\",\"" + std::string(200, 'y') + "\"]]", 8);
        CHECK(p.size() == 2 && p[0] == "ok" && p[1].size() == 200, "websug: empty, oversized and control-character entries are dropped");
        p = parse_opensearch_suggestions(R"(["q",["1","2","3","4","5"]])", 3);
        CHECK(p.size() == 3, "websug: parser keeps at most max rows");
        CHECK(parse_opensearch_suggestions("[\"q\",[\"" + std::string(70000, 'a') + "\"]]", 8).empty(), "websug: oversized body is refused");

        CHECK(web_suggest_url("ddg", "a%20b") == "https://duckduckgo.com/ac/?type=list&q=a%20b", "websug: DuckDuckGo address");
        CHECK(web_suggest_url("startpage", "x") == "https://duckduckgo.com/ac/?type=list&q=x" &&
              web_suggest_url("scholar", "x") == "https://duckduckgo.com/ac/?type=list&q=x" &&
              web_suggest_url("something-else", "x") == "https://duckduckgo.com/ac/?type=list&q=x",
              "websug: Startpage, Scholar and unknown engines use DuckDuckGo");
        CHECK(web_suggest_url("brave", "x") == "https://search.brave.com/api/suggest?q=x", "websug: Brave address");
        CHECK(web_suggest_url("wikipedia", "x") == "https://en.wikipedia.org/w/api.php?action=opensearch&limit=8&search=x" &&
              web_suggest_url("wiki", "x") == web_suggest_url("wikipedia", "x"), "websug: Wikipedia address");

        UserConfig wc;
        CHECK(wc.web_suggestions_enabled, "web_suggestions_enabled defaults to on");
        CHECK(web_suggest_wanted(wc, "youtub") && web_suggest_wanted(wc, "  Rust async "), "websug: asked for ordinary typed text");
        CHECK(!web_suggest_wanted(wc, "y") && !web_suggest_wanted(wc, "   ") && !web_suggest_wanted(wc, std::string(257, 'a')),
              "websug: not asked for under 2 or over 256 bytes");
        CHECK(!web_suggest_wanted(wc, "perow://settings") && !web_suggest_wanted(wc, "goudp://host/room") &&
              !web_suggest_wanted(wc, "go://x") && !web_suggest_wanted(wc, "file:///etc/hosts") && !web_suggest_wanted(wc, "about:blank") &&
              !web_suggest_wanted(wc, "PEROW://home"),
              "websug: the browser's own schemes are never sent");
        CHECK(!web_suggest_wanted(wc, "?w cats") && !web_suggest_wanted(wc, "?s cats") && !web_suggest_wanted(wc, "?b cats"),
              "websug: ?w / ?s / ?b prefixes are never sent");
        UserConfig tor_on;
        tor_on.tor_whole_browser = true;
        CHECK(tor_on.web_suggestions_enabled && !web_suggest_wanted(tor_on, "youtub"), "websug: Tor mode on + setting on => never asked");
        CHECK(!web_suggest_wanted(wc, "youtub", true), "websug: a Tor tab never asks either");
        UserConfig off;
        off.web_suggestions_enabled = false;
        CHECK(!web_suggest_wanted(off, "youtub"), "websug: setting off => never asked");
        UserConfig own;
        own.search_engine = "custom";
        CHECK(!web_suggest_wanted(own, "youtub"), "websug: a custom search address => never sent to another provider");
        CHECK(build_home_page_html(BookmarkManager(), own).find("const WEB_SUG=false;") != std::string::npos, "websug: the start page does not ask with a custom search address");
        {
            const fs::path dir = horeyeus::platform::temp_root_dir() / ("horeyeus-websug-test-" + UserConfig::new_bridge_token().substr(0, 12));
            std::error_code wec;
            fs::create_directories(dir, wec);
            const std::string ini = (dir / "config.ini").string();
            off.save(ini);
            UserConfig back;
            back.load(ini);
            CHECK(!back.web_suggestions_enabled, "web_suggestions_enabled=off survives save/load");
            wc.save(ini);
            UserConfig back_on;
            back_on.web_suggestions_enabled = false;
            back_on.load(ini);
            CHECK(back_on.web_suggestions_enabled, "web_suggestions_enabled=on survives save/load");
            fs::remove_all(dir, wec);
        }
        const std::string settings_html = build_settings_page_html(wc, ExtensionsManager());
        CHECK(settings_html.find("cfg_websug") != std::string::npos && settings_html.find("Live search suggestions") != std::string::npos &&
              settings_html.find("Off while Tor mode is on.") != std::string::npos,
              "Settings offer the Live search suggestions switch with its Tor note");

        const std::vector<Suggestion> starters = {{SuggestKind::Recommended, "weather today", "weather today"},
                                                  {SuggestKind::Recommended, "latest news", "latest news"}};
        auto m = suggest_merge_web(starters, {"youtube", "youtube music"}, "youtub");
        CHECK(m.size() == 2 && m[0].kind == SuggestKind::Recommended && m[0].label == "youtube" && m[0].value == "youtube" &&
              m[1].value == "youtube music", "websug merge: starters are dropped when web rows exist");
        m = suggest_merge_web(starters, {}, "youtub");
        CHECK(m.size() == 2 && m[0].value == "weather today", "websug merge: unchanged with no web rows");
        m = suggest_merge_web(starters, {"YouTub", " youtub "}, "youtub");
        CHECK(m.size() == 2 && m[0].value == "weather today", "websug merge: unchanged when every web row is the typed text");
        std::vector<Suggestion> local;
        for (int i = 0; i < 6; ++i) local.push_back({i % 2 ? SuggestKind::Page : SuggestKind::Past, "local " + std::to_string(i), "local " + std::to_string(i)});
        local.push_back({SuggestKind::Bookmark, "Rust Book", "https://doc.rust-lang.org/book/"});
        local.push_back({SuggestKind::Recommended, "world clock", "world clock"});
        m = suggest_merge_web(local, {"w1", "RUST", "Local 1", "w1", "rust", "w2", "w3", "w4", "w5", "w6"}, "rust");
        bool order_ok = m.size() == 8;
        for (size_t i = 0; order_ok && i < 4; ++i) order_ok = m[i].value == "local " + std::to_string(i) && m[i].kind != SuggestKind::Recommended;
        CHECK(order_ok, "websug merge: local rows first, at most 4, 8 rows in all");
        CHECK(m.size() == 8 && m[4].value == "w1" && m[5].value == "w2" && m[6].value == "w3" && m[7].value == "w4",
              "websug merge: typed text and duplicates (also of local rows) are skipped");
        m = suggest_merge_web({{SuggestKind::Bookmark, "YouTube", "https://www.youtube.com/"}}, {"youtube", "youtube music"}, "youtub");
        CHECK(m.size() == 2 && m[0].kind == SuggestKind::Bookmark && m[1].value == "youtube music", "websug merge: a web row equal to a local label is skipped");
        m = suggest_merge_web(local, {"a", "b", "c"}, "rust", 5);
        CHECK(m.size() == 5 && m[4].value == "a", "websug merge: max is respected");

        const std::string reply = home_web_suggest_reply_js("you\"tub", {"a</script>", "b"});
        CHECK(reply.find("</script>") == std::string::npos && reply.find("window.hyWebSug(\"you\\\"tub\",[") != std::string::npos,
              "websug: the start page answer is an escaped JS call");
        UserConfig hc;
        const std::string home_on = build_home_page_html(BookmarkManager(), hc);
        CHECK(home_on.find("const WEB_SUG=true;") != std::string::npos && home_on.find("post('websug:'") != std::string::npos &&
              home_on.find("window.hyWebSug=") != std::string::npos, "websug: the start page asks through the bridge");
        hc.tor_whole_browser = true;
        CHECK(build_home_page_html(BookmarkManager(), hc).find("const WEB_SUG=false;") != std::string::npos, "websug: the start page does not ask in Tor mode");
        hc.tor_whole_browser = false;
        hc.web_suggestions_enabled = false;
        CHECK(build_home_page_html(BookmarkManager(), hc).find("const WEB_SUG=false;") != std::string::npos, "websug: the start page does not ask when the setting is off");
    }

    // ==================== START PAGE SUGGESTION DROPDOWN ====================
    // Start page: suggestion dropdown and embedded data in the classic and beta layouts.
    {
        horeyeus::UserConfig sc;
        horeyeus::BookmarkManager sbm;
        horeyeus::PrivacyManager spm;
        spm.init_directories((tmp_root / "perow-test-suggest").string());
        spm.record_history("https://duckduckgo.com/?q=rust+async+book");
        spm.record_history("https://example.org/<script>alert(1)</script>");
        for (const char* layout : {"classic", "desk", "stage", "shelf", "board", "rail"}) {
            sc.beta.set(horeyeus::beta::kHome, layout);
            const std::string html = horeyeus::build_home_page_html(sbm, sc, &spm);
            CHECK(html.find("role=\"listbox\"") != std::string::npos && html.find("id=\"q-sugg\"") != std::string::npos &&
                      html.find("const SUGGEST_DATA=[") != std::string::npos && html.find("function suggest(") != std::string::npos &&
                      html.find("id=\"q\"") != std::string::npos && html.find("onsubmit=\"return goSearch();\"") != std::string::npos,
                  std::string("start page suggestion listbox + data on the ") + layout + " layout");
            CHECK(html.find("\"v\":\"rust async book\",\"t\":\"past\"") != std::string::npos, std::string("past search embedded on ") + layout);
            CHECK(html.find("example.org/<script>") == std::string::npos && html.find("\"t\":\"rec\"") != std::string::npos,
                  std::string("embedded suggestion data escaped, starters present on ") + layout);
        }
        const std::string empty_html = horeyeus::build_home_page_html(sbm, sc);
        CHECK(empty_html.find("const SUGGEST_DATA=[") != std::string::npos, "start page suggestion data exists without history");
    }

    // ==================== START PAGE DRIFTLINE PANEL ====================
    // Start page: Driftline button and panel in every home layout.
    {
        horeyeus::UserConfig hc;
        horeyeus::BookmarkManager hbm;
        for (const char* layout : {"classic", "desk", "stage", "shelf", "board", "rail"}) {
            hc.beta.set(horeyeus::beta::kHome, layout);
            const std::string html = horeyeus::build_home_page_html(hbm, hc);
            CHECK(html.find("Driftline chat") != std::string::npos && html.find("id=\"driftline\"") != std::string::npos &&
                      html.find("function openDriftline") != std::string::npos,
                  std::string("Driftline button and panel on the ") + layout + " start page");
        }
    }

    // ==================== GOUDP DIRECT CHAT LINKS ====================
    // goudp:// "#dm=<chat name>" links (direct chats from Driftline profiles).
    {
        const std::string base = "goudp://203.0.113.5:20001/" + std::string(43, 'A');
        CHECK(horeyeus::is_valid_goudp_url(base + "#dm=alice.b_1-x"), "goudp #dm link is valid");
        CHECK(horeyeus::goudp_dm(base + "#dm=alice") == "alice" && horeyeus::goudp_base(base + "#dm=alice") == base,
              "goudp #dm split");
        for (const std::string& bad : {base + "#dm=", base + "#dm=Alice", base + "#dm=a b", base + "#x=alice",
                                       base + "#dm=" + std::string(33, 'a'), base + "#dm=a'b"}) {
            CHECK(!horeyeus::is_valid_goudp_url(bad), "invalid goudp fragment rejected: " + bad);
        }
        CHECK(horeyeus::goudp_dm(base).empty() && horeyeus::goudp_base(base) == base, "goudp without #dm");
        horeyeus::UserConfig dcfg;
        CHECK(horeyeus::normalize_browser_input(base + "#dm=alice", dcfg) == base + "#dm=alice", "#dm link passes the address bar");
    }

    // ==================== MASCOT OUTLINE ====================
    {
        CHECK(horeyeus::art::svg("outline/mascot", false).find("\" stroke-linecap") != std::string::npos,
              "Mascot outline keeps its round line caps");
        CHECK(horeyeus::art::svg("mascot/saved", false).find("#b83b78") == std::string::npos,
              "Mascot artwork stays as drawn in the kit");
        for (const auto& [tk, tlabel] : horeyeus::UserConfig::all_themes()) {
            (void)tlabel;
            horeyeus::UserConfig oc;
            oc.set_theme_by_name(tk);
            const horeyeus::ThemePalette op = oc.palette();
            const std::string sheet = horeyeus::page_base_css(op);
            CHECK(sheet.find("html::before") != std::string::npos && sheet.find("data:image/svg+xml") != std::string::npos,
                  "Outline: the shared page sheet draws the mascot outline");
            const double alpha = horeyeus::outline_alpha(op);
            CHECK(alpha >= 0.10 - 1e-9 && alpha <= 0.28 + 1e-9, "Outline: alpha stays between 0.10 and 0.28");
            const std::string line = horeyeus::outline_detail::mix_hex(op.accent, op.bg, alpha);
            CHECK(horeyeus::outline_detail::contrast_ratio(op.muted, line) >= 4.5 || alpha <= 0.10 + 1e-9,
                  "Outline: muted text keeps 4.5:1 on the line colour, or the alpha is the floor");
        }
        horeyeus::UserConfig oc;
        oc.set_theme_by_name("obsidian");
        oc.home_art = "orbit";
        CHECK(horeyeus::build_home_page_html(horeyeus::BookmarkManager(), oc).find("html::before{content:none}") != std::string::npos,
              "Outline: a start page scene turns the outline off");
        oc.home_art.clear();
        CHECK(horeyeus::build_home_page_html(horeyeus::BookmarkManager(), oc).find("html::before{content:none}") == std::string::npos,
              "Outline: a start page without a scene keeps the outline");
        CHECK(horeyeus::build_notes_page_html(oc).find("html::before") == std::string::npos, "Outline: the Notes page has no outline");
    }

    // ==================== THEMES ====================
    // 2. All 9 High-Contrast Themes round-trip & cycle
    {
        horeyeus::UserConfig ucfg;
        CHECK(horeyeus::UserConfig::all_themes().size() == 9, "Should support 9 distinct high-contrast themes");
        for (const auto& [tk, tlabel] : horeyeus::UserConfig::all_themes()) {
            (void)tlabel;
            ucfg.set_theme_by_name(tk);
            CHECK(ucfg.theme_name() == tk, "Theme setter and getter should round-trip for " + tk);
            auto pal = ucfg.palette();
            CHECK(!pal.bg.empty() && !pal.fg.empty() && !pal.accent.empty(),
                  "Theme palette should be populated for " + tk);
        }
        ucfg.set_theme_by_name("obsidian");
        for (int i = 0; i < 9; ++i) ucfg.cycle_theme();
        CHECK(ucfg.theme_name() == "obsidian", "Cycling 9 times should wrap back to obsidian");
        // Inactive tabs stand out from the strip in every shipped theme and reskin, on both strip colours.
        auto check_tabs = [&](const horeyeus::ThemePalette& p, const std::string& name) -> int {  // 1 = a CHECK failed
            namespace tcol = horeyeus::tabcolors;
            for (const std::string& strip : {p.bar, p.panel}) {
                const tcol::TabColors t = tcol::tab_colors(p, strip);
                CHECK(tcol::contrast_ratio(t.fill, strip) >= 1.2 && tcol::contrast_ratio(t.line, strip) >= 3.0,
                      "Inactive tab fill and border stand out from the strip: " + name);
                CHECK(tcol::contrast_ratio(t.active, strip) >= 1.5 && t.active != t.fill && p.accent != t.line,
                      "Active tab differs from inactive tabs: " + name);
                CHECK(tcol::contrast_ratio(t.text, t.fill) >= 4.5 && tcol::contrast_ratio(t.accent_text, t.active) >= 4.5,
                      "Tab titles stay readable: " + name);
                for (const std::string& dot : {t.dot_iso, t.dot_tor, t.dot_split})
                    CHECK(tcol::contrast_ratio(dot, t.active) >= 3.0 && tcol::contrast_ratio(dot, t.fill) >= 3.0,
                          "Status dots are visible on active and inactive tabs: " + name);
            }
            return 0;
        };
        for (const auto& th : horeyeus::UserConfig::all_themes()) {
            horeyeus::UserConfig tc;
            tc.set_theme_by_name(th.first);
            if (check_tabs(tc.palette(), th.first) != 0) return 1;
        }
        for (const auto& preset : horeyeus::beta::presets()) {
            if (!*preset.theme_code) continue;
            horeyeus::UserConfig tc;
            CHECK(tc.import_shared_theme(preset.theme_code), std::string("Reskin colours import: ") + preset.id);
            if (check_tabs(tc.palette(), preset.id) != 0) return 1;
        }
        // Imported palette whose text colour equals the strip: the fallback still gives a visible border.
        CHECK(horeyeus::tabcolors::contrast_ratio(
                  horeyeus::tabcolors::step_to_contrast("#777777", "#777777", "#777777", 3.0), "#777777") >= 3.0,
              "Tab border contrast holds for odd imported palettes");
    }

    // ==================== PIRATE THEMES ====================
    // Pirate Night (dark) and Pirate Day (light): palette contrast limits and config round trip.
    {
        namespace tcol = horeyeus::tabcolors;
        for (const std::string& key : {std::string("pirate"), std::string("pirate-day")}) {
            horeyeus::UserConfig pc;
            pc.set_theme_by_name(key);
            CHECK(pc.theme_name() == key, "Pirate theme setter and getter should round-trip for " + key);
            const horeyeus::ThemePalette pal = pc.palette();
            CHECK(pal.is_light == (key == "pirate-day"), "Pirate palette light flag matches its mode: " + key);
            for (const std::string* field : {&pal.bg, &pal.bar, &pal.panel, &pal.card, &pal.fg, &pal.muted,
                                             &pal.border, &pal.strong, &pal.accent, &pal.accent_fg, &pal.ok,
                                             &pal.info, &pal.danger, &pal.tor, &pal.on_ok, &pal.on_danger})
                CHECK(!field->empty(), "Pirate palette has every field set: " + key);
            for (const std::string& bg : {pal.bg, pal.bar, pal.panel, pal.card}) {
                for (const std::string& fg : {pal.fg, pal.muted, pal.accent, pal.strong, pal.ok, pal.info, pal.danger})
                    CHECK(tcol::contrast_ratio(fg, bg) >= 4.5, "Pirate text colour reads on the surface: " + key);
            }
            CHECK(tcol::contrast_ratio(pal.accent_fg, pal.accent) >= 4.5, "Pirate accent text reads on accent: " + key);
            CHECK(tcol::contrast_ratio(pal.on_ok, pal.ok) >= 4.5, "Pirate text reads on ok: " + key);
            CHECK(tcol::contrast_ratio(pal.on_danger, pal.danger) >= 4.5, "Pirate text reads on danger: " + key);
            CHECK(tcol::contrast_ratio(pal.tor, pal.card) >= 3.0, "Pirate Tor colour is visible on card: " + key);
            horeyeus::UserConfig restored;
            restored.import_config_text(pc.export_config_text());
            CHECK(restored.theme_name() == key, "Pirate theme survives the config round trip: " + key);
        }
    }

    // ==================== PRIVACY MANAGER ====================
    // 3. Isolated PrivacyManager (uses /tmp/perow-session-* & auto-deletes cache on close)
    std::string tmp_saved = (tmp_root / "perow-test-saved").string();
    fs::remove_all(tmp_saved, ec);
    {
        horeyeus::PrivacyManager pm;
        pm.init_directories(tmp_saved);
        CHECK(pm.session_dir().find("perow-session-") != std::string::npos,
              "PrivacyManager should use isolated perow session dir");
        std::string cdir = pm.cache_dir();
        { std::ofstream f(fs::path(cdir) / "c.bin"); f << "x"; }
        // Website icons: the open database survives a cache purge, private tabs get a path that does not exist.
        fs::create_directories(pm.favicon_dir());
        pm.purge_cache_now();
        CHECK(!fs::exists(fs::path(cdir) / "c.bin") && fs::exists(pm.favicon_dir()), "Cache purge keeps only the icon database");
        CHECK(pm.private_favicon_dir() != pm.favicon_dir() && !fs::exists(pm.private_favicon_dir()),
              "Isolated and Tor tabs get no icon folder");
        CHECK(pm.favicon_dir().rfind(cdir, 0) == 0, "The icon database is deleted with the session cache");

        CHECK(horeyeus::PrivacyManager::is_tracker_domain("doubleclick.net"), "Should flag doubleclick.net as tracker");
        CHECK(horeyeus::PrivacyManager::is_tracker_domain("analytics.example.org"), "Should flag analytics.* subdomain");
        CHECK(!horeyeus::PrivacyManager::is_tracker_domain("en.wikipedia.org"), "Should not flag wikipedia.org as tracker");
        CHECK(horeyeus::PrivacyManager::is_tracker_cookie("example.com", "_ga"), "Should flag _ga cookie as tracker");
        CHECK(!horeyeus::PrivacyManager::is_tracker_cookie("example.com", "session_id"), "Should keep normal session_id cookie");

        pm.observe_third_party_hosts({"doubleclick.net", "en.wikipedia.org", "hotjar.com"});
        CHECK(pm.observed_trackers().size() == 2, "Should record only tracker hosts");

        bool saved_called = false;
        pm.save_all_browsing_data({"https://example.org", "https://en.wikipedia.org"},
                                  [&](const std::string& st) { saved_called = !st.empty(); });
        CHECK(saved_called && fs::exists(fs::path(tmp_saved) / "tabs.txt"), "Save should persist open tabs");

        pm.shutdown_and_delete_cache();
        CHECK(!fs::exists(cdir), "Shutdown must auto-delete cache");
    }
    // Verify saved tabs restore on next launch, while cache stays empty
    {
        horeyeus::PrivacyManager pm2;
        pm2.init_directories(tmp_saved);
        CHECK(pm2.restored_tabs().size() == 2, "Saved tabs should restore on next launch");
        pm2.shutdown_and_delete_cache();
    }
    fs::remove_all(tmp_saved, ec);

    // ==================== BOOKMARKS ====================
    // 4. Clean Bookmarks (zero AI claim fields)
    std::string tmp_bm = (tmp_root / "perow-test-bm").string();
    fs::remove_all(tmp_bm, ec);
    {
        horeyeus::BookmarkManager bm;
        bm.init(tmp_bm);
        CHECK(bm.add_or_update_page("https://duckduckgo.com", "DuckDuckGo"), "Should add bookmark");
        CHECK(bm.is_bookmarked("https://duckduckgo.com"), "Should report page bookmarked");
        CHECK(bm.export_all_text().find("PEROW") != std::string::npos, "Export should include PEROW header");

        horeyeus::BookmarkManager bm2;
        bm2.init(tmp_bm);
        CHECK(bm2.page_bookmarks().size() == 1 && bm2.is_bookmarked("https://duckduckgo.com"),
              "Bookmarks should persist across restarts");
        CHECK(bm2.remove_page("https://duckduckgo.com") && !bm2.is_bookmarked("https://duckduckgo.com"),
              "Should remove bookmark cleanly");
    }
    fs::remove_all(tmp_bm, ec);

    // ==================== BUILT-IN HOME AND BOOKMARKS PAGES ====================
    // 5. Built-in Home & Bookmarks HTML verify zero AI / Clearview Atlas / Deception Test Lab UI
    {
        horeyeus::BookmarkManager bm;
        std::string tmp_bm_html = (tmp_root / "perow-test-bm-html").string();
        bm.init(tmp_bm_html);
        horeyeus::UserConfig cfg;
        std::string home = horeyeus::build_home_page_html(bm, cfg);
        std::string bms = horeyeus::build_bookmarks_page_html(bm, cfg);
        CHECK(home.find("PEROW") != std::string::npos, "Home page should display PEROW");
        CHECK(home.find("by roman a. s. arco") != std::string::npos, "Home page should preserve author arch mark");
        CHECK(home.find("Clearview Atlas") == std::string::npos &&
              home.find("perow://test/") == std::string::npos &&
              home.find("perow://atlas/") == std::string::npos &&
              home.find("ASK AI") == std::string::npos,
              "Home page must contain zero AI, Clearview Atlas, or Test Lab links");
        CHECK(bms.find("Saved bookmarks") != std::string::npos &&
              bms.find("DECEPTION") == std::string::npos,
              "Bookmarks page must contain zero deception claim UI");
        bm.add_or_update_page("https://example.org/?q=one&x=two", "<img src=x onerror=alert(1)>");
        bm.add_or_update_page("javascript:alert(1)", "Unsafe imported URL");
        home = horeyeus::build_home_page_html(bm, cfg);
        bms = horeyeus::build_bookmarks_page_html(bm, cfg);
        CHECK(home.find("<img src=x onerror=") == std::string::npos &&
              home.find("&lt;img src=x onerror=alert(1)&gt;") != std::string::npos,
              "Workspace bookmark titles must render as escaped text");
        CHECK(home.find("href=\"javascript:") == std::string::npos && bms.find("href=\"javascript:") == std::string::npos,
              "Workspace and library must never render executable bookmark links");
        CHECK(home.find("perow://notes/") != std::string::npos && home.find("class=\"tile\"") != std::string::npos &&
              bms.find("id=\"library-sort\"") != std::string::npos,
              "Workspace must expose notes, top-site tiles and library filtering/sorting controls");
        // Redesigned start page: greeting, search pill with engine badge, two collapsible cards, no extension dock.
        CHECK((home.find("Good morning") != std::string::npos || home.find("Good afternoon") != std::string::npos ||
               home.find("Good evening") != std::string::npos) &&
                  home.find("class=\"searchpill\"") != std::string::npos && home.find("id=\"eng-badge\"") != std::string::npos &&
                  home.find("<details class=\"card\" open><summary>Workspace tools</summary>") != std::string::npos &&
                  home.find("<details class=\"card\" open><summary>Driftline</summary>") != std::string::npos,
              "Start page has a greeting, search pill with engine badge, and the two collapsible cards");
        CHECK(home.find("aria-label=\"Extensions\"") == std::string::npos && home.find("dock-list") == std::string::npos &&
                  home.find("text-transform:uppercase") == std::string::npos && home.find("var(--accent)") != std::string::npos,
              "Start page has no extensions dock, no all-caps text, and uses palette variables");
        {
            horeyeus::BookmarkManager many;
            many.init((tmp_root / "perow-test-tiles").string());
            for (int i = 0; i < 12; ++i) many.add_or_update_page("https://site" + std::to_string(i) + ".example.org/", "Site " + std::to_string(i));
            const std::string tiles_html = horeyeus::build_home_page_html(many, cfg);
            size_t tiles = 0, at = 0;
            while ((at = tiles_html.find("class=\"tile\"", at)) != std::string::npos) { ++tiles; ++at; }
            CHECK(tiles == 8, "Start page shows at most 8 top-site tiles");
            CHECK(horeyeus::build_home_page_html(horeyeus::BookmarkManager(), cfg).find("aria-label=\"Top sites\"") == std::string::npos,
                  "Start page hides the tile row when there is no bookmark or history data");
            fs::remove_all(tmp_root / "perow-test-tiles", ec);
        }
        fs::remove_all(tmp_bm_html, ec);
    }

    // ==================== CONFIG EXPORT/IMPORT AND EXTENSIONS ====================
    // 6. Config Export/Import + Allow Popups + Extensions Manager (Auto-Import, Site Matching & Live Script Bridge)
    {
        horeyeus::UserConfig c1;
        c1.set_theme_by_name("cyberpunk");
        c1.allow_popups = false;
        c1.homepage = "https://example.org";
        std::string exported = c1.export_config_text();
        CHECK(exported.find("allow_popups=0") != std::string::npos, "Config export should serialize allow_popups");
        CHECK(exported.find("theme=cyberpunk") != std::string::npos, "Config export should serialize theme");
        horeyeus::UserConfig c2;
        c2.import_config_text(exported);
        CHECK(c2.theme_name() == "cyberpunk" && !c2.allow_popups && c2.homepage == "https://example.org",
              "Config import should restore exported toggles and options");

        std::string tmp_ext_dir = (tmp_root / "perow-test-exts").string();
        fs::remove_all(tmp_ext_dir, ec);
        {
            horeyeus::ExtensionsManager em;
            em.init(tmp_ext_dir);
            horeyeus::HoreyeusExtension e1;
            e1.name = "Wiki Booster";
            e1.description = "Enhances Wikipedia articles live";
            e1.global = false;
            e1.site_pattern = "wikipedia.org";
            e1.js_code = "console.log('wiki live');";
            e1.css_code = "p { line-height: 1.7; }";
            auto saved = em.install_or_update(e1);
            CHECK(saved.id == "wiki-booster", "Extension ID should sanitize cleanly");
            CHECK(horeyeus::ExtensionsManager::matches_url(saved, "https://en.wikipedia.org/wiki/Test"),
                  "Site-scoped extension should match subdomain");
            CHECK(!horeyeus::ExtensionsManager::matches_url(saved, "https://example.com/"),
                  "Site-scoped extension should not match unrelated host");
            CHECK(!horeyeus::ExtensionsManager::matches_url(saved, "perow://settings/"),
                  "Extension must never inject into internal perow:// pages");

            horeyeus::HoreyeusExtension e2;
            e2.name = "Global Dimmer";
            e2.global = true;
            e2.js_code = "window.__dim=1;";
            auto s2 = em.install_or_update(e2);
            CHECK(horeyeus::ExtensionsManager::matches_url(s2, "https://any-site.org/page"),
                  "Global extension should match any external website");

            // Verify auto-import on next session
            horeyeus::ExtensionsManager em2;
            em2.init(tmp_ext_dir);
            CHECK(em2.all().size() == 2, "Extensions must auto-import on next browser session");
            CHECK(em2.build_all_active_script().find("wiki live") != std::string::npos,
                  "Active extension script bundle should include live JS code");

            // Verify JSON bridge parser + Settings HTML
            auto parsed = horeyeus::ExtensionsManager::parse_json_payload(
                R"({"id":"test-id","name":"Bridge Ext","description":"From Store","site_pattern":"example.org","global":false,"js_code":"alert(\"hi\")\n"})");
            CHECK(parsed.id == "test-id" && !parsed.global && parsed.site_pattern == "example.org",
                  "JSON bridge parser should parse store extension payloads");

            std::string settings_html = horeyeus::build_settings_page_html(c2, em2, "extensions");
            // A switch is "on" when its input tag (data-post="KEY") carries the checked attribute.
            auto switch_on = [](const std::string& html, const std::string& key) {
                const auto at = html.find("data-post=\"" + key + "\"");
                if (at == std::string::npos) return false;
                const auto end = html.find('>', at);
                return html.substr(at, end - at).find(" checked") != std::string::npos;
            };
            auto has_switch = [](const std::string& html, const std::string& key) {
                return html.find("data-post=\"" + key + "\"") != std::string::npos;
            };
            CHECK(settings_html.find("Export config (.ini)") != std::string::npos &&
                  settings_html.find("Wiki Booster") != std::string::npos &&
                  settings_html.find("THEMES (7)") == std::string::npos &&
                  settings_html.find("text-transform:uppercase") == std::string::npos &&
                  has_switch(settings_html, "cfg_vim_mode") && !switch_on(settings_html, "cfg_vim_mode") &&
                  settings_html.find("cfg_store_url:") != std::string::npos &&
                  settings_html.find("cfg_forum_url:") != std::string::npos,
                  "Settings page should include config export, relocated themes, opt-in Vim mode (OFF default), store/forum URLs, and installed extensions");
            CHECK(!horeyeus::UserConfig().vim_mode_enabled, "Vim ':' mode must be disabled by default");

            std::string notes_html = horeyeus::build_notes_page_html(c2);
            CHECK(notes_html.find("horeyeus-sparse-notes-v1") != std::string::npos &&
                  notes_html.find("Corkboard") != std::string::npos &&
                  notes_html.find("Match the theme (default)") != std::string::npos &&
                  notes_html.find("Save as web page (.html)") != std::string::npos &&
                  notes_html.find("Search this board") != std::string::npos &&
                  notes_html.find("Connect items") != std::string::npos,
                  "Notes page should include the sparse board format, backgrounds, item search, connections and HTML export");

            auto tmp_dl = tmp_root / "perow-notes-dl";
            fs::remove_all(tmp_dl, ec);
            std::string saved_note = horeyeus::handle_notes_save_file_message("utf8:case-board.html\n<!doctype html><html>ok</html>", tmp_dl);
            CHECK(!saved_note.empty() && fs::exists(saved_note, ec), "Native notes_save bridge should write downloadable HTML note page");
            std::string saved_png = horeyeus::handle_notes_save_file_message("base64:board.png\nSGVsbG8=", tmp_dl);
            CHECK(!saved_png.empty() && fs::exists(saved_png, ec), "Native notes_save bridge should decode and write base64 snapshots");
            auto tmp_store_file = tmp_dl / "notes_boards.json";
            CHECK(horeyeus::save_notes_store_json("{\"activeBoardId\":\"b1\",\"boards\":[]}", tmp_store_file) &&
                  horeyeus::load_notes_store_json(tmp_store_file).find("\"b1\"") != std::string::npos,
                  "Native notes_sync bridge should persist sparse boards across sessions");
            fs::remove_all(tmp_dl, ec);

            // Fullscreen video (OFF by default), smooth media playback & auto-update config + UI + boot script
            horeyeus::UserConfig def_media_cfg;
            CHECK(!def_media_cfg.auto_fullscreen_videos && def_media_cfg.smooth_media_playback &&
                      def_media_cfg.auto_update_enabled,
                  "Auto full-screen videos must be OFF by default while smooth media & auto-update default ON");
            std::string gen_default_settings = horeyeus::build_settings_page_html(def_media_cfg, em2, "general");
            CHECK(has_switch(gen_default_settings, "cfg_autofs") && !switch_on(gen_default_settings, "cfg_autofs") &&
                      switch_on(gen_default_settings, "cfg_smooth_media") &&
                      switch_on(gen_default_settings, "cfg_auto_update") &&
                      gen_default_settings.find("check_updates") != std::string::npos &&
                      has_switch(gen_default_settings, "cfg_vim_mode") && !switch_on(gen_default_settings, "cfg_vim_mode") &&
                      gen_default_settings.find("Vim-style command prompt") != std::string::npos,
                  "Settings page must render default-off auto-fs and Vim prompt, default-on smooth media and auto-update");
            def_media_cfg.auto_fullscreen_videos = true;
            def_media_cfg.smooth_media_playback = false;
            def_media_cfg.auto_update_enabled = false;
            std::string media_ini = def_media_cfg.export_config_text();
            CHECK(media_ini.find("auto_fullscreen_videos=1") != std::string::npos &&
                      media_ini.find("smooth_media_playback=0") != std::string::npos &&
                      media_ini.find("auto_update_enabled=0") != std::string::npos,
                  "Config export must serialize auto_fullscreen_videos, smooth_media_playback, and auto_update_enabled");
            horeyeus::UserConfig reimported_media_cfg;
            reimported_media_cfg.import_config_text(media_ini);
            CHECK(reimported_media_cfg.auto_fullscreen_videos &&
                      !reimported_media_cfg.smooth_media_playback &&
                      !reimported_media_cfg.auto_update_enabled,
                  "Config import must round-trip toggled media and auto-update flags");
            std::string gen_settings = horeyeus::build_settings_page_html(reimported_media_cfg, em2, "general");
            CHECK(switch_on(gen_settings, "cfg_autofs") && !switch_on(gen_settings, "cfg_smooth_media") &&
                  !switch_on(gen_settings, "cfg_auto_update"),
                  "Settings page must render interactive toggles for auto full-screen videos, smooth media, and auto-update");
            std::string boot_js(horeyeus::kBootUserScript);
            CHECK(boot_js.find("horeyeus-media-style") != std::string::npos &&
                  boot_js.find("horeyeus-smooth-video") != std::string::npos &&
                  boot_js.find("media_fs:enter") != std::string::npos &&
                  boot_js.find("media_fs:exit") != std::string::npos &&
                  boot_js.find("__horeyeusExitMediaFs") != std::string::npos &&
                  boot_js.find("installTheme") != std::string::npos,
                  "Boot user script must include smooth video acceleration, fullscreen, and theme-install bridge handlers");

            // Shareable themes: PTHEME1 share codes, .ptheme export/import, hex sanitization, and config persistence
            horeyeus::UserConfig tcfg;
            tcfg.set_theme_by_name("cyberpunk");
            std::string preset_code = tcfg.export_theme_share_code();
            CHECK(preset_code.rfind("PTHEME1:Sunset%20Pop|", 0) == 0, "Preset theme should export compact PTHEME1 share code");
            horeyeus::UserConfig imported_theme;
            CHECK(imported_theme.import_shared_theme("PTHEME1:Solar%20Gold|10141C|181E2A|FFFFFF|FFD400|00E5A8|FF4D4D|334155"),
                  "7-color PTHEME1 share code should import cleanly");
            CHECK(imported_theme.theme_name() == "custom" && imported_theme.custom_theme_label == "Solar Gold" &&
                  imported_theme.palette().bg == "#10141C" && imported_theme.palette().accent == "#FFD400",
                  "Imported shared theme should activate custom palette");
            CHECK(horeyeus::UserConfig::sanitize_hex_color("red;}</style><script>", "#090B10") == "#090B10",
                  "Hostile theme color strings must be rejected to prevent CSS/HTML injection");
            // 2.4 palette tokens: old 15-field PTHEME1 codes still import and derive tor/on_ok/on_danger;
            // new codes carry them and round-trip.
            horeyeus::UserConfig old15;
            CHECK(old15.import_shared_theme("PTHEME1:Old|090B10|11141C|0D1017|131722|FFFFFF|B6BFCC|353E52|FFFFFF|FFD400|000000|00E5A8|00D4FF|FF4D4D|0") &&
                      old15.palette().tor == "#A855F7" && old15.palette().on_ok == "#0E0E14" && old15.palette().on_danger == "#FFFFFF",
                  "15-field PTHEME1 (2.3.x) must import and derive the new tokens");
            horeyeus::UserConfig tokcfg;
            tokcfg.set_theme_by_name("obsidian");
            CHECK(tokcfg.palette().tor == "#A855F7" && !tokcfg.palette().on_ok.empty() && !tokcfg.palette().on_danger.empty(),
                  "Every preset palette carries tor/on_ok/on_danger");
            horeyeus::UserConfig lightcfg; lightcfg.set_theme_by_name("light");
            CHECK(lightcfg.palette().on_ok == "#0E0E14", "Light theme: text on ok picks the higher-contrast colour (>=4.5:1)");
            CHECK(horeyeus::page_base_css(lightcfg.palette()).find("font:400 14px/1.5") != std::string::npos, "Built-in pages use the 14px body token");
            CHECK(horeyeus::build_tor_blocked_page_html(lightcfg).find("--bg:") != std::string::npos, "Tor blocked page uses the palette tokens");
            CHECK(horeyeus::build_market_page_html(lightcfg).find("class=\"segmented\" role=\"group\" aria-label=\"Category\"") != std::string::npos,
                  "Market category switch uses the shared segmented control");
            std::string new_code = tokcfg.export_theme_share_code();
            CHECK(std::count(new_code.begin(), new_code.end(), '|') == 17, "New PTHEME1 share code appends the 3 optional tokens");
            horeyeus::UserConfig new_imp;
            CHECK(new_imp.import_shared_theme(new_code.substr(0, new_code.find('|', new_code.find('|') + 1)) + new_code.substr(new_code.find('|', new_code.find('|') + 1))) &&
                      new_imp.palette().bg == tokcfg.palette().bg && new_imp.palette().tor == tokcfg.palette().tor,
                  "New PTHEME1 share code round-trips with tokens");
            std::string ptheme_txt = imported_theme.export_ptheme_text();
            horeyeus::UserConfig from_ptheme;
            CHECK(from_ptheme.import_shared_theme(ptheme_txt) && from_ptheme.custom_theme_label == "Solar Gold",
                  ".ptheme file text should round-trip cleanly");
            horeyeus::UserConfig roundtrip_cfg;
            roundtrip_cfg.import_config_text(imported_theme.export_config_text());
            CHECK(roundtrip_cfg.has_custom_theme && roundtrip_cfg.theme_name() == "custom" &&
                  roundtrip_cfg.palette().bg == "#10141C",
                  "Config INI export/import should preserve active custom shared theme");
            std::string themes_html = horeyeus::build_settings_page_html(roundtrip_cfg, em2, "themes");
            CHECK(themes_html.find("Copy share code") != std::string::npos &&
                  themes_html.find("Export .ptheme file") != std::string::npos &&
                  themes_html.find("Custom theme studio") != std::string::npos,
                  "Settings Themes tab should render share code copy, .ptheme export/import, and Custom Theme Studio");
        }
        fs::remove_all(tmp_ext_dir, ec);
    }
    return 0;
}
