// Tests of item n2_07b. Included by tests/test_suite.cpp after the CHECK macro.
// All of it is the Linux (GTK) side of user scripts; Windows and macOS do not run user scripts.
#if defined(__linux__)
#include "../src/gtk_user_scripts.hpp"

#include <sys/stat.h>

namespace test_n2_07b_detail {
struct Manager {};
struct Tab {
    Manager* content_manager = nullptr;
    const void* udp = nullptr;
    bool isolated = false;
    bool tor_enabled = false;
};
}  // namespace test_n2_07b_detail
#endif

static int run_n2_07b_tests() {
#if defined(__linux__)
    namespace us = horeyeus::gtk_user_scripts;
    using horeyeus::user_scripts::Script;
    using test_n2_07b_detail::Manager;
    using test_n2_07b_detail::Tab;
    using Patterns = std::vector<std::string>;

    // May a user script be in this kind of tab: all combinations, only the ordinary tab may.
    for (int bits = 0; bits < 16; ++bits)
        CHECK(us::may_run((bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0) == (bits == 0), "n2_07b: which tabs may run a user script");
    {
        Manager normal, isolated, tor, goudp, shared;
        const int helper = 0;
        std::vector<std::unique_ptr<Tab>> tabs;
        for (Manager* m : {&normal, &isolated, &tor, &goudp}) {
            tabs.push_back(std::make_unique<Tab>());
            tabs.back()->content_manager = m;
        }
        tabs[1]->isolated = true;
        tabs[2]->tor_enabled = true;
        tabs[3]->udp = &helper;
        CHECK(us::manager_may_run(tabs, &normal, false), "n2_07b: which tabs may run a user script");
        CHECK(!us::manager_may_run(tabs, &isolated, false), "n2_07b: which tabs may run a user script");
        CHECK(!us::manager_may_run(tabs, &tor, false), "n2_07b: which tabs may run a user script");
        CHECK(!us::manager_may_run(tabs, &goudp, false), "n2_07b: which tabs may run a user script");
        CHECK(!us::manager_may_run(tabs, &normal, true), "n2_07b: which tabs may run a user script");   // Tor for the whole browser
        CHECK(!us::manager_may_run(tabs, &shared, false), "n2_07b: which tabs may run a user script");  // a manager of no tab: the shared one, the AI panel
    }

    // WebKit is given http and https only, and never an empty list.
    CHECK((us::patterns({"<all_urls>"}) == Patterns{"http://*/*", "https://*/*"}), "n2_07b: patterns handed to WebKit");
    CHECK((us::patterns({"*://*.example.org/*"}) == Patterns{"http://*.example.org/*", "https://*.example.org/*"}), "n2_07b: patterns handed to WebKit");
    CHECK((us::patterns({"http://a.org/x*", "https://b.org/*"}) == Patterns{"http://a.org/x*", "https://b.org/*"}), "n2_07b: patterns handed to WebKit");
    CHECK(us::patterns({"perow://*/*", "file:///*", "*", "http*://x/*", "not a pattern", ""}).empty(), "n2_07b: patterns handed to WebKit");
    CHECK(us::patterns({}).empty(), "n2_07b: patterns handed to WebKit");
    {
        Script s;
        s.id = "s1";
        s.code = "document.title='x'";
        s.on = true;
        s.allow = {"*://example.org/*"};
        s.block = {"*://example.org/private*"};
        us::Ready r;
        CHECK(us::prepare(s, r), "n2_07b: patterns handed to WebKit");
        CHECK((r.allow == Patterns{"http://example.org/*", "https://example.org/*"}), "n2_07b: patterns handed to WebKit");
        CHECK((r.block == Patterns{"http://example.org/private*", "https://example.org/private*"}), "n2_07b: patterns handed to WebKit");
        CHECK(!r.at_start, "n2_07b: patterns handed to WebKit");
        CHECK(r.source.find(s.code) != std::string::npos, "n2_07b: patterns handed to WebKit");
        CHECK(r.source.rfind("if(location.protocol==='http:'||location.protocol==='https:'){", 0) == 0, "n2_07b: patterns handed to WebKit");
        Script early = s;
        early.at_start = true;
        CHECK(us::prepare(early, r) && r.at_start, "n2_07b: patterns handed to WebKit");
        Script off = s, hand = s, empty = s, nowhere = s, own = s;
        off.on = false;
        hand.by_hand = true;
        empty.code.clear();
        nowhere.allow.clear();
        own.allow = {"perow://*/*", "file:///*"};
        CHECK(!us::prepare(off, r), "n2_07b: patterns handed to WebKit");
        CHECK(!us::prepare(hand, r), "n2_07b: patterns handed to WebKit");
        CHECK(!us::prepare(empty, r), "n2_07b: patterns handed to WebKit");
        CHECK(!us::prepare(nowhere, r), "n2_07b: patterns handed to WebKit");
        CHECK(!us::prepare(own, r), "n2_07b: patterns handed to WebKit");
        // One WebKit object per script that may run, none for the others.
        const us::Injector made({s, off, nowhere, own, hand, early});
        CHECK(made.size() == 2, "n2_07b: patterns handed to WebKit");
        CHECK(us::Injector({off, nowhere}).size() == 0, "n2_07b: patterns handed to WebKit");
    }

    // Bookmarklets: only those, and only on a website.
    {
        Script mark;
        mark.id = "s2";
        mark.name = "Mark";
        mark.code = "document.title='MARK'";
        mark.by_hand = true;
        Script page = mark, hollow = mark;
        page.by_hand = false;
        hollow.code.clear();
        const std::vector<Script> got = us::by_hand({page, mark, hollow});
        CHECK(got.size() == 1 && got[0].id == "s2", "n2_07b: starting a bookmarklet");
        CHECK(us::may_start("http://127.0.0.1:8765/page.html", false, false, false, false), "n2_07b: starting a bookmarklet");
        // Not in a goudp, isolated or Tor tab, and not while Tor is on for the whole browser: all combinations.
        for (int bits = 0; bits < 16; ++bits)
            CHECK(us::may_start("https://example.org/", (bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0) ==
                      (bits == 0), "n2_07b: starting a bookmarklet");
        for (const char* uri : {"perow://home/", "file:///home/x/a.html", "goudp://chat", "about:blank", ""})
            CHECK(!us::may_start(uri, false, false, false, false), "n2_07b: starting a bookmarklet");
    }

    // The other windows are told: a new file in the watched data folder after every change.
    {
        const std::filesystem::path root = test_tmp_path("n2_07b_windows");
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
        const std::filesystem::path mark = us::changed_mark(root.string());
        CHECK(mark.parent_path() == root, "n2_07b: telling other windows");  // the watch does not look into folders
        CHECK(!std::filesystem::exists(mark), "n2_07b: telling other windows");
        // As the watcher sees it (gtk_settings_follow.hpp): every call leaves another file there.
        struct stat first {}, again {};
        us::tell_windows(root.string());
        CHECK(::stat(mark.c_str(), &first) == 0 && first.st_size > 0, "n2_07b: telling other windows");
        us::tell_windows(root.string());
        CHECK(::stat(mark.c_str(), &again) == 0 && (again.st_ino != first.st_ino || again.st_mtim.tv_nsec != first.st_mtim.tv_nsec ||
                                                    again.st_mtim.tv_sec != first.st_mtim.tv_sec), "n2_07b: telling other windows");
    }

    // When the question "add it?" is shown.
    CHECK(us::user_js_address("http://127.0.0.1:8765/red.user.js"), "n2_07b: when the .user.js question is shown");
    CHECK(us::user_js_address("https://example.org/a/b.User.JS?version=2#top"), "n2_07b: when the .user.js question is shown");
    CHECK(us::user_js_address("file:///home/x/a.user.js"), "n2_07b: when the .user.js question is shown");
    CHECK(!us::user_js_address("perow://scripts/a.user.js"), "n2_07b: when the .user.js question is shown");
    CHECK(!us::user_js_address("goudp://x/a.user.js"), "n2_07b: when the .user.js question is shown");
    CHECK(!us::user_js_address("https://example.org/app.js"), "n2_07b: when the .user.js question is shown");
    CHECK(!us::user_js_address("https://example.org/view?file=a.user.js"), "n2_07b: when the .user.js question is shown");
    CHECK(!us::user_js_address("https://example.org/a.user.js.html"), "n2_07b: when the .user.js question is shown");
    CHECK(us::asks_to_add("https://example.org/a.user.js", "text/javascript", false, false, false, false), "n2_07b: when the .user.js question is shown");
    CHECK(us::asks_to_add("https://example.org/a.user.js", "text/plain", false, false, false, false), "n2_07b: when the .user.js question is shown");
    CHECK(us::asks_to_add("file:///home/x/a.user.js", "application/javascript", false, false, false, false), "n2_07b: when the .user.js question is shown");
    CHECK(!us::asks_to_add("https://example.org/a.user.js", "text/html", false, false, false, false), "n2_07b: when the .user.js question is shown");
    CHECK(!us::asks_to_add("https://example.org/a.user.js", "image/svg+xml", false, false, false, false), "n2_07b: when the .user.js question is shown");
    CHECK(!us::asks_to_add("https://example.org/a.user.js", "", false, false, false, false), "n2_07b: when the .user.js question is shown");
    CHECK(!us::asks_to_add("https://example.org/a.js", "text/javascript", false, false, false, false), "n2_07b: when the .user.js question is shown");
    for (int bits = 1; bits < 16; ++bits)
        CHECK(!us::asks_to_add("https://example.org/a.user.js", "text/javascript", (bits & 1) != 0, (bits & 2) != 0,
                               (bits & 4) != 0, (bits & 8) != 0), "n2_07b: when the .user.js question is shown");

    // The page's messages.
    {
        const us::Request add = us::parse_message("script-add:{\"text\":\"// ==UserScript==\\r\\n// @name \\u00e9\"}");
        CHECK(add.kind == us::Request::Add && add.arg == "// ==UserScript==\r\n// @name \xC3\xA9", "n2_07b: messages of perow://scripts");
        const us::Request on = us::parse_message("script-on:s0a1");
        CHECK(on.kind == us::Request::On && on.arg == "s0a1", "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("script-off:s0a1").kind == us::Request::Off, "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("script-remove:s0a1").kind == us::Request::Remove, "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("script-on:").kind == us::Request::None, "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("script-on:" + std::string(101, 'a')).kind == us::Request::None, "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("script-add:not json").kind == us::Request::None, "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("script-add:{\"text\":5}").kind == us::Request::None, "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("script-add:[\"text\"]").kind == us::Request::None, "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("script-run:s0a1").kind == us::Request::None, "n2_07b: messages of perow://scripts");
        CHECK(us::parse_message("cfg_engine:x").kind == us::Request::None, "n2_07b: messages of perow://scripts");
        CHECK(std::string(us::kAskText) == "This is a user script. Add it to your scripts?", "n2_07b: messages of perow://scripts");
    }
#endif
    return 0;
}
