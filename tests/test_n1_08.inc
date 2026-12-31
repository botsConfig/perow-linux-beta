// Tests of item n1_08 (find: the list of all matches). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/find_list.hpp"
#include "../src/keybinds.hpp"
#include "../src/shortcut_groups.hpp"

static int run_n1_08_tests() {
    namespace fl = horeyeus::find_list;
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };

    // The search text goes into the script quoted only.
    fl::Options o;
    const std::string hostile = "a\"b'\\c\nd\r</script>";
    const std::string script = fl::search_script(hostile, o);
    CHECK(has(script, "\"a\\\"b'\\\\c\\nd\\r\\u003c/script\\u003e\""));
    CHECK(!has(script, "</script>"));
    CHECK(!has(script, hostile));
    CHECK(has(script, "{cs:false,ww:false,acc:false,re:false})"));
    o.match_case = o.whole_words = o.ignore_accents = o.pattern = true;
    CHECK(has(fl::search_script("x", o), "{cs:true,ww:true,acc:true,re:true})"));
    CHECK(!has(script, "CSS.highlights"));
    CHECK(has(fl::go_script(7), "}))(7)"));

    // Patterns that are not run at all.
    CHECK(fl::refuse(std::string(201, 'a')) == fl::kTooSlow);
    CHECK(fl::refuse(std::string(200, 'a')).empty());
    std::string accented;
    for (int i = 0; i < 200; ++i) accented += "\xC3\xA9";  // characters count, not bytes
    CHECK(fl::refuse(accented).empty());
    for (const char* bad : {"(a+)+", "(a*)*", "(?:\\d+)*x", "((a+)b)+", "(a+){2,}", "(a{1,3}){5}", "(.*,)+", "(a)\\1",
                            "(?<n>a)\\k<n>", "([a-z]+)*$", "((ab)*)+?"})
        CHECK(fl::refuse(bad) == fl::kTooSlow);
    for (const char* fine : {"\\d{4}-\\d\\d-\\d\\d", "(ab)+", "(a+)", "(a+)?", "(a{3})+", "(\\d{4}-)+", "[(a+)]+", "\\(a+\\)+",
                             "(cat|dog)+", "a+b+c*", "\\p{L}+", "(\\p{Lu}x)+", "(", "a{,}", "[\\1]", "(colou?r)+"})
        CHECK(fl::refuse(fine).empty());

    // The answer of the page is untrusted.
    for (const char* wrong : {"", "gone", "[1,2]", "{\"rows\":", "null", "\"text\""}) {
        CHECK(fl::parse(wrong).error == fl::kUnsearchable);
        CHECK(fl::parse(wrong).rows.empty());
    }
    CHECK(fl::parse(std::string(fl::kMaxReplyBytes + 1, ' ')).error == fl::kUnsearchable);
    CHECK(fl::parse(std::string(100, '[')).error == fl::kUnsearchable);
    CHECK(fl::parse("{}").error.empty() && fl::parse("{}").total == 0);
    std::string many = "{\"total\":1204,\"rows\":[";
    for (int i = 0; i < 700; ++i) many += std::string(i ? "," : "") + "{\"before\":\"b\",\"match\":\"m\",\"after\":\"a\"}";
    many += "]}";
    const fl::Result big = fl::parse(many);
    CHECK(big.rows.size() == 500 && big.total == 1204);
    CHECK(big.rows[499].index == 499);
    const std::string longer(5000, 'x');
    const fl::Result cut = fl::parse("{\"rows\":[{\"before\":\"" + longer + "END\",\"match\":\"" + longer + "\",\"after\":\"START" +
                                     longer + "\",\"heading\":\"" + longer + "\"}]}");
    CHECK(cut.rows.size() == 1 && cut.rows[0].before.size() == 200 && cut.rows[0].match.size() == 200);
    CHECK(cut.rows[0].after.size() == 200 && cut.rows[0].heading.size() == 200);
    CHECK(has(cut.rows[0].before, "END") && cut.rows[0].after.rfind("START", 0) == 0);
    const fl::Result odd = fl::parse("{\"total\":-5,\"rows\":[7,{\"match\":\"a\\u0000b\\u001bc\\nd\\u0085e\",\"before\":3}]}");
    CHECK(odd.rows.size() == 1 && odd.rows[0].match == "abc de" && odd.rows[0].before.empty() && odd.total == 1);
    CHECK(fl::parse("{\"total\":1e300}").total == 100000000);
    CHECK(fl::parse("{\"rows\":{},\"frames\":true,\"stopped\":true}").frames);
    CHECK(fl::parse("{\"error\":\"Invalid regular expression: missing )\"}").error == "This pattern is not complete: missing )");
    CHECK(fl::parse("{\"error\":\"This page cannot be searched.\"}").error == fl::kUnsearchable);
    fl::Row row;
    row.before = "<i>&";
    row.match = "\"m'";
    row.after = "</b>";
    CHECK(fl::markup(row) == "&lt;i&gt;&amp;<b>&quot;m&#39;</b>&lt;/b&gt;");

    // The line above the list.
    const auto titled = [](int shown, int total, bool stopped, bool frames) {
        fl::Result r;
        r.rows.resize(static_cast<size_t>(shown));
        r.total = total;
        r.stopped = stopped;
        r.frames = frames;
        return fl::title(r);
    };
    CHECK(titled(0, 0, false, false) == "No matches");
    CHECK(titled(1, 1, false, false) == "1 match");
    CHECK(titled(57, 57, false, false) == "57 matches");
    CHECK(titled(500, 1204, false, false) == "First 500 of 1,204 matches");
    CHECK(titled(31, 31, true, false) == "Stopped after 300 ms. First 31 matches.");
    CHECK(titled(57, 57, false, true) == "57 matches. Text in frames is not listed.");
    CHECK(titled(31, 31, true, true) == "Stopped after 300 ms. First 31 matches. Text in frames is not listed.");
    fl::Result wrong_pattern;
    wrong_pattern.error = fl::kTooSlow;
    CHECK(fl::title(wrong_pattern) == fl::kTooSlow);
    fl::Result two;
    two.rows.resize(2);
    two.rows[0].match = "cat";
    two.rows[0].before = "a ";
    two.rows[1].match = "Cat";
    CHECK(fl::copy_text(two) == "cat\nCat");

    // Walking through the lines goes round at both ends.
    CHECK(fl::step(-1, 4, false) == 0);
    CHECK(fl::step(-1, 4, true) == 3);
    CHECK(fl::step(0, 4, false) == 1);
    CHECK(fl::step(3, 4, false) == 0);
    CHECK(fl::step(0, 4, true) == 3);
    CHECK(fl::step(9, 4, false) == 0);
    CHECK(fl::step(0, 0, false) == -1);

#if defined(__linux__)
    // The new action: its key is used by nothing else and it stands in a group.
    int with_key = 0;
    bool found = false;
    for (const auto& a : horeyeus::keybinds::actions()) {
        if (std::string(a.id) == "find_list") found = a.defaults == std::vector<std::string>{"ctrl+alt+j"};
        for (const auto& k : a.defaults) with_key += k == "ctrl+alt+j";
    }
    CHECK(found);
    CHECK(with_key == 1);
    CHECK(std::string(horeyeus::shortcut_groups::group_of("find_list")) == "On the page");
#endif
    return 0;
}
