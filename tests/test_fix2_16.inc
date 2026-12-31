// Tests of fix fix2_16. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/bookmarks_bulk.hpp"
#include "../src/data_import.hpp"

static int run_fix2_16_tests() {
    namespace pfs = std::filesystem;
    namespace bulk = horeyeus::bookmarks_bulk;
    using horeyeus::BookmarkManager;
    using horeyeus::PageBookmark;
    using horeyeus::TagMode;
    const auto fresh = [](const char* name) {
        const pfs::path dir = test_tmp_path(name);
        std::error_code ec;
        pfs::remove_all(dir, ec);
        pfs::create_directories(dir, ec);
        return dir;
    };
    const auto at = [](const BookmarkManager& bm, const std::string& url) {
        for (const auto& b : bm.page_bookmarks())
            if (b.url == url) return b;
        PageBookmark gone;
        gone.keyword = gone.tags = "(gone)";
        return gone;
    };

    // The message of the tag action counts what changed.
    {
        const pfs::path dir = fresh("horeyeus_test_fix2_16_count");
        BookmarkManager bm;
        bm.init(dir.string());
        std::vector<std::string> all;
        for (const char* n : {"a", "b", "c", "d", "e", "f"}) {
            all.push_back(std::string("https://") + n + ".test/");
            bm.add_or_update_page(all.back(), n);
        }
        const std::vector<std::string> four(all.begin(), all.begin() + 4), one(all.begin(), all.begin() + 1);
        bm.set_tags(four, "x", TagMode::Set);
        const auto say = [&](const std::vector<std::string>& urls, const char* tags, TagMode mode) {
            bulk::Request r;
            r.op = bulk::Request::Op::Tag;
            r.urls = urls;
            r.tags = tags;
            r.mode = mode;
            return bulk::apply(bm, r).message;
        };
        CHECK(say(all, "x", TagMode::Add) == "Changed the tags of 2 bookmarks", "fix2_16: add, 6 selected, 2 changed");
        CHECK(say(all, "x", TagMode::Add) == "All of them have this tag already.", "fix2_16: add, none changed");
        CHECK(say(all, "z", TagMode::Remove) == "No bookmark has this tag.", "fix2_16: remove, none changed");
        CHECK(say(all, "w,z", TagMode::Remove) == "No bookmark has these tags.", "fix2_16: remove several, none changed");
        CHECK(say(all, "x", TagMode::Set) == "Nothing was changed.", "fix2_16: set to the tags they have");
        CHECK(say(one, "x", TagMode::Add) == "This bookmark has this tag already.", "fix2_16: add to one that has it");
        CHECK(say(all, "y", TagMode::Add) == "Changed the tags of 6 bookmarks" &&
              say(all, "x,y", TagMode::Add) == "All of them have these tags already.", "fix2_16: add several, none changed");
        CHECK(say(one, "x,y", TagMode::Add) == "This bookmark has these tags already.", "fix2_16: add several to one that has them");
        bm.set_tags(four, "x", TagMode::Set);  // a to d: x; e and f: x,y
        CHECK(say(all, "y", TagMode::Remove) == "Changed the tags of 2 bookmarks", "fix2_16: remove, some changed");
        bm.set_tags(one, "q", TagMode::Set);
        CHECK(say(all, "x", TagMode::Set) == "Changed the tags of 1 bookmark", "fix2_16: set, one changed");
        CHECK(say(all, "", TagMode::Set) == "Changed the tags of 6 bookmarks" && say(all, "", TagMode::Set) == "Nothing was changed.",
              "fix2_16: set to none, then none to none");
        size_t changed = 99;
        CHECK(!bm.set_tags(all, "a b c d e f g h i j k", TagMode::Add, &changed) && changed == 0 &&
              bm.set_tags(four, "n", TagMode::Add, &changed) && changed == 4, "fix2_16: set_tags counts");
    }

    // Keywords in the HTML file.
    {
        std::vector<PageBookmark> list(3);
        list[0].url = "https://a.test/search?q=%s&l=en";
        list[0].title = "Search";
        list[0].added_at = "2024-05-06 07:08";
        list[0].keyword = "wiki";
        list[0].tags = "look";
        list[1].url = "https://b.test/";
        list[1].title = "B";
        list[1].added_at = "2023-02-03 04:05";
        list[2].url = "https://c.test/";
        list[2].title = "C";
        list[2].added_at = "2022-01-02 03:04";
        list[2].folder = "F";
        list[2].keyword = "c-2";
        const std::string html = horeyeus::bookmark_tags::export_html(list);
        const size_t date = html.find(" ADD_DATE=\""), kw = html.find(" SHORTCUTURL=\"wiki\""), tags = html.find(" TAGS=\"look\"");
        CHECK(date != std::string::npos && kw != std::string::npos && date < kw && kw < tags, "fix2_16: SHORTCUTURL behind ADD_DATE");
        const auto back = horeyeus::parse_netscape_bookmarks(html);
        CHECK(back.size() == 3 && back[0].keyword == "wiki" && back[0].url == list[0].url && back[1].keyword.empty() &&
              back[2].keyword == "c-2", "fix2_16: the keyword is read back");
        CHECK(html.find("SHORTCUTURL=\"c-2\"") != std::string::npos && horeyeus::bookmark_tags::export_html(back) == html,
              "fix2_16: the second export is the same");

        const pfs::path empty_dir = fresh("horeyeus_test_fix2_16_empty");
        BookmarkManager empty;
        empty.init(empty_dir.string());
        const std::string said = horeyeus::data_import::apply_bookmarks_html(html, empty);
        CHECK(said == "Imported 3 bookmarks" && at(empty, list[0].url).keyword == "wiki" && at(empty, list[2].url).keyword == "c-2" &&
              at(empty, list[1].url).keyword.empty(), "fix2_16: import into an empty list");
        CHECK(empty.expand_keyword("wiki rust lang") == std::optional<std::string>("https://a.test/search?q=rust%20lang&l=en"),
              "fix2_16: an address with %s works after the import");
        BookmarkManager again;
        again.init(empty_dir.string());
        CHECK(at(again, list[0].url).keyword == "wiki", "fix2_16: the imported keyword is saved");

        BookmarkManager bm;
        bm.init(fresh("horeyeus_test_fix2_16_filled").string());
        for (const char* n : {"own", "bare", "holder"}) bm.add_or_update_page(std::string("https://") + n + ".test/", n);
        bm.set_keyword("https://own.test/", "mine");
        bm.set_keyword("https://holder.test/", "taken");
        const auto link = [](const char* host, const std::string& word) {
            return std::string("<DT><A HREF=\"https://") + host + ".test/\" SHORTCUTURL=\"" + word + "\">t</A>\n";
        };
        const std::string file = "<DL>" + link("own", "other") + link("bare", "Fromfile") + link("g", "taken") +
                                 link("h", "bad word!") + link("i", "dup") + link("j", "dup") + link("k", "&#x57;ik&#105;2") +
                                 link("l", "abcdefghijklmnopqrstu") + link("m", "mine") + "</DL>";
        const std::string counted = horeyeus::data_import::apply_bookmarks_html(file, bm);
        CHECK(counted == "Imported 7 bookmarks, 2 duplicates skipped" && at(bm, "https://bare.test/").keyword == "fromfile" &&
              at(bm, "https://own.test/").keyword == "mine",
              "fix2_16: a stored bookmark keeps its keyword, one without gets the file's; the count stays right");
        CHECK(at(bm, "https://i.test/").keyword == "dup" && at(bm, "https://j.test/").keyword.empty(),
              "fix2_16: the first of two in the file gets the keyword");
        CHECK(at(bm, "https://k.test/").keyword == "wiki2", "fix2_16: entities in the attribute");
        CHECK(at(bm, "https://holder.test/").keyword == "taken" && at(bm, "https://g.test/").keyword.empty() &&
              at(bm, "https://h.test/").keyword.empty() && at(bm, "https://l.test/").keyword.empty() &&
              at(bm, "https://m.test/").keyword.empty() && at(bm, "https://i.test/").keyword == "dup",
              "fix2_16: a taken or invalid keyword is dropped, the bookmark stays");
    }
    // "%s" only behind "#": a search of its own, not a second copy of the plain page.
    {
        const fs::path dir = test_tmp_path("horeyeus_test_fix2_16_fragment");
        fs::create_directories(dir);
        BookmarkManager bm;
        bm.init(dir.string());
        bm.add_or_update_page("https://app.test/", "app");
        const std::string said = horeyeus::data_import::apply_bookmarks_html(
            "<DL><DT><A HREF=\"https://app.test/#q=%s\" SHORTCUTURL=\"app\">s</A>\n<DT><A HREF=\"https://app.test/#top\">t</A>\n</DL>", bm);
        const auto* plain = bm.find_equivalent("https://app.test/");
        const auto* search = bm.find_equivalent("https://app.test/#q=%s");
        CHECK(said == "Imported 1 bookmark, 1 duplicate skipped" && plain && plain->keyword.empty() && search &&
                  search->url == "https://app.test/#q=%s" && search->keyword == "app",
              "fix2_16: a search behind # is imported and keeps its keyword: " + said);
        CHECK(horeyeus::find_duplicate_bookmarks(bm).empty(), "fix2_16: and it is no duplicate of the page");
    }
    return 0;
}
