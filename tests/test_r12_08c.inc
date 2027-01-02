// Small findings: two-line tile names on the start page, tab titles in the saved session, reopening a closed start page
// tab, and the help words for the screenshot of a part. Included by tests/test_unit_1.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
static int run_r12_08c_tests() {
    namespace port = horeyeus::port;
    namespace ul = horeyeus::ui_life;

    // ---- start page tile names ----
    {
        const std::string css = horeyeus::page_base_css(horeyeus::UserConfig().palette());
        const size_t at = css.find(".tile-label{max-width:80px;");
        const std::string rule = at == std::string::npos ? std::string() : css.substr(at, css.find('}', at) - at);
        CHECK(rule.find("-webkit-line-clamp:2") != std::string::npos && rule.find("text-overflow:ellipsis") != std::string::npos,
              "tiles: a name takes two lines, then dots");
        CHECK(rule.find("nowrap") == std::string::npos, "tiles: a name may wrap");
    }

    // ---- titles in the session file ----
    {
        CHECK(port::session_title("a\r\n\tb\x7f\xC2\x85""c") == "abc", "session title: no control characters");
        std::string long_title(199, 'a');
        long_title += "\xC3\xA9tail";
        CHECK(port::session_title(long_title) == std::string(199, 'a'), "session title: cut between characters at 200 bytes");

        const fs::path root = test_tmp_path("r12-08c");
        fs::create_directories(root);
        horeyeus::UserConfig c;
        c.restore_tabs = true;
        c.tor_whole_browser = false;
        const std::string path = port::open_tabs_path(root.string());
        port::save_open_session(c, {{"https://a.example/", false, "First\npin https://evil.example/"}, {"https://b.example/", true, "Second"},
                                    {"https://c.example/", false, ""}}, root.string());
        CHECK(horeyeus::fix3::append_selected(path, 2), "session title: selection line still appended");
        auto tabs = port::load_open_session(c, root.string());
        CHECK(tabs.size() == 3 && tabs[0].title == "Second" && tabs[1].title == "Firstpin https://evil.example/" && tabs[2].title.empty(),
              "session title: each title comes back with its tab");
        CHECK(horeyeus::fix3::read_selected(path, tabs.size()) == std::optional<size_t>(2), "session title: selection read back");

        std::vector<port::SavedTab> many(200, port::SavedTab{"https://a.example/", false, "T"});
        port::save_open_session(c, many, root.string());
        tabs = port::load_open_session(c, root.string());
        CHECK(tabs.size() == 200 && tabs.back().title == "T", "session title: the last of 200 tabs keeps its title");

        std::ofstream(path, std::ios::binary) << "title lost\nhttps://a.example/\nnot an address\ntitle stray\nhttps://b.example/\n";
        tabs = port::load_open_session(c, root.string());
        CHECK(tabs.size() == 2 && tabs[0].title.empty() && tabs[1].title.empty(), "session title: a title without its tab is dropped");
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    // ---- a closed start page tab ----
    {
        CHECK(ul::closed_single_tab_address_ok("perow://home") && ul::closed_single_tab_address_ok("perow://home/") &&
                  ul::closed_single_tab_address_ok("https://a.example/"), "closed tab: the start page and web pages");
        for (const char* no : {"perow://home/?a=1", "perow://home/x", "perow://homes", "perow://settings/", "about:blank", ""})
            CHECK(!ul::closed_single_tab_address_ok(no), std::string("closed tab: refused: ") + no);
        CHECK(!ul::closed_tab_address_ok("perow://home/"), "closed window: web and file tabs only");
    }

    // ---- help ----
    {
        bool found = false;
        for (const auto& e : horeyeus::help_page::entries())
            if (std::string(e.ours) == "Screenshot of a part") {
                const std::string text = horeyeus::help_page::find_text(e);
                found = true;
                for (const char* word : {"cut", "cut out", "snip", "crop", "region"})
                    CHECK(text.find(word) != std::string::npos, std::string("help: screenshot of a part found by ") + word);
            }
#if defined(__linux__)
        CHECK(found, "help: the screenshot of a part row is there");
#endif
    }
    return 0;
}
