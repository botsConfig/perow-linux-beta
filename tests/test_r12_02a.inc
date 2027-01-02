// Your devices, part a: records, what may leave this device, settings and texts (sync_model.hpp) and what the bookmark
// list takes over. Included by a tests/test_unit_*.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/sync_model.hpp"

static int run_r12_02a_tests() {
    namespace sm = horeyeus::sync_model;
    namespace pk = horeyeus::passkeys;
    using horeyeus::BookmarkManager;
    using horeyeus::PageBookmark;
    using horeyeus::UserConfig;

    const auto parse = [](const std::string& text) {
        pk::Json j;
        if (!pk::json_parse(text, j)) j = pk::Json();
        return j;
    };
    const auto mark = [](const std::string& url, const std::string& title, const std::string& keyword = "") {
        PageBookmark b;
        b.url = url;
        b.title = title;
        b.added_at = "2026-03-04 05:06";
        b.keyword = keyword;
        return b;
    };
    const auto record = [](const PageBookmark& b) {
        return "{\"id\":" + pk::json_quote(b.url) + ",\"data\":" + sm::bookmark_data(b) + "}";
    };

    // ---- addresses ----
    CHECK(sm::web_address("https://example.com/a?b=c#d"), "https is a web address");
    CHECK(sm::web_address("HTTP://[::1]:80/"), "scheme case and IPv6");
    CHECK(!sm::web_address("https://me:secret@example.com/") && !sm::web_address("https://me@example.com/"), "no address with a user name or password");
    CHECK(sm::web_address("https://example.com/@me"), "an @ in the path is fine");
    for (const char* bad : {"javascript:alert(1)", "file:///etc/passwd", "perow://devices/", "goudp://x", "data:text/html,x",
                            "https://", "https:///path", "https://:80/", "https://a b/", "https://a.b/\n", "https://a\x7f.b/",
                            "https://a\xff.b/", "https://user@/", ""})
        CHECK(!sm::web_address(bad), "refused address");
    CHECK(!sm::web_address("https://a.b/" + std::string(4096, 'x')), "an address over 4096 bytes");

    // ---- limited ----
    CHECK(sm::limited("  a\tb\n ", 300) == "a b", "controls to spaces, trimmed");
    CHECK(sm::limited("\xc5\xbe\xc5\xbe\xc5\xbe", 2) == "\xc5\xbe\xc5\xbe", "cut at a character");
    CHECK(sm::limited("a\xff", 9) == "a\xef\xbf\xbd", "a broken byte is replaced");

    // ---- bookmark records ----
    {
        PageBookmark b = mark("https://a.example/", std::string(400, 't'), "wiki");
        b.folder = std::string(200, 'f');
        b.tags = "a,b,c,d,e,f,g,h,i,j,k,l";
        PageBookmark odd = mark("https://b.example/", "x\"<\xff");
        odd.added_at = "yesterday";
        const std::vector<PageBookmark> list = {b, mark("javascript:alert(1)", "no"), mark("file:///x", "no"), b, odd};
        const pk::Json items = parse(sm::bookmark_items(list));
        CHECK(items.items.size() == 2, "web addresses only, each once");
        PageBookmark back;
        CHECK(items.items.size() == 2 && sm::bookmark_from(items.items[0], back), "a record is read");
        CHECK(back.title.size() == 300 && back.folder.size() == 80 && back.keyword == "wiki", "limits");
        CHECK(horeyeus::bookmark_tags::split(back.tags).size() == horeyeus::bookmark_tags::kMaxTags, "the tag limit");
        CHECK(sm::bookmark_data(back) == sm::bookmark_data(b), "read back and listed again is the same");
        CHECK(items.items.size() == 2 && sm::bookmark_from(items.items[1], back) && back.added_at.empty(),
              "a date of another shape is left out");
        CHECK(sm::bookmark_data(odd).find("added") == std::string::npos, "empty fields are left out");
        PageBookmark none;
        CHECK(!sm::bookmark_from(parse("{\"id\":\"javascript:x\",\"data\":{}}"), none), "a hostile address");
        CHECK(!sm::bookmark_from(parse("{\"id\":\"https://a.b/\",\"data\":7}"), none), "data that is no object");
        CHECK(!sm::bookmark_from(parse("[1]"), none), "no object");
        CHECK(sm::bookmark_from(parse("{\"id\":\"https://a.b/\",\"data\":{\"title\":5,\"keyword\":\"a b\",\"folder\":\"a\\nb\"}}"),
                                none) && none.title.empty() && none.keyword.empty() && none.folder == "a b",
              "wrong types and characters");
    }

    // ---- taking over ----
    {
        const PageBookmark a = mark("https://a.example/", "A"), b = mark("https://b.example/", "B");
        const PageBookmark c = mark("https://c.example/", "C"), file = mark("file:///x", "F", "own");
        const std::vector<PageBookmark> now = {a, b, c, file};
        std::map<std::string, std::string> listed = {{a.url, sm::bookmark_data(a)}, {b.url, "{}"},
                                                     {"https://removed.example/", "{}"}};
        PageBookmark a2 = a;
        a2.title = "A new";
        const PageBookmark changed = mark(b.url, "theirs"), fresh = mark("https://d.example/", "D");
        const auto take = [&](const std::string& records) { return sm::take_bookmarks(parse(records), now, listed); };
        auto got = take("[" + record(a2) + "," + record(changed) + "," + record(mark(c.url, "theirs")) + "," +
                        record(mark("https://removed.example/", "back")) + "," + record(fresh) + "]");
        CHECK(got.put.size() == 2 && got.put[0].title == "A new" && got.put[1].url == fresh.url && got.gone.empty(),
              "what was changed, added or removed here is left alone");
        CHECK(take("[" + record(a) + "]").put.empty(), "the same is no change");
        got = take("[{\"id\":\"https://a.example/\",\"deleted\":true},{\"id\":\"https://b.example/\",\"deleted\":true},"
                   "{\"id\":\"https://nothere.example/\",\"deleted\":true},{\"id\":\"file:///x\",\"deleted\":true},5,{}]");
        CHECK(got.gone == std::vector<std::string>{a.url}, "gone only for unchanged addresses that are here");
        CHECK(take("{}").put.empty(), "records that are no array");

        // one keyword, two claims
        got = take("[" + record(mark("https://z.example/", "Z", "kw")) + "," + record(mark("https://y.example/", "Y", "kw")) +
                   "," + record(mark("https://e.example/", "E", "own")) + "]");
        CHECK(got.put.size() == 3 && got.put[0].keyword.empty() && got.put[1].keyword == "kw",
              "the smaller address keeps the keyword");
        CHECK(got.put.size() == 3 && got.put[2].keyword.empty(), "a bookmark that is never synced keeps its keyword");
    }
    CHECK(!sm::too_many(20, 20) && sm::too_many(21, 21), "more than 20");
    CHECK(!sm::too_many(21, 105) && sm::too_many(21, 104), "more than 20 percent");

    // ---- tabs ----
    {
        const std::vector<sm::TabIn> tabs = {{"https://ok.example/", "ok", false, false, false},
                                             {"https://iso.example/", "", true, false, false},
                                             {"https://tor.example/", "", false, true, false},
                                             {"https://drift.example/", "", false, false, true},
                                             {"perow://devices/", "", false, false, false},
                                             {"file:///x", "", false, false, false}};
        const std::string json = sm::tabs_json(tabs, false);
        CHECK(parse(json).items.size() == 1 && json.find("iso.example") == std::string::npos &&
                  json.find("tor.example") == std::string::npos && json.find("drift.example") == std::string::npos,
              "private tabs are never sent");
        CHECK(sm::tabs_json(tabs, true) == "[]", "nothing with Tor everywhere");
        const std::vector<sm::TabIn> many(250, tabs[0]);
        CHECK(parse(sm::tabs_json(many, false)).items.size() == sm::kMaxTabs, "200 tabs");
        const auto other = sm::tabs_from(parse(
            "{\"id\":\"dev\",\"time\":1700000000000,\"data\":{\"tabs\":[{\"url\":\"javascript:1\"},{\"url\":\"file:///x\"},"
            "{\"url\":\"https://a.b/\",\"title\":\"a\\u0000b\"},3]}}"));
        CHECK(other.id == "dev" && other.name.empty() && other.time_ms == 1700000000000LL && other.tabs.size() == 1 &&
                  other.tabs[0].title == "a b",
              "only web tabs come in");
        CHECK(sm::tabs_from(parse("{\"id\":\"d\",\"time\":1e300,\"data\":[]}")).time_ms == 0, "a silly time");
    }

    // ---- settings ----
    {
        const std::set<std::string> synced(sm::synced_settings().begin(), sm::synced_settings().end());
        for (const auto& [key, effect] : horeyeus::settings_follow::table())
            CHECK(synced.count(key) != sm::kept_settings().count(key), ("sync or stay, decide: " + key).c_str());
        for (const auto& key : synced)
            CHECK(horeyeus::settings_follow::table().count(key) && !sm::kept_settings().count(key), "a synced key");

        const auto take = [&](const std::string& key, const std::string& value) {
            return sm::take_settings(parse("[{\"id\":" + pk::json_quote(key) + ",\"data\":{\"value\":" +
                                           pk::json_quote(value) + "}}]"))
                .size();
        };
        CHECK(take("theme", "oled") == 1 && take("search_engine", "brave") == 1 && take("default_zoom", "1.25") == 1 &&
                  take("page_text_size", "110") == 1 && take("smooth_scrolling", "0") == 1,
              "good values");
        CHECK(take("theme", "custom") == 0 && take("theme", "black") == 0 && take("theme", "PTHEME1:x") == 0 &&
                  take("search_engine", "custom") == 0 && take("search_engine", "evil") == 0,
              "built-in themes and engines only");
        CHECK(take("default_zoom", "99") == 0 && take("page_text_size", "110x") == 0 && take("reader_font", "comic") == 0 &&
                  take("show_tips", "yes") == 0,
              "a value config.ini would change");
        CHECK(take("page_font", "serif\nhttps_only=0") == 0 && take("https_only", "0") == 0 &&
                  take("custom_search_url", "https://a.b/%s") == 0 && take("tor_whole_browser", "0") == 0,
              "nothing outside the list");

        const std::map<std::string, std::string> values = {{"theme", "oled"}, {"show_tips", "1"}, {"page_font", "default"},
                                                           {"search_engine", "custom"}, {"https_only", "0"}};
        const std::map<std::string, std::string> defaults = {{"theme", "obsidian"}, {"show_tips", "1"},
                                                             {"page_font", "default"}, {"search_engine", "ddg"}};
        std::set<std::string> listed;
        std::string items = sm::setting_items(values, defaults, {}, listed);
        CHECK(listed == std::set<std::string>{"theme"} && parse(items).items.size() == 1, "only what differs");
        listed.insert("page_font");
        items = sm::setting_items(values, defaults, listed, listed);
        CHECK(listed.size() == 2 && parse(items).items.size() == 2, "listed before: sent when back at the default");
    }

    // ---- texts ----
    CHECK(sm::sync_error_text("not-found", "L").empty(), "the row says it");
    CHECK(sm::sync_error_text("refused", "<L>").find("<L>") != std::string::npos, "the name goes in raw");
    CHECK(sm::sync_error_text("whatever", "L") == "This did not work. Try again.", "an unknown code");
    CHECK(sm::join_error_text("wrong-code") == "This code is not right.", "no tries left");
    CHECK(sm::join_error_text("refused").find("code of this device") != std::string::npos, "own code");
    CHECK(sm::show_error_text("code-burnt") == "The connection was not finished. Show a new code.", "burnt");
    CHECK(sm::show_error_text("").empty(), "no error");

    // ---- the bookmark list ----
    {
        const std::string dir = test_tmp_path("r12_02a").string();
        std::error_code ec;
        fs::remove_all(dir, ec);
        BookmarkManager m, other;
        m.init(dir);
        CHECK(!m.current(), "no file: nothing to send");
        m.add_or_update_page("https://a.example/", "A");
        m.add_or_update_page("https://b.example/", "B");
        m.set_keyword("https://a.example/", "kw");
        other.init(dir);
        other.add_or_update_page("https://c.example/", "C");
        CHECK(m.current() && m.current()->size() == 3, "the file and this window together");

        m.remove_page("https://b.example/");
        PageBookmark b = mark("https://b.example/", "B again", "kw");
        const PageBookmark d = mark("https://d.example/", "D"), e = mark("https://e.example/", "E");
        CHECK(m.apply_synced({d, b, e}, {"https://c.example/"}), "applied");
        auto list = m.page_bookmarks();
        CHECK(list.size() == 4 && list[0].url == d.url && list[1].url == b.url && list[2].url == e.url, "new ones first");
        CHECK(list.size() == 4 && list[3].url == "https://a.example/" && list[3].keyword.empty() && list[1].keyword == "kw",
              "the keyword moves; what another window saved can be removed");
        CHECK(!m.can_restore(), "the removed one came back");
        PageBookmark a = mark("https://a.example/", "A new");
        a.folder = "F";
        CHECK(m.apply_synced({a}, {}), "replaced");
        list = m.page_bookmarks();
        CHECK(list.size() == 4 && list[3].title == "A new" && list[3].folder == "F", "in place, all fields");
        BookmarkManager again;
        again.init(dir);
        CHECK(again.page_bookmarks().size() == 4, "saved");
        {
            std::ofstream out(dir + "/bookmarks.tsv", std::ios::binary | std::ios::app);
            out << "broken";
        }
        CHECK(!m.current() && !m.apply_synced({}, {d.url}), "a damaged file is not used");
        fs::remove_all(dir, ec);
    }
    return 0;
}
