// Tests of item n1_05a. Included by tests/test_suite.cpp after the CHECK macro.
// Highlights: the key of an address, the file, the limits, the scripts, the page and the Markdown export.
#include "../src/highlights_api.hpp"

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static std::string n1_05a_slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static horeyeus::highlights::Mark n1_05a_mark(const std::string& id, const std::string& url, const std::string& text, int64_t at = 100) {
    horeyeus::highlights::Mark m;
    m.id = id;
    m.url = url;
    m.text = text;
    m.at = at;
    return m;
}

static int run_n1_05a_tests() {
    namespace hl = horeyeus::highlights;
    const auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };
    std::error_code ec;

    // ---- the address ----
    CHECK(hl::page_key("https://example.org/a?x=1#part") == "https://example.org/a?x=1", "n1-05a: the address without its # part");
    CHECK(hl::page_key("https://example.org/a?utm_source=n&x=1&fbclid=2#p") == "https://example.org/a?x=1", "n1-05a: without tracking tags");
    CHECK(hl::page_key("http://user:pw@example.org/a") == "http://example.org/a", "n1-05a: without a user name and password");
    CHECK(hl::page_key("perow://home/").empty() && hl::page_key("goudp://room/").empty() && hl::page_key("file:///x/a.html").empty() &&
              hl::page_key("about:blank").empty() && hl::page_key("https://").empty() && hl::page_key("https://a.example/x y").empty() &&
              hl::page_key("https://a.example/" + std::string(5000, 'a')).empty(),
          "n1-05a: nothing is kept for built-in pages, goudp, files and broken addresses");

    // ---- the file ----
    const fs::path dir = test_tmp_path("n1-05a-store");
    fs::remove_all(dir, ec);
    const std::string d = dir.string();
    CHECK(hl::readable(d) && hl::read(d).empty(), "n1-05a: no file is an empty list that can be read");
    {
        hl::Mark m = n1_05a_mark("a", "https://example.org/a#top", "  one\ttwo \n\n three\\n  ");
        m.title = "A\ttitle\nof two lines";
        m.before = "0123456789012345678901234567890123456789 ";
        m.after = " after\n\nit 0123456789012345678901234567890123456789";
        m.note = "first\tline\r\nsecond \\t line";
        CHECK(hl::add(d, m).empty(), "n1-05a: a highlight is stored");
        const std::vector<hl::Mark> got = hl::read(d);
        CHECK(got.size() == 1 && got[0].id == "a" && got[0].url == "https://example.org/a" && got[0].at == 100 && got[0].color == "yellow" &&
                  !got[0].missing,
              "n1-05a: id, address, date and colour come back");
        CHECK(got.size() == 1 && got[0].text == "one two three\\n" && got[0].title == "A title of two lines",
              "n1-05a: line breaks and runs of spaces become one space");
        CHECK(got.size() == 1 && got[0].before == "9012345678901234567890123456789 " && got[0].after == " after it 0123456789012345678901",
              "n1-05a: 32 characters before and after, the space beside the text kept");
        CHECK(got.size() == 1 && got[0].note == "first\tline\nsecond \\t line", "n1-05a: a note keeps tabs, lines and backslashes");
#if !defined(_WIN32)
        CHECK((fs::status(dir / "highlights.tsv").permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none,
              "n1-05a: the file is for its owner only");
#endif
        const std::string nbsp = "x\xC2\xA0\xE2\x80\xA8y\xFF";
        CHECK(hl::add(d, n1_05a_mark("", "https://example.org/b", nbsp, 0)).empty(), "n1-05a: a mark without id and date");
        const std::vector<hl::Mark> two = hl::read(d);
        CHECK(two.size() == 2 && two[1].id.size() == 16 && two[1].at > 0 && two[1].text == "x y\xEF\xBF\xBD",
              "n1-05a: id and date are filled in, the text is valid UTF-8");
    }
    CHECK(hl::add(d, n1_05a_mark("n", "perow://notes/", "x")) == "Highlights are not kept for this page." &&
              hl::add(d, n1_05a_mark("n", "https://example.org/", " \n ")) == "Select some text first.",
          "n1-05a: nothing to store says why");

    // ---- changing, deleting, broken lines ----
    {
        std::ofstream out(dir / "highlights.tsv", std::ios::binary | std::ios::app);
        out << "not a highlight\nz\tnotatime\tyellow\t0\thttps://z.example/\t\tt\t\t\t\n";
    }
    CHECK(hl::read(d).size() == 2, "n1-05a: a line that cannot be read is not shown");
    CHECK(hl::change(d, "a", "color", "green").empty() && hl::change(d, "a", "note", "new\nnote").empty() &&
              hl::change(d, "a", "missing", "1").empty(),
          "n1-05a: colour, note and the missing mark can be changed");
    CHECK(hl::read(d)[0].color == "green" && hl::read(d)[0].note == "new\nnote" && hl::read(d)[0].missing, "n1-05a: the changes are stored");
    CHECK(!hl::change(d, "a", "color", "red").empty() && !hl::change(d, "a", "url", "x").empty() && !hl::change(d, "none", "note", "x").empty() &&
              hl::read(d)[0].color == "green",
          "n1-05a: an unknown colour, field or id is refused");
    CHECK(has(n1_05a_slurp(dir / "highlights.tsv"), "not a highlight\nz\tnotatime"), "n1-05a: unreadable lines are written back");
    // Two windows: each change starts from the file, so neither loses the other's entry.
    CHECK(hl::add(d, n1_05a_mark("w2", "https://two.example/", "from the second window")).empty() &&
              hl::change(d, "a", "note", "from the first window").empty() && hl::read(d).size() == 3,
          "n1-05a: two writers keep both");
    CHECK(hl::add(d, n1_05a_mark("w2", "https://two.example/", "again", 7)).empty() && hl::read(d).size() == 3 && hl::read(d)[2].text == "again",
          "n1-05a: the same id takes its place");
    CHECK(hl::remove(d, "w2") && !hl::remove(d, "w2") && hl::read(d).size() == 2, "n1-05a: one is deleted by its id");
    CHECK(hl::add(d, n1_05a_mark("w2", "https://two.example/", "again", 7)).empty() && hl::read(d)[2].at == 7, "n1-05a: undo keeps id and date");
    CHECK(hl::remove(d, "*") && hl::read(d).empty() && n1_05a_slurp(dir / "highlights.tsv").empty(), "n1-05a: delete all empties the file");

    // ---- forgetting a site ----
    CHECK(hl::add(d, n1_05a_mark("1", "https://www.site.example/a", "x")).empty() &&
              hl::add(d, n1_05a_mark("2", "http://deep.sub.site.example:8080/b", "x")).empty() &&
              hl::add(d, n1_05a_mark("3", "https://othersite.example/", "x")).empty() &&
              hl::add(d, n1_05a_mark("4", "https://site.example.net/", "x")).empty(),
          "n1-05a: four sites");
    CHECK(hl::forget_host(d, "site.example") == 2, "n1-05a: a site with its subdomains");
    CHECK(hl::read(d).size() == 2 && hl::read(d)[0].id == "3" && hl::read(d)[1].id == "4", "n1-05a: look-alike names stay");
    CHECK(hl::forget_host(d, "") == 0 && hl::forget_host(d, "ersite.example") == 0, "n1-05a: neither an empty name nor the end of a word");

    // ---- limits ----
    CHECK(hl::add(d, n1_05a_mark("long", "https://l.example/", std::string(2001, 'a'))) ==
              "Not highlighted: one highlight can hold 2000 characters at most.",
          "n1-05a: more than 2000 characters");
    {
        std::string wide;
        for (int i = 0; i < 2000; ++i) wide += "\xC3\xA9";
        CHECK(hl::add(d, n1_05a_mark("wide", "https://l.example/", wide)).empty(), "n1-05a: 2000 characters, not bytes");
    }
    CHECK(hl::change(d, "wide", "note", std::string(1001, 'n')) == "A note can hold 1000 characters at most." &&
              hl::change(d, "wide", "note", std::string(1000, 'n')).empty(),
          "n1-05a: 1000 characters in a note");
    {
        std::string lines;
        const auto line = [](int i, const std::string& url) {
            return "i" + std::to_string(i) + "\t5\tyellow\t0\t" + url + "\t\ttext\t\t\t\n";
        };
        for (int i = 0; i < 200; ++i) lines += line(i, "https://full.example/");
        std::ofstream(dir / "highlights.tsv", std::ios::binary | std::ios::trunc) << lines;
        CHECK(hl::add(d, n1_05a_mark("more", "https://full.example/#x", "x")) == "This page has 200 highlights, the most one page can have.",
              "n1-05a: 200 on one page");
        CHECK(hl::add(d, n1_05a_mark("i0", "https://full.example/", "replaced")).empty(), "n1-05a: a full page still takes a known id");
        for (int i = 200; i < 5000; ++i) lines += line(i, "https://p" + std::to_string(i / 100) + ".example/");
        std::ofstream(dir / "highlights.tsv", std::ios::binary | std::ios::trunc) << lines;
        CHECK(hl::add(d, n1_05a_mark("more", "https://new.example/", "x")) ==
                  "You have 5000 highlights, the most PEROW keeps. Delete some to add more." && hl::read(d).size() == 5000,
              "n1-05a: 5000 in all");
    }

    // ---- a file that cannot be read (a folder in its place) ----
    {
        const fs::path bad = test_tmp_path("n1-05a-bad");
        fs::remove_all(bad, ec);
        fs::create_directories(bad / "highlights.tsv" / "inside", ec);
        const std::string b = bad.string();
        CHECK(!hl::readable(b) && hl::read(b).empty(), "n1-05a: it is reported, not read as empty");
        CHECK(hl::add(b, n1_05a_mark("a", "https://a.example/", "x")) == "Your highlights could not be read. Nothing was changed." &&
                  hl::change(b, "a", "note", "x") == "Your highlights could not be read. Nothing was changed.",
              "n1-05a: add and change say so");
        CHECK(!hl::remove(b, "*") && !hl::remove(b, "a") && hl::forget_host(b, "a.example") == 0 && fs::is_directory(bad / "highlights.tsv" / "inside"),
              "n1-05a: nothing is written over it");
        fs::remove_all(bad, ec);
    }

    // ---- scripts and style ----
    {
        hl::Mark m = n1_05a_mark("id1", "https://a.example/", "</script><b>\"quoted\"\\");
        m.before = "x\xE2\x80\xA8y";
        m.note = "SECRETNOTE";
        m.color = "pink\"};alert(1);//";
        const std::string js = hl::show_script({m}, "id1\"</");
        CHECK(!has(js, "</script>") && has(js, "t:\"\\u003c/script\\u003e") && has(js, "b:\"x\\u2028y\""), "n1-05a: the page's text is data only");
        CHECK(!has(js, "SECRETNOTE") && has(js, "n:1}"), "n1-05a: the note never enters the page");
        CHECK(!has(js, "alert(1)") && has(js, "c:\"yellow\"") && has(js, "GO=\"id1\\\"\\u003c/\""), "n1-05a: colour and id are escaped");
        CHECK(has(js, "CSS.highlights.set(") && has(js, "JSON.stringify(miss)") && has(js, "createTreeWalker"), "n1-05a: the script colours");
        const std::string sel = hl::selection_script();
        CHECK(has(sel, "getSelection()") && has(sel, "createTreeWalker") && has(sel, "JSON.stringify({text:") && has(sel, "a-32"),
              "n1-05a: the selection with its surroundings");
        const std::string css = hl::style_sheet();
        CHECK(has(css, "::highlight(perow-yellow){background-color:#FFE066;color:#1B1B1F}") && has(css, "#A8E6A1") && has(css, "#A9D3FF") &&
                  has(css, "#FFB8D2") && has(css, "::highlight(perow-note){text-decoration:underline}"),
              "n1-05a: the colours");
    }

    // ---- the page ----
    horeyeus::UserConfig cfg;
    {
        const std::string none = hl::page_html(cfg, {}, "", true);
        CHECK(has(none, "No highlights yet") && has(none, "press " + horeyeus::shortcut_text("Ctrl+Alt+G")) && !has(none, "id=\"hl-q\"") && !has(none, "id=\"hl-export\">"),
              "n1-05a: the empty page");
        const std::string broken = hl::page_html(cfg, {}, "", false);
        CHECK(has(broken, "Your highlights could not be read") && has(broken, "The file is still on this computer. Nothing was deleted.") &&
                  !has(broken, "No highlights yet") && !has(broken, "id=\"hl-export\">"),
              "n1-05a: a file that cannot be read is not called empty");

        hl::Mark old = n1_05a_mark("o1", "https://example.org/path?q=1", "<img src=x onerror=alert(1)>", 10);
        old.title = "Old <Title>";
        old.note = "\n</textarea><script>bad()</script>";
        old.missing = true;
        hl::Mark newer = n1_05a_mark("o2", "https://new.example/", "newer text", 20);
        newer.color = "blue";
        const std::string page = hl::page_html(cfg, {old, newer}, "o1", true);
        CHECK(!has(page, "<img src=x") && !has(page, "<script>bad()") && !has(page, "Old <Title>") && has(page, "Old &lt;Title&gt;"),
              "n1-05a: page text, title and note are escaped");
        CHECK(has(page, "aria-label=\"Note\">\n\n&lt;/textarea&gt;"), "n1-05a: a note keeps its first line break");
        CHECK(page.find("new.example") < page.find("example.org/path</span>, <span class=\"hl-pn\">1 highlight<"), "n1-05a: newest page first");
        CHECK(has(page, "data-open=\"o1\"") && has(page, ">2 highlights</span>") && has(page, "Not found on the page any more</span>") &&
                  has(page, "<mark class=\"hl-blue\">newer text</mark>") && has(page, "value=\"blue\" checked") &&
                  has(page, "aria-label=\"Delete: newer text\"") && has(page, "Delete all 2 highlights and their notes? This cannot be undone.") &&
                  has(page, "id=\"hl-export\">Export") && has(page, "Show 100 more"),
              "n1-05a: the entries");
        size_t posted = 0;
        for (const auto& name : horeyeus::page_messages::posted_by(page)) {
            ++posted;
            CHECK(horeyeus::page_messages::find(name) != nullptr, "n1-05a: the page posts only listed names: " + name);
        }
        CHECK(posted == 7, "n1-05a: the page posts seven messages");
    }

    // ---- Markdown ----
    {
        hl::Mark m = n1_05a_mark("m", "https://a.example/x", "# <b>not</b> [a](link) `code`", 1767178800);
        m.title = "Title *here*";
        m.note = "- not a list\n1. nor this\nplain.";
        const std::string md = hl::markdown({m});
        CHECK(md.rfind("# Highlights\n", 0) == 0 && has(md, "## Title \\*here\\*\n\n<https://a.example/x>\n"), "n1-05a: heading and address");
        CHECK(has(md, "> \\# \\<b\\>not\\</b\\> \\[a\\](link) \\`code\\`\n"), "n1-05a: no markup from a page");
        CHECK(has(md, "\n\\- not a list\n1\\. nor this\nplain.\n") && has(md, "*yellow, 20"), "n1-05a: the note, colour and date");
    }

    // ---- the shared lists ----
    {
        namespace kb = horeyeus::keybinds;
        const kb::Action* a = kb::find_action("highlight");
        CHECK(a && std::string(a->label) == "Highlight the selected text" &&
                  std::string(horeyeus::shortcut_groups::group_of("highlight")) == "On the page",
              "n1-05a: the action and its group");
        bool listed = false;
        for (const auto& p : horeyeus::internal_pages()) listed = listed || std::string(p.host) == "highlights";
#if defined(__linux__) || defined(_WIN32)
        CHECK(listed, "n1-05a: the page is known by name");
#endif
        const fs::path data = test_tmp_path("n1-05a-storage");
        fs::remove_all(data, ec);
        CHECK(hl::add(data.string(), n1_05a_mark("1", "https://a.example/", "x")).empty() &&
                  hl::add(data.string(), n1_05a_mark("2", "https://a.example/", "y")).empty(),
              "n1-05a: two for the storage page");
        const horeyeus::storage_page::Measured measured = horeyeus::storage_page::measure(data.string());
        CHECK(measured.of("highlights").files == 1 && measured.of("highlights").entries == 2 && measured.of("other").files == 0,
              "n1-05a: Stored on this computer counts the highlights");
        CHECK(horeyeus::page_messages::find("highlight-undo:") && horeyeus::page_messages::find("highlight-delete-all"),
              "n1-05a: the messages are listed");
        fs::remove_all(data, ec);
    }
    fs::remove_all(dir, ec);
    return 0;
}
