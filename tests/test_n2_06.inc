// Tests of item n2_06 (a tab that reloads itself; up to the top). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/tab_reload.hpp"
#include "../src/shortcut_groups.hpp"

#include <set>

static int n2_06_test_due() {
    namespace tr = horeyeus::tab_reload;
    tr::State s;
    CHECK(!tr::due(s, 1000000), "n2-06: a tab that was never set is never due");
    tr::choose(s, 30, "http://a.example/x", 100);
    CHECK(!tr::due(s, 129) && tr::due(s, 130), "n2-06: due after the chosen time, not before");
    CHECK(!tr::blocked(tr::Facts{}), "n2-06: nothing in the way, the tab reloads");
    for (bool tr::Facts::*reason : {&tr::Facts::loading, &tr::Facts::typed, &tr::Facts::playing, &tr::Facts::fullscreen,
                                    &tr::Facts::selected, &tr::Facts::find_bar, &tr::Facts::form_answer}) {
        tr::Facts f;
        f.*reason = true;
        CHECK(tr::blocked(f), "n2-06: each reason alone stops the reload");
    }
    CHECK(tr::kRetrySeconds == 10, "n2-06: a blocked tab tries again after 10 seconds");
    tr::choose(s, 0, "http://a.example/x", 200);
    CHECK(!tr::due(s, 100000), "n2-06: Off is never due");
    return 0;
}

static int n2_06_test_backoff() {
    namespace tr = horeyeus::tab_reload;
    const int want[] = {5, 10, 20, 40, 60, 60};
    for (int i = 0; i < 6; ++i) CHECK(tr::interval(300, i) == want[i] * 60, "n2-06: 5, 10, 20, 40, 60, 60 minutes");
    CHECK(tr::interval(3600, 3) == 3600 && tr::interval(30, 1000) == 3600 && tr::interval(0, 4) == 0, "n2-06: at most an hour");

    tr::State s;
    tr::choose(s, 300, "http://a.example/", 0);
    for (int i = 1; i <= 3; ++i) {
        s.own = true;
        tr::load_started(s, "http://a.example/", false);
        tr::load_failed(s, "http://a.example/");
        CHECK(!tr::load_finished(s, 1000, false), "n2-06: a failed load restores nothing");
        CHECK(s.failures == i && s.due == 1000 + tr::interval(300, i), "n2-06: each failure doubles the wait");
        tr::load_started(s, "http://a.example/", true);  // the error page follows
        CHECK(tr::load_committed(s, "http://a.example/", true) == tr::Stop::No, "n2-06: the error page keeps the choice");
        tr::load_finished(s, 1000, true);
        CHECK(s.failures == i && !s.own && !s.compare, "n2-06: the error page is no success and is not compared");
    }
    s.own = true;
    s.text = "1";
    s.y = 40;
    tr::load_started(s, "http://a.example/", false);
    CHECK(s.own, "n2-06: the load of the reload stays its own");
    tr::load_committed(s, "http://a.example/", false);
    CHECK(tr::load_finished(s, 2000, false), "n2-06: a reload that loaded puts the place back");
    CHECK(s.failures == 0 && s.due == 2300 && s.compare && s.compare_at == 2000 + tr::kCompareAfter && !s.own,
          "n2-06: after a success the choice is back and the page is compared");

    s.own = true;
    tr::load_started(s, "http://a.example/other", false);
    CHECK(!s.own, "n2-06: somebody else's load is a visit");
    CHECK(!tr::load_finished(s, 2100, false) && s.due == 2400 && !s.compare, "n2-06: the clock starts again after every load");
    return 0;
}

static int n2_06_test_website_and_forms() {
    namespace tr = horeyeus::tab_reload;
    CHECK(tr::same_website("https://www.example.com/a", "http://example.com:8080/b?c"), "n2-06: www. and the port do not matter");
    CHECK(!tr::same_website("https://example.com/", "https://other.example.org/"), "n2-06: another host is another website");
    CHECK(!tr::same_website("file:///tmp/a", "file:///tmp/a") && !tr::same_website("perow://home/", "perow://home/"),
          "n2-06: only web pages have a website");
    CHECK(tr::offered("http://127.0.0.1:8765/clock.html", false) && tr::offered("https://example.com/", false),
          "n2-06: offered for http and https");
    CHECK(!tr::offered("perow://settings/", false) && !tr::offered("file:///tmp/a.html", false) &&
              !tr::offered("goudp://host/", false) && !tr::offered("https://example.com/", true),
          "n2-06: not for built-in pages, files and goudp tabs");

    tr::State s;
    tr::choose(s, 60, "http://example.com/a", 0);
    CHECK(tr::load_committed(s, "http://www.example.com/b", false) == tr::Stop::No && s.seconds == 60 && s.url == "http://www.example.com/b",
          "n2-06: another page of the same website keeps the choice");
    CHECK(tr::load_committed(s, "about:blank", false) == tr::Stop::No && s.seconds == 60, "n2-06: an unloaded tab keeps it");
    CHECK(tr::load_committed(s, "http://other.example.org/", false) == tr::Stop::Website && s.seconds == 0, "n2-06: another website ends it");

    tr::choose(s, 60, "http://example.com/a", 0);
    tr::load_failed(s, "http://example.com/a");
    CHECK(tr::load_committed(s, "perow://tor-blocked/", false) == tr::Stop::No && s.seconds == 60 && s.url == "http://example.com/a",
          "n2-06: a failed load over Tor keeps the choice and the address");

    tr::State f;
    tr::navigating(f, "http://example.com/sent", 1, "POST");
    tr::load_committed(f, "http://example.com/sent", false);
    CHECK(f.form_answer, "n2-06: the answer to a sent form is known");
    tr::navigating(f, "http://example.com/plain", 0, "GET");
    tr::load_committed(f, "http://example.com/plain", false);
    CHECK(!f.form_answer, "n2-06: a followed link is no form answer");
    tr::navigating(f, "http://example.com/sent", 2, "GET");
    tr::load_committed(f, "http://example.com/sent", false);
    CHECK(f.form_answer, "n2-06: Back to a form answer is still one");
    tr::navigating(f, "http://example.com/frame", 1, "POST");
    tr::load_committed(f, "http://example.com/plain", false);
    CHECK(!f.form_answer, "n2-06: a form of a frame does not mark the page");
    for (int i = 0; i < 50; ++i) tr::navigating(f, "http://example.com/" + std::to_string(i), 4, "POST");
    CHECK(f.form_next.size() == tr::kKeptForms, "n2-06: remembered form addresses are limited");

    tr::State on;
    tr::choose(on, 30, "http://example.com/a", 0);
    tr::navigating(on, "http://example.com/sent", 1, "POST");
    CHECK(tr::load_committed(on, "http://example.com/sent", false) == tr::Stop::Form && on.seconds == 0,
          "n2-06: a sent form ends the reload");
    return 0;
}

static int n2_06_test_answer() {
    namespace tr = horeyeus::tab_reload;
    const auto a = tr::parse_answer("1000012344294967295");
    CHECK(a && !a->typed && !a->playing && !a->selected && !a->inner && a->y == 1234 && a->text == "4294967295",
          "n2-06: state, position and check value are read");
    CHECK(tr::parse_answer("2000000000000000001")->typed && tr::parse_answer("3000000000000000001")->playing &&
              tr::parse_answer("4000000000000000001")->selected && tr::parse_answer("5999999990000000001")->inner,
          "n2-06: each state");
    for (const char* bad : {"", "1", "100001234429496729", "10000123442949672950", "100001234429496729500000000",
                            "6000000000000000001", "0000000000000000001", "1-00001234429496729", "1000012344294967 95",
                            "true"})
        CHECK(!tr::parse_answer(bad), "n2-06: anything but the number of 19 digits is no answer");
    return 0;
}

static int n2_06_test_labels_and_actions() {
    namespace tr = horeyeus::tab_reload;
    const int want[] = {30, 60, 300, 900, 3600};
    size_t n = 0;
    std::set<std::string> texts;
    for (const tr::Choice& c : tr::kChoices) {
        CHECK(n < 5 && c.seconds == want[n], "n2-06: the five times");
        ++n;
        for (const char* t : {c.menu, c.find, c.done, c.tip, c.tip_failed}) texts.insert(t);
    }
    CHECK(n == 5 && texts.size() == 25, "n2-06: every time has its own whole texts");
    CHECK(std::string(tr::choice(300)->tip) == "Reloads every 5 minutes" &&
              std::string(tr::choice(300)->find) == "Reload this tab every 5 minutes" &&
              std::string(tr::choice(300)->done) == "This tab reloads every 5 minutes.",
          "n2-06: the words of the item");
    CHECK(!tr::choice(0) && !tr::choice(45), "n2-06: nothing but the choices");

    namespace kb = horeyeus::keybinds;
#if defined(__linux__)
    for (const char* id : {"scroll_top", "scroll_bottom"}) {
        const kb::Action* act = kb::find_action(id);
        CHECK(act && act->defaults.empty(), "n2-06: the action exists and has no default key");
    }
    for (const auto& g : horeyeus::shortcut_groups::groups()) {
        if (std::string(g.title) != "Moving around") continue;
        const std::vector<std::string> ids(g.actions.begin(), g.actions.end());
        CHECK(ids.size() > 2 && ids[ids.size() - 2] == "scroll_top" && ids.back() == "scroll_bottom",
              "n2-06: both stand at the end of Moving around");
    }
#endif
    return 0;
}

static int run_n2_06_tests() {
    if (int r = n2_06_test_due()) return r;
    if (int r = n2_06_test_backoff()) return r;
    if (int r = n2_06_test_website_and_forms()) return r;
    if (int r = n2_06_test_answer()) return r;
    return n2_06_test_labels_and_actions();
}
