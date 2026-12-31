// Tests of item n1_09a. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/notice_rule.hpp"

static int run_n1_09a_tests() {
    using horeyeus::Perm;
    using horeyeus::notice_allowed;
    // Every combination of the stored choice, a one-time Allow and the default "Never".
    struct Case { Perm stored; bool now, never, shows; const char* name; };
    const Case cases[] = {
        {Perm::Ask, false, false, false, "Ask, not allowed"},
        {Perm::Ask, false, true, false, "Ask, not allowed, default Never"},
        {Perm::Ask, true, false, true, "Ask, allowed once"},
        {Perm::Ask, true, true, false, "Ask, allowed once, default Never"},
        {Perm::Allow, false, false, true, "Allow"},
        {Perm::Allow, false, true, true, "Allow, default Never (the site's own Allow counts more)"},
        {Perm::Allow, true, false, true, "Allow, allowed once"},
        {Perm::Allow, true, true, true, "Allow, allowed once, default Never"},
        {Perm::Block, false, false, false, "Block"},
        {Perm::Block, false, true, false, "Block, default Never"},
        {Perm::Block, true, false, false, "Block after a one-time Allow"},
        {Perm::Block, true, true, false, "Block, allowed once, default Never"},
    };
    for (const auto& c : cases)
        CHECK(notice_allowed(c.stored, c.now, c.never) == c.shows, std::string("notification rule: ") + c.name);

    // Order: allowed once, Block, Ask, allowed once. Views 1 and 2 show the same site.
    std::set<std::pair<int, std::string>> once{{1, "a.test"}, {2, "a.test"}, {1, "b.test"}};
    Perm stored = Perm::Ask;
    const auto shows = [&](int view) { return notice_allowed(stored, once.count({view, "a.test"}) != 0, false); };
    CHECK(shows(1) && shows(2), "allowed once: the notification shows");
    stored = Perm::Block;
    CHECK(!shows(1) && !shows(2), "Block wins over the one-time Allow at once");
    horeyeus::notice_end_once(once, [](const std::string& h) { return h == "a.test"; });
    stored = Perm::Ask;
    CHECK(!shows(1) && !shows(2), "Ask after Block: the old one-time Allow does not come back");
    CHECK(once.size() == 1 && once.count({1, "b.test"}) == 1, "other sites keep their one-time Allow");
    once.insert({1, "a.test"});
    CHECK(shows(1) && !shows(2), "allowed once again: only that page");

    // Default "Never" saved by another window: read from the file that window wrote.
    const std::string file = test_tmp_path("n1_09a_config.ini").string();
    horeyeus::UserConfig other;
    other.permission_defaults = "location,notifications";
    other.save(file);
    std::ifstream in(file);
    std::stringstream text;
    text << in.rdbuf();
    CHECK(horeyeus::notice_never_in(text.str()), "default Never of another window is read from its settings file");
    CHECK(!horeyeus::notice_never_in("permission_defaults=location,camera\n"), "Never for other kinds only");
    CHECK(!horeyeus::notice_never_in("home_pins=permission_defaults=notifications\n"), "only the setting's own line counts");
    CHECK(!horeyeus::notice_never_in(""), "no settings file: no Never");
    return 0;
}
