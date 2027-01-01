// Tests of item r211_07a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/page_style.hpp"
#if defined(__linux__)
#include "../src/gtk_theme_css.hpp"
#endif
#include "../src/suggest_look_api.hpp"

static int run_r211_07a_tests() {
    using horeyeus::SuggestKind;
    using horeyeus::Suggestion;
    namespace look = horeyeus::suggest_look;

    // ---- markup ----
    CHECK(look::markup("<b>x</b>", "x") == "&lt;b&gt;<b>x</b>&lt;/b&gt;", "07a: a title's own tags are shown as text");
    CHECK(look::markup("a&b \"c\" 'd'", "") == "a&amp;b &quot;c&quot; &#39;d&#39;", "07a: everything is escaped");
    CHECK(look::markup("a&b", "amp") == "a&amp;b", "07a: no match inside an escaped character");
    CHECK(look::markup("abc", "ab bc") == "<b>abc</b>", "07a: overlapping words give one mark");
    CHECK(look::markup("The Rust Book, rust", "RUST book") == "The <b>Rust</b> <b>Book</b>, <b>rust</b>",
          "07a: every word, every place, any case");
    CHECK(look::markup("\xC3\x9C""ber \xD0\x9C\xD0\xB8\xD1\x80 cafe", "\xC3\xBC \xD0\xBC\xD0\xB8\xD1\x80 caf\xC3\xA9") ==
              "<b>\xC3\x9C</b>ber <b>\xD0\x9C\xD0\xB8\xD1\x80</b> cafe",
          "07a: accented and Cyrillic letters in any case, but not without their accents");
    CHECK(look::markup("plain", "") == "plain" && look::markup("plain", "   ") == "plain", "07a: nothing typed, nothing bold");
    CHECK(look::markup("a\xE2\x80\xAE" "b\x01" "c\xD8\x9C" "d\xE2\x80\xA8" "e\nf", "") == "ab cd e f",
          "07a: control and direction characters and line breaks are removed");
    CHECK(look::markup("a\xFF" "b", "b") == "a\xEF\xBF\xBD<b>b</b>", "07a: a broken byte is replaced");
    const std::string longer = look::markup(std::string(10000, 'a'), "a");
    CHECK(longer.size() < 2100 && longer.rfind("<b>aaa", 0) == 0 && longer.find("</b>") != std::string::npos,
          "07a: a very long title is cut");

    // ---- the two parts of a row ----
    const auto page = [](const std::string& url) { return Suggestion{SuggestKind::Page, url, url}; };
    look::Text t = look::text(page("https://www.example.org/a"), "");
    CHECK(t.title.empty() && t.address == "example.org/a" && t.tooltip == "https://www.example.org/a",
          "07a: without a title only the address, without https and www");
    t = look::text(page("http://www.example.org/"), "A title");
    CHECK(t.title == "A title" && t.address == "http://example.org/", "07a: http stays, the known title stands in front");
    CHECK(look::text(page("https://example.org:8443/x?q=1#f"), "").address == "example.org:8443/x?q=1#f", "07a: the port stays");
    CHECK(look::text(page("https://google.com:pw@evil.example/x"), "").address == "evil.example/x", "07a: no user name in the address");
    CHECK(look::text(page("https://example.org/@me"), "").address == "example.org/@me", "07a: an @ in the path stays");
    CHECK(look::text(page("https://www.xn--bcher-kva.example/"), "").address == "xn--bcher-kva.example/", "07a: punycode stays");
    CHECK(look::text(page("https://www.com/"), "").address == "www.com/", "07a: www.com is a website");
    CHECK(look::text(page("perow://settings/"), "Settings").address == "perow://settings/", "07a: other addresses stay whole");
    t = look::text(Suggestion{SuggestKind::Bookmark, "Saved <b>", "https://a.example/"}, "Page title");
    CHECK(t.title == "Saved <b>" && t.address == "a.example/", "07a: a bookmark keeps its own title, as plain text");
    t = look::text(Suggestion{SuggestKind::Bookmark, "https://a.example/", "https://a.example/"}, "Page title");
    CHECK(t.title == "Page title", "07a: an untitled bookmark takes the known title");
    const std::string long_url = "https://a.example/" + std::string(900, 'p');
    t = look::text(Suggestion{SuggestKind::Page, long_url.substr(0, 300), long_url}, "");
    CHECK(t.title.empty(), "07a: a cut address is no title");
    CHECK(look::text(page("https://a.example/"), "https://a.example/").title.empty(), "07a: an address is not shown twice");
    t = look::text(Suggestion{SuggestKind::Past, "rust lang", "rust lang"}, "");
    CHECK(t.title == "rust lang" && t.address.empty() && t.tooltip.empty(), "07a: a past search keeps its one text");

    // ---- the engines under the list ----
    horeyeus::UserConfig cfg;
    std::vector<look::Engine> e = look::engines(cfg, "  rust ");
    CHECK(e.size() == 5 && e[0].name == "Wikipedia" && e[0].value == "w rust" && e[1].name == "DuckDuckGo" &&
              e[2].name == "Brave Search" && e[3].name == "Startpage" && e[4].name == "GitHub search" && e[4].value == "gh rust",
          "07a: the first five keywords of the user, in their order");
    CHECK(look::engines(cfg, "rust book").size() == 5 && look::engines(cfg, "std::vector").size() == 5 &&
              look::engines(cfg, "w").size() == 5 && look::engines(cfg, "note: buy milk").size() == 5,
          "07a: words are searched for");
    for (const char* none : {"", "   ", "example.org", "https:", "perow:", "https://a.example/x", "127.0.0.1:8765/",
                             "localhost:8080", "w rust", "?w rust", "@history rust", " @bookmarks x", "@tabs "})
        CHECK(look::engines(cfg, none).empty(), std::string("07a: no engine line for '") + none + "'");
    cfg.search_keywords = "x|A very long name of a search engine|https://x.example/?q=%s;y||https://y.example/?q=%s";
    e = look::engines(cfg, "rust");
    CHECK(e.size() == 2 && e[0].name == "A very long name of\xE2\x80\xA6" && e[0].value == "x rust" && e[1].name == "y",
          "07a: own keywords, a long name cut after 20 characters");
    CHECK(look::engines(cfg, "w rust").size() == 2 && look::engines(cfg, "x rust").empty(),
          "07a: only a keyword of the user hides the line");

    // ---- the look ----
#if defined(__linux__)  // the style sheet of the GTK window
    const std::string css = horeyeus::build_theme_css(horeyeus::UserConfig{});
    const size_t line = css.find(".suggest-engine.suggest-sel {");
    CHECK(css.find(".suggest-engines.with-rows {") != std::string::npos && line != std::string::npos &&
              line < css.find(".suggest-row.suggest-sel .icon-sm"),
          "07a: the engine line has its rules, before the accent of the chosen row");
#endif
    return 0;
}
