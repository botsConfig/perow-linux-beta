// Tests of item r211_01a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/side_panel_api.hpp"
static int run_r211_01a_tests() {
    namespace sp = horeyeus::side_panel;
    using horeyeus::UserConfig;

    // ---- messages of the page ----
    {
        const sp::List l = sp::parse_list("{\"section\":\"history\",\"query\":\"rust\",\"number\":7}");
        CHECK(l.ok && l.section == "history" && l.query == "rust" && l.number == 7, "side panel: a list request is read");
        CHECK(!sp::parse_list("{\"section\":\"downloads\",\"query\":\"\",\"number\":1}").ok, "side panel: unknown section refused");
        CHECK(!sp::parse_list("{\"section\":1,\"query\":\"\",\"number\":1}").ok, "side panel: section of a wrong type refused");
        CHECK(!sp::parse_list("{\"section\":\"history\",\"query\":2,\"number\":1}").ok, "side panel: query of a wrong type refused");
        CHECK(!sp::parse_list("{\"section\":\"history\",\"query\":\"\",\"number\":\"1\"}").ok, "side panel: number as text refused");
        CHECK(!sp::parse_list("{\"section\":\"history\",\"query\":\"\",\"number\":-1}").ok, "side panel: negative number refused");
        CHECK(!sp::parse_list("[]").ok && !sp::parse_list("").ok, "side panel: no object, no request");
        std::string lengthy;
        for (int i = 0; i < 250; ++i) lengthy += "\xc3\xa9";
        const sp::List cut = sp::parse_list("{\"section\":\"bookmarks\",\"query\":\"" + lengthy + "\",\"number\":1}");
        CHECK(cut.ok && cut.query.size() == 400, "side panel: the query is cut at 200 characters, not inside one");

        const sp::Act open = sp::parse_act("{\"url\":\"https://example.org/a\",\"tab\":true}");
        CHECK(open.ok && open.flag && open.url == "https://example.org/a", "side panel: open in a new tab is read");
        const sp::Act read = sp::parse_act("{\"url\":\"https://example.org/\",\"read\":false}");
        CHECK(read.ok && !read.flag, "side panel: mark as unread is read");
        CHECK(sp::parse_act("{\"url\":\"http://127.0.0.1:8765/one.html\"}").ok, "side panel: an address alone is read");
        CHECK(!sp::parse_act("{\"url\":5}").ok, "side panel: address of a wrong type refused");
        CHECK(!sp::parse_act("{\"url\":\"https://example.org/\",\"tab\":\"yes\"}").ok, "side panel: flag of a wrong type refused");
        const std::string head = "https://example.org/";
        CHECK(sp::parse_act("{\"url\":\"" + head + std::string(2048 - head.size(), 'a') + "\"}").ok, "side panel: 2,048 bytes pass");
        CHECK(!sp::parse_act("{\"url\":\"" + head + std::string(2049 - head.size(), 'a') + "\"}").ok, "side panel: 2,049 refused");
        for (const char* bad : {"javascript:alert(1)", "JavaScript:alert(1)", " javascript:alert(1)", "java\\tscript:alert(1)",
                                "perow://settings/", "PEROW://side/", "horeyeus://settings/", "data:text/html,x", "example.org", ""})
            CHECK(!sp::parse_act(std::string("{\"url\":\"") + bad + "\"}").ok, std::string("side panel: refused address ") + bad);
    }

    // ---- rows: search, order, limit ----
    {
        const std::int64_t now = 1800000000;
        auto row = [](const char* kind, const std::string& url, const std::string& title, std::int64_t time = 0) {
            sp::Row r;
            r.kind = kind;
            r.url = url;
            r.title = title;
            r.time = time;
            return r;
        };
        auto many = [&](std::size_t n) {
            std::vector<sp::Row> v;
            for (std::size_t i = 0; i < n; ++i)
                v.push_back(row("history", "https://example.org/" + std::to_string(i), "Page " + std::to_string(i), now - 400 + static_cast<std::int64_t>(i)));
            return v;
        };
        sp::List l;
        l.ok = true;
        l.section = "history";
        bool more = true;
        CHECK(sp::pick(l, {}, now, more).empty() && !more, "side panel: no rows");
        more = true;
        CHECK(sp::pick(l, many(300), now, more).size() == 300 && !more, "side panel: 300 rows are all shown");
        const auto over = sp::pick(l, many(301), now, more);
        CHECK(over.size() == 300 && more && over.front().title == "Page 300" && over.back().title == "Page 1",
              "side panel: of 301 the newest 300, newest first");
        l.query = "page 0";
        const auto old = sp::pick(l, many(301), now, more);
        CHECK(!old.empty() && old.back().title == "Page 0" && !more, "side panel: the search looks through all entries");

        l.query.clear();
        const auto days = sp::pick(l, {row("history", "https://a.example/", "no time"),
                                       row("history", "https://b.example/", "long ago", now - 40 * 86400),
                                       row("history", "https://c.example/", "yesterday", now - 86400),
                                       row("history", "https://d.example/", "today", now),
                                       row("history", "https://e.example/", "ahead", now + 3 * 86400)}, now, more);
        CHECK(days.size() == 5 && days[0].group == "Today" && days[1].group == "Today" && days[2].group == "Yesterday",
              "side panel: Today and Yesterday");
        CHECK(days.size() == 5 && days[3].group.size() >= 10 && days[3].group.find(" 20") != std::string::npos &&
                  days[4].group == "Earlier",
              "side panel: then the date, and the unknown time last");

        l.section = "bookmarks";
        std::vector<sp::Row> marks = {row("bookmark", "https://loose.example/", "Loose"), row("bookmark", "https://one.example/", "One"),
                                      row("bookmark", "https://two.example/", "Two"), row("bookmark", "https://three.example/", "\xc3\x84pfel"),
                                      row("bookmark", "javascript:void(0)", "Script"), row("bookmark", "perow://notes/", "Notes")};
        marks[1].group = "Work";
        marks[2].group = "Home";
        marks[3].group = "Work";
        marks[2].tags = "rust,tools";
        const auto folders = sp::pick(l, marks, now, more);
        CHECK(folders.size() == 4 && folders[0].title == "One" && folders[1].group == "Work" && folders[2].group == "Home" &&
                  folders[3].title == "Loose",
              "side panel: folder by folder, the pages without one last, no row that cannot be opened");
        l.query = "\xc3\xa4PFEL";
        const auto umlaut = sp::pick(l, marks, now, more);
        CHECK(umlaut.size() == 1 && umlaut[0].url == "https://three.example/", "side panel: any case, beyond ASCII too");
        l.query = "TOOLS two";
        const auto tagged = sp::pick(l, marks, now, more);
        CHECK(tagged.size() == 1 && tagged[0].title == "Two", "side panel: all words, tags included");
        l.query = "two nothing";
        CHECK(sp::pick(l, marks, now, more).empty(), "side panel: a missing word finds nothing");

        l.section = "reading";
        l.query.clear();
        std::vector<sp::Row> reading = {row("reading", "https://r.example/1", "a"), row("reading", "https://r.example/2", "b"),
                                        row("reading", "https://r.example/3", "c")};
        reading[0].read = true;
        const auto unread = sp::pick(l, reading, now, more);
        CHECK(unread.size() == 3 && unread[0].title == "b" && unread[1].title == "c" && unread[2].title == "a",
              "side panel: unread first");
    }

    // ---- the answer and the page ----
    {
        sp::List l;
        l.ok = true;
        l.section = "history";
        l.query = "\"q\"";
        l.number = 12;
        sp::Row r;
        r.kind = "history";
        r.url = "https://example.org/";
        r.title = "</script><b>\"x'\\";
        const std::string js = sp::answer_script(l, {r}, true);
        CHECK(js.rfind("sideRows({", 0) == 0 && js.find("\"number\":12") != std::string::npos &&
                  js.find("\"more\":true") != std::string::npos,
              "side panel: the answer is a call with the number of the request");
        CHECK(js.find('<') == std::string::npos && js.find('\'') == std::string::npos &&
                  js.find("\\u003c/script\\u003e\\u003cb\\u003e\\\"x\\u0027\\\\") != std::string::npos,
              "side panel: a title cannot end the script or the string");

        UserConfig cfg;
        cfg.bridge_token = "tok";
        cfg.side_panel_section = "reading";
        const std::string html = sp::page_html(cfg);
        CHECK(html.find("@internal:tok:") != std::string::npos && html.find("SIDE_SECTION='reading'") != std::string::npos,
              "side panel: the page starts with the section of the setting");
        CHECK(html.find("innerHTML") == std::string::npos && html.find("translate','no'") != std::string::npos,
              "side panel: data is set as text and stays untranslated");
    }

    // ---- settings ----
    {
        UserConfig a;
        CHECK(!a.side_panel_open && a.side_panel_section == "bookmarks" && a.side_panel_width == 300, "side panel: defaults");
        a.side_panel_open = true;
        a.side_panel_section = "history";
        a.side_panel_width = 420;
        UserConfig b;
        b.import_config_text(a.export_config_text());
        CHECK(b.side_panel_open && b.side_panel_section == "history" && b.side_panel_width == 420, "side panel: round trip");
        b.import_config_text("side_panel_section=downloads\nside_panel_width=9000\n");
        CHECK(b.side_panel_section == "bookmarks" && b.side_panel_width == 480, "side panel: values out of range");
        b.import_config_text("side_panel_width=5\n");
        CHECK(b.side_panel_width == 240, "side panel: too narrow is clamped");
        b.import_config_text("side_panel_width=wide\n");
        CHECK(b.side_panel_width == 300, "side panel: no number, the usual width");
        const auto* action = horeyeus::keybinds::find_action("side_panel");
#if defined(__linux__) || defined(_WIN32)
        CHECK(action && std::string(horeyeus::shortcut_groups::group_of("side_panel")) == "PEROW", "side panel: its shortcut action");
#else
        CHECK(!action, "side panel: no action where there is no panel");
#endif
    }
    return 0;
}
