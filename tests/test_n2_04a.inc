// Tests of item n2_04a. Included by tests/test_suite.cpp after the CHECK macro.
static int run_n2_04a_tests() {
    namespace pfs = std::filesystem;
    namespace tags = horeyeus::bookmark_tags;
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
    const auto read = [](const pfs::path& p) {
        std::ifstream in(p, std::ios::binary);
        std::ostringstream o;
        o << in.rdbuf();
        return o.str();
    };
    const auto tags_of = [](const BookmarkManager& bm, const std::string& url) {
        for (const auto& b : bm.page_bookmarks())
            if (b.url == url) return b.tags;
        return std::string("(gone)");
    };

    // Normalising.
    {
        std::string out = "old";
        CHECK(tags::normalize("Dinner, kids #dinner", out) && out == "dinner,kids", "n2-04a: lower case, spaces and commas, '#' and duplicates");
        CHECK(tags::normalize("\xC3\x84PFEL \xD0\x94\xD0\x9E\xD0\x9C a_b-1 \xC5\xA0koda", out) &&
              out == "\xC3\xA4pfel,\xD0\xB4\xD0\xBE\xD0\xBC,a_b-1,\xC5\xA1koda", "n2-04a: umlauts, Cyrillic and Czech are lower-cased");
        CHECK(tags::normalize("one\ttwo\nthree", out) && out == "one,two,three", "n2-04a: tab and newline separate");
        out = "old";
        CHECK(!tags::normalize("a<b", out) && !tags::normalize("x\"y", out) && !tags::normalize("\xF0\x9F\x98\x80", out) &&
              !tags::normalize("a\xC2\xAB", out) && !tags::normalize("a\xFF", out) && !tags::normalize("a\xE2\x80\xAE", out) &&
              out == "old", "n2-04a: punctuation, emoji, broken UTF-8 and bidi controls are no tags");
        std::string umlauts;
        for (int i = 0; i < 30; ++i) umlauts += "\xC3\xBC";
        CHECK(tags::normalize(umlauts, out) && !tags::normalize(umlauts + "a", out), "n2-04a: 30 characters, not bytes");
        CHECK(tags::normalize("a b c d e f g h i j a", out) && !tags::normalize("a b c d e f g h i j k", out), "n2-04a: 11 tags refused");
        CHECK(tags::clean("A,<,b,a,c,d,e,f,g,h,i,j,k,l") == "a,b,c,d,e,f,g,h,i,j", "n2-04a: from a file, what is no tag is dropped, 10 stay");
    }

    // Matching, counting, suggestion text, merging.
    {
        CHECK(tags::matches("dinner,kids", "#Dinner") && tags::matches("dinner,kids", "inn") && !tags::matches("dinner,kids", "#din") &&
              !tags::matches("dinner,kids", "#"), "n2-04a: '#tag' is exact, a word is a part");
        std::vector<PageBookmark> list(3);
        list[0].tags = "b,z";
        list[1].tags = "z,a";
        const auto counted = tags::count(list);
        CHECK(counted.size() == 3 && counted[0].first == "z" && counted[0].second == 2 && counted[1].first == "a" && counted[2].first == "b",
              "n2-04a: most used first, then by name");
        PageBookmark b;
        b.url = "https://p.test/";
        b.title = "Pancakes";
        CHECK(tags::suggest_title(b) == "Pancakes", "n2-04a: no tags, the title as it is");
        b.tags = "dinner,kids";
        CHECK(tags::suggest_title(b) == "Pancakes #dinner #kids", "n2-04a: tags after the title");
        b.title = std::string(512, 'x');
        const std::string label = tags::suggest_title(b);
        CHECK(label.size() == 512 && label.find(" #kids") != std::string::npos, "n2-04a: a long title is cut for its tags");
        b.title = "Pancakes";
        const auto rows = horeyeus::suggest_combined({}, {{b.url, tags::suggest_title(b)}}, "kids", 8);
        CHECK(rows.size() == 1 && rows[0].value == "https://p.test/" && rows[0].label == "Pancakes #dinner #kids",
              "n2-04a: the address bar finds it by a tag and opens the address");
        CHECK(tags::merge("a,b", "a,c", "b,d") == "c,d" && tags::merge("", "x", "y") == "x,y" && tags::merge("a", "a", "") == "",
              "n2-04a: union without what one side removed");
    }

    // TSV round trip with every mix of empty columns; an old file stays byte for byte.
    {
        const pfs::path dir = fresh("horeyeus_test_n2_04a_tsv");
        const std::string old =
            "https://a.test/\tA\t2024-01-01 10:00\n"
            "https://b.test/\tB\t2024-01-01 10:00\tWork\n"
            "https://c.test/\tC\t2024-01-01 10:00\t\tkw\n"
            "https://d.test/\tD\t2024-01-01 10:00\tHome\tdk\n";
        std::ofstream(dir / "bookmarks.tsv", std::ios::binary) << old;
        BookmarkManager bm;
        bm.init(dir.string());
        CHECK(bm.page_bookmarks().size() == 4 && bm.page_bookmarks()[3].tags.empty(), "n2-04a: an old file loads");
        CHECK(bm.move_many({"https://b.test/"}, "Work") == 1 && bm.set_tags({"https://a.test/"}, "", TagMode::Set) &&
              read(dir / "bookmarks.tsv") == old, "n2-04a: an old file is unchanged without tags");
        CHECK(!bm.set_tags({"https://nope.test/"}, "x", TagMode::Add) && !bm.set_tags({"https://a.test/"}, "a<b", TagMode::Add) &&
              read(dir / "bookmarks.tsv") == old, "n2-04a: unknown address or bad tag changes nothing");
        const std::vector<std::string> all = {"https://a.test/", "https://b.test/", "https://c.test/", "https://d.test/"};
        CHECK(bm.set_tags(all, "Dinner kids", TagMode::Add), "n2-04a: add to several");
        CHECK(read(dir / "bookmarks.tsv") ==
                  "https://a.test/\tA\t2024-01-01 10:00\t\t\tdinner,kids\n"
                  "https://b.test/\tB\t2024-01-01 10:00\tWork\t\tdinner,kids\n"
                  "https://c.test/\tC\t2024-01-01 10:00\t\tkw\tdinner,kids\n"
                  "https://d.test/\tD\t2024-01-01 10:00\tHome\tdk\tdinner,kids\n", "n2-04a: the 6th column after empty 4 and 5");
        BookmarkManager again;
        again.init(dir.string());
        CHECK(again.page_bookmarks().size() == 4 && tags_of(again, "https://c.test/") == "dinner,kids" &&
              again.page_bookmarks()[2].keyword == "kw" && again.page_bookmarks()[1].folder == "Work", "n2-04a: read back");
        CHECK(again.set_tags(all, "kids", TagMode::Remove) && tags_of(again, "https://d.test/") == "dinner", "n2-04a: remove");
        CHECK(!again.set_tags(all, "a b c d e f g h i j", TagMode::Add) && tags_of(again, "https://a.test/") == "dinner",
              "n2-04a: an eleventh tag changes no bookmark");
        CHECK(again.set_tags(all, "", TagMode::Set) && read(dir / "bookmarks.tsv") == old, "n2-04a: cleared tags give the old file again");
    }

    // Two windows.
    {
        const pfs::path dir = fresh("horeyeus_test_n2_04a_windows");
        std::ofstream(dir / "bookmarks.tsv", std::ios::binary) << "https://a.test/\tA\t2024-01-01 10:00\t\t\told,keep\n";
        BookmarkManager one, two;
        one.init(dir.string());
        two.init(dir.string());
        CHECK(one.set_tags({"https://a.test/"}, "keep,first", TagMode::Set), "n2-04a: window one replaces");
        CHECK(two.set_tags({"https://a.test/"}, "second", TagMode::Add), "n2-04a: window two adds");
        CHECK(tags_of(two, "https://a.test/") == "keep,second,first", "n2-04a: both additions, the removed tag is gone");
        CHECK(one.add_or_update_page("https://b.test/", "B") && tags_of(one, "https://a.test/") == "keep,second,first",
              "n2-04a: an unchanged window takes the tags of the file");
        CHECK(one.remove_page("https://a.test/") && one.restore_last_removed() && tags_of(one, "https://a.test/") == "keep,second,first",
              "n2-04a: undo brings the tags back");
        if (horeyeus::bookmark_backups::kAutomatic) {
            const auto kept = horeyeus::bookmark_backups::names(horeyeus::bookmark_backups::folder(dir.string()));
            CHECK(!kept.empty() && one.restore_backup(kept.back()).status == BookmarkManager::RestoreStatus::Done &&
                  tags_of(one, "https://a.test/") == "old,keep", "n2-04a: a backup holds the tags");
        }
    }

    // Import and export.
    {
        std::vector<PageBookmark> list(2);
        list[0].url = "https://a.test/?x=1&y=2";
        list[0].title = "A <\"&\"> title";
        list[0].added_at = "2024-05-06 07:08";
        list[0].tags = "dinner,\xC3\xA4pfel";
        list[1].url = "https://b.test/";
        list[1].title = "B";
        list[1].folder = "Food & <drink>";
        const std::string html = tags::export_html(list);
        CHECK(html.find("TAGS=\"dinner,\xC3\xA4pfel\"") != std::string::npos && html.find("<drink>") == std::string::npos &&
              html.find("<\"&\">") == std::string::npos, "n2-04a: TAGS written, everything escaped");
        const auto back = horeyeus::parse_netscape_bookmarks(html);
        CHECK(back.size() == 2 && back[0].url == list[0].url && back[0].title == list[0].title && back[0].added_at == list[0].added_at &&
              back[0].tags == list[0].tags && back[0].folder.empty() && back[1].folder == list[1].folder && back[1].tags.empty(),
              "n2-04a: export and import round trip");
        const auto firefox = horeyeus::parse_netscape_bookmarks("<DL><DT><A HREF=\"https://f.test/\" TAGS=\"My Food,&lt;x&gt;,K\">F</A></DL>");
        CHECK(firefox.size() == 1 && firefox[0].tags == "my,food,k", "n2-04a: the TAGS of Firefox");

        const pfs::path dir = fresh("horeyeus_test_n2_04a_import");
        BookmarkManager bm;
        bm.init(dir.string());
        bm.add_or_update_page("https://b.test/", "Mine");
        horeyeus::data_import::apply_bookmarks_html(
            html + "<DL><DT><A HREF=\"https://b.test/\" TAGS=\"other\">B</A></DL>", bm);
        CHECK(tags_of(bm, list[0].url) == list[0].tags && tags_of(bm, "https://b.test/").empty(),
              "n2-04a: import tags the new bookmarks only");
    }

    // The bulk message.
    {
        const auto ok = bulk::parse("{\"op\":\"tag\",\"urls\":[\"https://a.test/\"],\"tags\":\"#A,b\",\"mode\":\"add\"}");
        CHECK(ok && ok->op == bulk::Request::Op::Tag && ok->tags == "a,b" && ok->mode == TagMode::Add, "n2-04a: parse tag");
        CHECK(bulk::parse("{\"op\":\"tag\",\"urls\":[\"u\"],\"tags\":\"\",\"mode\":\"set\"}").has_value(), "n2-04a: set may clear");
        CHECK(!bulk::parse("{\"op\":\"tag\",\"urls\":[\"u\"],\"tags\":\"a\",\"mode\":\"add\",\"x\":1}") &&
              !bulk::parse("{\"op\":\"tag\",\"urls\":[\"u\"],\"tags\":\"a\"}") &&
              !bulk::parse("{\"op\":\"tag\",\"urls\":[\"u\"],\"tags\":\"a\",\"mode\":\"swap\"}") &&
              !bulk::parse("{\"op\":\"tag\",\"urls\":[],\"tags\":\"a\",\"mode\":\"set\"}") &&
              !bulk::parse("{\"op\":\"tag\",\"urls\":[\"u\"],\"tags\":\"\",\"mode\":\"remove\"}") &&
              !bulk::parse("{\"op\":\"tag\",\"urls\":[\"u\"],\"tags\":\"a<\",\"mode\":\"set\"}") &&
              !bulk::parse("{\"op\":\"tag\",\"urls\":[\"u\"],\"tags\":[\"a\"],\"mode\":\"set\"}"),
              "n2-04a: parse refuses extra, missing and wrong members");
        std::string many = "{\"op\":\"tag\",\"urls\":[\"u\"";
        for (int i = 0; i < 500; ++i) many += ",\"u\"";
        CHECK(!bulk::parse(many + "],\"tags\":\"a\",\"mode\":\"add\"}"), "n2-04a: 501 addresses refused");

        const pfs::path dir = fresh("horeyeus_test_n2_04a_bulk");
        BookmarkManager bm;
        bm.init(dir.string());
        bm.add_or_update_page("https://a.test/", "A");
        CHECK(bulk::apply(bm, *ok).message == "Changed the tags of 1 bookmark" && tags_of(bm, "https://a.test/") == "a,b", "n2-04a: apply");
        bulk::Request full = *ok;
        full.tags = "c,d,e,f,g,h,i,j,k";
        CHECK(bulk::apply(bm, full).message == "A bookmark can have up to 10 tags." && tags_of(bm, "https://a.test/") == "a,b",
              "n2-04a: apply names the limit");
        full.urls = {"https://nope.test/"};
        CHECK(bulk::apply(bm, full).message == "These bookmarks no longer exist", "n2-04a: apply for unknown addresses");
    }
    return 0;
}
