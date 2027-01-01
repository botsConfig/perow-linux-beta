// Tests of item n2_03b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/feeds_page.hpp"
#include "../src/page_actions.hpp"
#include "../src/page_messages.hpp"
#include <thread>

static std::string n2_03b_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static horeyeus::feeds::Parsed n2_03b_parsed(const std::string& title, int first, int count, int64_t time = 1000) {
    horeyeus::feeds::Parsed p;
    p.ok = true;
    p.title = title;
    for (int i = first; i < first + count; ++i) {
        const std::string n = std::to_string(i);
        p.entries.push_back({"id" + n, "Entry " + n, "https://example.org/" + n, "Text " + n, time + i, false});
    }
    return p;
}

static size_t n2_03b_unread(const std::string& root, const std::string& url) {
    size_t n = 0;
    for (const auto& s : horeyeus::feeds::saved_entries(root, url))
        if (!s.entry.read) ++n;
    return n;
}

static int n2_03b_store() {
    namespace f = horeyeus::feeds;
    const std::string root = (test_tmp_path("n2-03b") / "store").string();
    const std::string a = "https://example.org/a.xml", b = "http://127.0.0.1:8765/b.xml";
    CHECK(f::feeds(root).empty() && f::readable(root), "n2-03b: no file is an empty list");
    CHECK(f::add(root, "ftp://example.org/a", "") == "Enter an address that starts with https:// or http://." &&
              f::add(root, "https://", "") != "" && f::add(root, "https://a b/", "") != "" && f::add(root, "javascript:alert(1)", "") != "",
          "n2-03b: only http and https addresses are added");
    CHECK(f::add(root, a, "First\tfeed\n") == "" && f::add(root, b, "") == "", "n2-03b: two feeds are added, a local address too");
    CHECK(f::add(root, a, "again") == "You already have this feed.", "n2-03b: a feed is added once");
    CHECK(f::feeds(root).size() == 2 && f::feeds(root)[0].title == "First feed", "n2-03b: a title is one line");

    f::store(root, a, n2_03b_parsed("Alpha", 0, 3), "", 5000);
    CHECK(f::feeds(root)[0].title == "Alpha" && f::feeds(root)[0].tried == 5000 && f::saved_entries(root, a).size() == 3,
          "n2-03b: a load stores title, time and entries");
    CHECK(f::saved_entries(root, a)[0].entry.id == "id2", "n2-03b: the newest entry comes first");
    f::mark_read(root, a, "id1");
    f::store(root, a, n2_03b_parsed("Alpha", 1, 3), "", 5001);
    CHECK(f::saved_entries(root, a).size() == 4 && n2_03b_unread(root, a) == 3, "n2-03b merge: read marks stay, old entries stay");
    f::store(root, a, f::Parsed{}, "Not reachable", 6000);
    CHECK(f::saved_entries(root, a).size() == 4 && f::feeds(root)[0].error == "Not reachable" && f::feeds(root)[0].tried == 6000 &&
              f::feeds(root)[0].title == "Alpha",
          "n2-03b: a failed load keeps the entries and stores the reason and the time");
    f::store(root, a, f::Parsed{}, "", 6001);
    CHECK(f::feeds(root)[0].error == "This is not a feed", "n2-03b: an answer that is no feed has a reason");

    f::store(root, b, n2_03b_parsed("Beta", 0, 150), "", 7000);
    f::mark_read(root, b, "id149");
    f::store(root, b, n2_03b_parsed("Beta", 150, 100), "", 7001);
    const auto kept = f::saved_entries(root, b);
    CHECK(kept.size() == 200 && kept.front().entry.id == "id249" && kept.back().entry.id == "id50", "n2-03b: 200 entries are kept, the newest");
    CHECK(n2_03b_unread(root, b) == 199, "n2-03b: the read mark survives the cut");
    f::mark_read(root, b, "");
    CHECK(n2_03b_unread(root, b) == 0 && n2_03b_unread(root, a) == 3, "n2-03b: an empty id marks one feed");
    f::mark_read(root, "", "");
    CHECK(n2_03b_unread(root, a) == 0, "n2-03b: an empty address marks all feeds");

    f::Parsed bad = n2_03b_parsed("", 500, 1);
    bad.entries[0].link = "javascript:alert(1)";
    bad.entries[0].text.clear();
    for (int i = 0; i < 1000; ++i) bad.entries[0].text += "\xC3\xA9\t";
    f::store(root, a, bad, "", 8000);
    for (const auto& s : f::saved_entries(root, a))
        if (s.entry.id == "id500")
            CHECK(s.entry.link.empty() && horeyeus::passkeys::utf8_length(s.entry.text) <= 300 && s.entry.text.find('\t') == std::string::npos,
                  "n2-03b: other links are dropped, the text is one line of 300 characters");
    CHECK(f::feeds(root)[0].title == "Alpha" && f::saved_entries(root, a).size() == 5, "n2-03b: an empty title keeps the old one");

    // Damaged lines.
    const fs::path dir = fs::path(root) / "feeds";
    { std::ofstream o(dir / "list.tsv", std::ios::app); o << "damaged line\n"; }
    { std::ofstream o(f::store_detail::entries_file(root, a), std::ios::app); o << "broken\tx\n\n"; }
    CHECK(f::feeds(root).size() == 2 && f::saved_entries(root, a).size() == 5, "n2-03b: a damaged line is skipped");
    CHECK(f::remove(root, b) == "" && f::feeds(root).size() == 1 && !fs::exists(f::store_detail::entries_file(root, b)) &&
              n2_03b_file(dir / "list.tsv").find("damaged line\n") != std::string::npos,
          "n2-03b: removing a feed deletes its entries and keeps the other lines");
    f::store(root, b, n2_03b_parsed("Beta", 0, 2), "", 9000);
    CHECK(f::feeds(root).size() == 1 && !fs::exists(f::store_detail::entries_file(root, b)), "n2-03b: a late load does not bring a removed feed back");

    // A list that cannot be read is never written over.
    const std::string locked = (test_tmp_path("n2-03b") / "unreadable").string();
    fs::create_directories(fs::path(locked) / "feeds" / "list.tsv" / "x");
    CHECK(!f::readable(locked) && f::add(locked, a, "") == "Your feeds could not be read." && f::remove(locked, a) != "" &&
              fs::exists(fs::path(locked) / "feeds" / "list.tsv" / "x"),
          "n2-03b: an unreadable list stays as it is");

    const std::string full = (test_tmp_path("n2-03b") / "full").string();
    for (int i = 0; i < 100; ++i) f::add(full, "https://example.org/" + std::to_string(i), "");
    CHECK(f::feeds(full).size() == 100 && f::add(full, a, "") == "You have 100 feeds. Remove one to add another.", "n2-03b: 100 feeds at most");
    return 0;
}

// Two windows: every one reads the files again under the folder lock.
static int n2_03b_two_writers() {
    namespace f = horeyeus::feeds;
    const std::string root = (test_tmp_path("n2-03b") / "two").string();
    const std::string a = "https://example.org/a.xml";
    f::add(root, a, "A");
    f::store(root, a, n2_03b_parsed("A", 0, 40), "", 1);
    std::thread one([&] {
        for (int i = 0; i < 20; ++i) {
            f::add(root, "https://one.example/" + std::to_string(i), "");
            f::mark_read(root, a, "id" + std::to_string(i));
        }
    });
    std::thread two([&] {
        for (int i = 0; i < 20; ++i) {
            f::add(root, "https://two.example/" + std::to_string(i), "");
            f::store(root, a, n2_03b_parsed("A", 0, 40), "", 2 + i);
        }
    });
    one.join();
    two.join();
    CHECK(f::feeds(root).size() == 41, "n2-03b two writers: no feed is lost");
    CHECK(n2_03b_unread(root, a) == 20, "n2-03b two writers: no read mark is lost");
    return 0;
}

static int n2_03b_page() {
    namespace f = horeyeus::feeds;
    const auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };
    horeyeus::UserConfig cfg;
    const std::string root = (test_tmp_path("n2-03b") / "page").string();
    const std::string none = f::page_html(cfg, "perow://feeds/", root, 10000);
    CHECK(has(none, "No feeds yet") && has(none, "Website or feed address") && !has(none, "id=\"fd-refresh\"") &&
              !has(none, "id=\"fd-list\"") && !has(none, "id=\"fd-yours\"") && !has(none, "class=\"fd-filter\""),
          "n2-03b page: no feeds");

    const std::string quoted = "https://www.example.org/a.xml?x=1&y=2";
    f::add(root, quoted, "");
    f::Parsed p = n2_03b_parsed("<img src=x onerror=alert(1)> \"feed\"", 0, 2, 9000);
    p.entries[0].title = "<b>bold</b> & <script>alert(2)</script>";
    p.entries[0].text = "</span><iframe>";
    p.entries[0].id = "\"><u>";
    f::store(root, quoted, p, "", 10000);
    std::string page = f::page_html(cfg, "perow://feeds/", root, 10000);
    CHECK(has(page, "&lt;b&gt;bold&lt;/b&gt; &amp; &lt;script&gt;") && !has(page, "<b>bold") && !has(page, "<script>alert") &&
              !has(page, "<iframe>") && !has(page, "<img src=x") && !has(page, "\"><u>"),
          "n2-03b page: titles, texts and ids are escaped");
    CHECK(has(page, "data-feed=\"https://www.example.org/a.xml?x=1&amp;y=2\"") && has(page, ">example.org</span>"),
          "n2-03b page: the address is escaped, the website is named without www");
    CHECK(has(page, "fd-unread") && has(page, ">New</span>") && has(page, "id=\"fd-refresh\"") && has(page, "Your feeds (1)") &&
              has(page, "Remove this feed and its articles from the list?") && has(page, "data-due=\"0\""),
          "n2-03b page: unread entries, buttons and the list of feeds");
    f::mark_read(root, "", "");
    page = f::page_html(cfg, "perow://feeds/", root, 10000 + 1800);
    CHECK(!has(page, ">New</span>") && has(page, "id=\"fd-readall\" disabled") && has(page, "data-due=\"1\""),
          "n2-03b page: nothing unread, and older than 30 minutes is due");

    f::store(root, quoted, f::Parsed{}, "Not reachable", 20000);
    page = f::page_html(cfg, "perow://feeds/", root, 20000);
    CHECK(has(page, "1 feed could not be loaded.") && has(page, "fd-reason\">Not reachable<") && has(page, "&lt;b&gt;bold"),
          "n2-03b page: a failed feed says why and keeps its entries");
    f::store(root, quoted, f::Parsed{}, "Tor is not ready. Nothing was loaded.", 20001);
    page = f::page_html(cfg, "perow://feeds/", root, 20001);
    CHECK(has(page, "role=\"status\">Tor is not ready. Nothing was loaded.</p>") && !has(page, "could not be loaded"),
          "n2-03b page: Tor not ready is said in the status line");

    page = f::page_html(cfg, "perow://feeds/?add=" + std::string("https%3A%2F%2Fx.example%2F%22%3E%3Cb%3E"), root, 20001);
    CHECK(has(page, "data-add=\"https://x.example/&quot;&gt;&lt;b&gt;\"") && has(page, "data-result=\"0\"") && f::feeds(root).size() == 1,
          "n2-03b page: ?add= fills the field and stores nothing");
    page = f::page_html(cfg, f::result_address("https://x.example/", "This is not a feed."), root, 20001);
    CHECK(has(page, "role=\"alert\">This is not a feed.</p>") && has(page, "data-result=\"1\""), "n2-03b page: why an address was not added");
    page = f::page_html(cfg, "perow://feeds/?error=%3Cb%3EYour+account+is+locked", root, 20001);
    CHECK(has(page, "role=\"alert\" hidden></p>") && !has(page, "locked"), "n2-03b page: only the known sentences come from an address");
    page = f::page_html(cfg, f::result_address("https://x.example/", "", {{"https://x.example/one?a=1&b=2", "One <i>"}, {"https://x.example/two", ""},
                                                                         {"javascript:alert(1)", "bad"}}), root, 20001);
    CHECK(has(page, "This website has 2 feeds. Choose one.") && has(page, "data-url=\"https://x.example/one?a=1&amp;b=2\"") &&
              has(page, "aria-label=\"Add feed One &lt;i&gt;\"") && has(page, "Add feed https://x.example/two") && !has(page, "javascript:alert"),
          "n2-03b page: the feeds of a website to choose from");

    CHECK(f::is_request("perow://feeds") && f::is_request("perow://FEEDS/?add=x") && !f::is_request("perow://feedsx/"),
          "n2-03b: the address of the page");
    CHECK(has(horeyeus::build_load_error_page_html(cfg, "perow://feeds/", ""), "<h1>Feeds</h1>"), "n2-03b: the page is served");
    return 0;
}

static int n2_03b_wiring() {
#if defined(__linux__) || defined(_WIN32)  // the macOS build has no feeds page
    bool listed = false;
    for (const auto& p : horeyeus::internal_pages()) listed = listed || std::string(p.host) == "feeds";
    CHECK(listed, "n2-03b: the page is in internal_pages");
#endif
    for (const char* name : {"feed-add:", "feed-remove:", "feed-read:", "feed-read-all:", "feeds-refresh:"})
        CHECK(horeyeus::page_messages::find(name) != nullptr, std::string("n2-03b: listed message ") + name);
    std::vector<std::string> live;
    for (const std::string& p : horeyeus::page_actions::live_page_messages())
        if (p.rfind("feed", 0) == 0) live.push_back(p);
    CHECK(live == std::vector<std::string>{"feed-read:"}, "n2-03b: only feed-read: keeps the real bridge");
    return 0;
}

static int run_n2_03b_tests() {
    if (n2_03b_store()) return 1;
    if (n2_03b_two_writers()) return 1;
    if (n2_03b_page()) return 1;
    if (n2_03b_wiring()) return 1;
    return 0;
}
