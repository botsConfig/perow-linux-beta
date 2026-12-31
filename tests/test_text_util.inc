// The shared HTML escape and whitespace trim of src/text_util.hpp, checked through every older name that now forwards
// to them. The expected texts are what the separate copies returned. Included by tests/test_suite.cpp after the CHECK
// macro.
#include "../src/bookmark_form.hpp"
#include "../src/did_you_mean.hpp"
#include "../src/filter_list.hpp"
#include "../src/search_keywords.hpp"
#include "../src/search_presets.hpp"
#include "../src/startup_pages.hpp"
#include "../src/storage_page.hpp"
#include "../src/ui_sugg.hpp"
#include "../src/whats_new.hpp"

static int run_text_util_tests() {
    using namespace std::string_literals;
    struct Case { std::string in, out; };

    // ---- HTML escape ----
    const Case escapes[] = {
        {""s, ""s},
        {"plain text 123"s, "plain text 123"s},
        {"&"s, "&amp;"s},
        {"<"s, "&lt;"s},
        {">"s, "&gt;"s},
        {"\""s, "&quot;"s},
        {"'"s, "&#39;"s},
        {"<a href=\"x\" title='y'>&</a>"s, "&lt;a href=&quot;x&quot; title=&#39;y&#39;&gt;&amp;&lt;/a&gt;"s},
        {"&amp; &lt; &#39;"s, "&amp;amp; &amp;lt; &amp;#39;"s},
        {"Sta\xC5\xBE" "en\xC3\xA9 \xE2\x80\x94 \xF0\x9F\x99\x82 <"s, "Sta\xC5\xBE" "en\xC3\xA9 \xE2\x80\x94 \xF0\x9F\x99\x82 &lt;"s},
        {"a\t\r\n\f\v\x01\x1f\x7f" "b"s, "a\t\r\n\f\v\x01\x1f\x7f" "b"s},
        {"a\0<b"s, "a\0&lt;b"s},
        {"\xff\x80 &"s, "\xff\x80 &amp;"s},
    };
    for (const Case& c : escapes) {
        CHECK(horeyeus::html_escape(c.in) == c.out, "text_util: html_escape");
        CHECK(horeyeus::extra_html_escape(c.in) == c.out, "text_util: extra_html_escape");
        CHECK(horeyeus::did_you_mean_detail::escape(c.in) == c.out, "text_util: did you mean escape");
        CHECK(horeyeus::community_escape(c.in) == c.out, "text_util: community_escape");
        CHECK(horeyeus::storage_page::detail::esc(c.in) == c.out, "text_util: storage page escape");
        CHECK(horeyeus::startup_pages::detail::escape(c.in) == c.out, "text_util: start-up pages escape");
        CHECK(horeyeus::whats_new::detail::esc(c.in) == c.out, "text_util: what's new escape");
    }

    {   // the escaper of the history export is private, so it is checked in the exported file
        horeyeus::PrivacyManager privacy;
        privacy.record_history("https://e.example/?a=1&b=<2>\"'\xC3\xA9&amp;");
        privacy.record_history("data:<&>\"'\t\x01");
        const std::string html = privacy.export_history_html();
        const std::string web = "https://e.example/?a=1&amp;b=&lt;2&gt;&quot;&#39;\xC3\xA9&amp;amp;";
        CHECK(html.find("<li><a href=\"" + web + "\" rel=\"noreferrer\">" + web + "</a>") != std::string::npos, "text_util: history export link");
        CHECK(html.find("<li>data:&lt;&amp;&gt;&quot;&#39;\t\x01") != std::string::npos, "text_util: history export text");
    }

    {   // the host of an own search address (the characters a usable address can carry)
        horeyeus::UserConfig cfg;
        cfg.custom_search_url = "https://name:pw@a&amp;b.example/s?q=%s";
        CHECK(horeyeus::search_presets::own_host_html(cfg) == "a&amp;amp;b.example", "text_util: own search host");
        cfg.custom_search_url.clear();
        CHECK(horeyeus::search_presets::own_host_html(cfg).empty(), "text_util: no own search host");
    }

    // ---- trim of space, tab, CR, LF, form feed and vertical tab ----
    const Case trims[] = {
        {""s, ""s},
        {" "s, ""s},
        {" \t\r\n\f\v"s, ""s},
        {"a"s, "a"s},
        {" \t\r\n\f\va b \t c\v\f\n\r\t "s, "a b \t c"s},
        {"  \"'<&>'\"  "s, "\"'<&>'\""s},
        {" &amp; "s, "&amp;"s},
        {" \xC5\xBE \xF0\x9F\x99\x82 "s, "\xC5\xBE \xF0\x9F\x99\x82"s},
        {"\xC2\xA0x\xC2\xA0"s, "\xC2\xA0x\xC2\xA0"s},       // no-break space stays
        {"\x85x\xa0"s, "\x85x\xa0"s},
        {"\x01 x \x1f"s, "\x01 x \x1f"s},                    // other control characters stay
        {"\x1c\x7f"s, "\x1c\x7f"s},
        {" \0 "s, "\0"s},
        {"\0 a \0"s, "\0 a \0"s},
    };
    for (const Case& c : trims) {
        CHECK(horeyeus::bookmark_form::trimmed(c.in) == c.out, "text_util: bookmark form trim");
        CHECK(horeyeus::filter_list_detail::trim(c.in) == c.out, "text_util: filter list trim");
        CHECK(horeyeus::search_keywords_detail::trim(c.in) == c.out, "text_util: search keyword trim");
        CHECK(horeyeus::startup_pages::detail::trim(c.in) == c.out, "text_util: start-up pages trim");
        CHECK(horeyeus::sugg_trim(c.in) == c.out, "text_util: suggestion trim");
    }
    return 0;
}
