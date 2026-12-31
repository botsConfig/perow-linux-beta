// Tests of fix 06 of 2.9.0. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/find_list.hpp"
#include "../src/reading_aids.hpp"

static int run_fix_06_tests() {
    namespace fl = horeyeus::find_list;
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };

    // ---- the focus ring ----
    horeyeus::UserConfig focus;
    focus.aid_focus = true;
    horeyeus::UserConfig others;
    others.aid_contrast = others.aid_spacing = others.aid_links = others.aid_motion = true;
    for (bool dark : {false, true}) {
        const std::string css = horeyeus::reading_aids::sheet(focus, dark);
        CHECK(has(css, "a:focus-visible,button:focus-visible,input:focus-visible,select:focus-visible,textarea:focus-visible,"
                       "summary:focus-visible{position:relative}"),
              "fix06: the focused thing is positioned, without !important");
        CHECK(has(css, "z-index:2147483647 !important}"), "fix06: the ring lies above its neighbours");
    }
    const std::string rest = horeyeus::reading_aids::sheet(others, false);
    CHECK(fl::Options().ignore_accents && !has(rest, "position:") && !has(rest, "z-index"),
          "fix06: only the focus aid moves anything in front");

    // ---- find bar and list count alike ----
    fl::Options o;
    CHECK(o.ignore_accents, "fix06: Ignore accents is on from the start");
    CHECK(!fl::own_matches(o), "fix06: as the list opens, the bar's matches count");
    CHECK(has(fl::search_script("cafe", o), "{cs:false,ww:false,acc:true,re:false})"), "fix06: the list searches as the bar does");
    o.ignore_accents = false;
    CHECK(fl::own_matches(o), "fix06: without the tick the list is exact and counts itself");
    o.match_case = true;
    CHECK(!fl::own_matches(o), "fix06: with Match case the bar is exact too");
    o.ignore_accents = true;
    CHECK(fl::own_matches(o), "fix06: Match case with Ignore accents is the list's own search");
    for (bool fl::Options::*tick : {&fl::Options::whole_words, &fl::Options::pattern}) {
        fl::Options one;
        one.*tick = true;
        CHECK(fl::own_matches(one), "fix06: the list's other ticks count on their own");
    }
    return 0;
}
