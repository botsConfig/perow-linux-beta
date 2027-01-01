// Tests of item n2_04b. Included by tests/test_suite.cpp after the CHECK macro.
static int run_n2_04b_tests() {
    namespace tags_page = horeyeus::bookmark_tags_page;
    const auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };
    const auto row = [](const std::string& url, const std::string& tags) {
        return horeyeus::BookmarkPageRow{url, "Title", "", "2026-12-31", "", tags};
    };
    horeyeus::UserConfig cfg;

    // ---- the stored list ----
    CHECK(tags_page::split("a,,b,a,") == std::vector<std::string>({"a", "b"}), "n2_04b: empty and repeated tags are dropped");
    CHECK(tags_page::split("a,b,c,d,e,f,g,h,i,j,k").size() == 10 && tags_page::split(std::string(121, 'x') + ",y") == std::vector<std::string>({"y"}),
          "n2_04b: at most 10 tags, none over 120 bytes");

    // ---- without tags ----
    const std::string plain = horeyeus::build_bookmarks_page_html({row("https://a.example/", "")}, cfg);
    CHECK(!has(plain, "id=\"bm-tagline\" role") && !has(plain, "<div class=\"bm-tags\">") && has(plain, "data-tags=\"\""),
          "n2_04b: no tag line and no row line when no bookmark has a tag");

    // ---- rows ----
    const std::string html = horeyeus::build_bookmarks_page_html(
        {row("https://a.example/", "dinner,kids"), row("https://b.example/", "zeta,kids"), row("https://c.example/", "work")}, cfg);
    CHECK(has(html, "data-tags=\"dinner,kids\">") &&
              has(html, "<span class=\"meta\" data-kw hidden></span><div class=\"bm-tags\"><button type=\"button\" class=\"btn btn-ghost btn-sm\" data-bm-tag=\"dinner\" "
                        "aria-label=\"Show bookmarks with the tag dinner\"><span translate=\"no\">#dinner</span></button> "),
          "n2_04b: a row carries its tags and shows them as buttons after the keyword");
    const std::string odd = horeyeus::build_bookmarks_page_html({row("https://a.example/", "\"><script>alert(1)</script>,a&b")}, cfg);
    CHECK(!has(odd, "<script>alert(1)") && has(odd, "data-tags=\"&quot;&gt;&lt;script&gt;alert(1)&lt;/script&gt;,a&amp;b\"") &&
              has(odd, "<span translate=\"no\">#a&amp;b</span>") && has(odd, "data-bm-line=\"a&amp;b\""),
          "n2_04b: tags are escaped in the row and in the line");

    // ---- the tag line ----
    const size_t line = html.find("id=\"bm-tagline\" role=\"group\" aria-label=\"Tags\">");
    const size_t kids = html.find("data-bm-line=\"kids\""), dinner = html.find("data-bm-line=\"dinner\""), work = html.find("data-bm-line=\"work\""),
                 zeta = html.find("data-bm-line=\"zeta\"");
    CHECK(line != std::string::npos && line < kids && kids < dinner && dinner < work && work < zeta && zeta < html.find("<section id=\"saved-pages\""),
          "n2_04b: the line stands above the list, most used first, then by name");
    CHECK(has(html, "aria-label=\"kids, 2 bookmarks\"><span translate=\"no\">#kids</span> <span class=\"muted\">2</span></button>") &&
              has(html, "aria-label=\"work, 1 bookmark\"") && has(html, "data-bm-all hidden>Show all bookmarks</button>") && !has(html, "data-bm-more aria"),
          "n2_04b: each tag with its count; no Show all tags up to 30");
    std::vector<std::string> many;
    for (int i = 10; i < 41; ++i) many.push_back("t" + std::to_string(i));
    const std::string long_line = tags_page::line_html(many);
    CHECK(has(long_line, "data-bm-line=\"t39\" aria-pressed=\"false\" aria-label=\"t39, 1 bookmark\"><span") &&
              has(long_line, "aria-label=\"t40, 1 bookmark\" data-extra hidden>") && has(long_line, "aria-expanded=\"false\" data-n=\"31\">Show all 31 tags</button>"),
          "n2_04b: the 31st tag waits behind Show all");

    // ---- the form and the script ----
    CHECK(has(html, "<label class=\"muted\" for=\"bm-tags\">Tags (optional)</label>") &&
              has(html, "id=\"bm-tags\" class=\"input\" type=\"text\" maxlength=\"1000\" spellcheck=\"false\" autocomplete=\"off\" aria-describedby=\"bm-tags-e bm-tags-h\">") &&
              has(html, "id=\"bm-tags-h\">Separate tags with a space or comma.</p>") && html.find("id=\"bm-kw-h\"") < html.find("id=\"bm-tags\""),
          "n2_04b: the form has a Tags field after Keyword");
    const size_t moved = html.find("post(BM_MOVE_MSG"), tagged = html.find("post(BM_TAG_MSG+':'+JSON.stringify({op:'tag',urls:[at],tags:tags,mode:'set'}))");
    CHECK(moved != std::string::npos && tagged != std::string::npos && moved < tagged && has(html, "if(newTags)post(BM_TAG_MSG"),
          "n2_04b: the form sends the tags last, and only when changed");
#if defined(__linux__)
    const bool after_bulk = html.find("const search=window.updateLibrary") < html.find("const searched=window.updateLibrary");
#else  // there is no bulk script where selecting is not drawn
    const bool after_bulk = true;
#endif
    CHECK(after_bulk &&
              html.find("const searched=window.updateLibrary") < html.find("id=\"library-empty\"") && has(html, "id=\"bm-tag-empty\" hidden>"),
          "n2_04b: the tag script comes after the bulk script and brings its nothing-found box");
    CHECK(has(html, "if(!" + horeyeus::bookmark_tags::tag_pattern_js() + ".test(t)||") && !has(html, "\\p{L}"),
          "n2_04b: the page takes the characters in a tag that the storage takes");
    return 0;
}
