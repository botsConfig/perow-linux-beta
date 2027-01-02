// The ad blocker on the built-in pages: the question in the walkthrough and on the start page, and the Settings rows of
// every state. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/ad_lists_page.hpp"

static int run_r12_03c_tests() {
    namespace al = horeyeus::ad_lists;
    namespace alp = horeyeus::ad_lists_page;
    using horeyeus::UserConfig;
    auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };

    // ---- who is asked ----
    UserConfig fresh;
    const std::string walk = alp::walkthrough_html(fresh), card = alp::home_card_html(fresh);
    CHECK(has(walk, "name=\"adblock\" value=\"1\"") && has(walk, "name=\"adblock\" value=\"0\""), "r12-03c: both answers for a new config");
    CHECK(!has(walk, "checked"), "r12-03c: nothing is chosen in advance");
    CHECK(has(card, "id=\"home-adblock\" open") && has(card, "data-ab=\"close\"") && has(card, "window.adblockStatus"), "r12-03c: the card");
    for (const bool yes : {true, false}) {
        UserConfig c;
        al::answer(c, yes);
        CHECK(alp::walkthrough_html(c).empty() && alp::home_card_html(c).empty(), "r12-03c: not asked after an answer");
    }
    UserConfig own;
    own.adblock_enabled = true;
    own.filter_list_path = "/home/me/easylist.txt";
    CHECK(alp::walkthrough_html(own).empty() && alp::home_card_html(own).empty(), "r12-03c: an own-file user is not asked");

    // ---- German names three lists ----
    UserConfig german;
    german.ui_language = "de";
    CHECK(has(alp::walkthrough_html(german), "three block lists") && has(alp::home_card_html(german), "three block lists"),
          "r12-03c: German says three lists");
    CHECK(has(walk, "two block lists"), "r12-03c: otherwise two");

    // ---- the Settings rows of each state ----
    UserConfig on;
    al::answer(on, true);
    struct Row { const char* state; bool lists; bool error; };
    for (const Row& r : {Row{"off", false, false}, Row{"loading", true, false}, Row{"ready", true, false}, Row{"offline", true, true},
                         Row{"refused", true, true}, Row{"own", false, false}, Row{"own_missing", false, true}}) {
        al::View v;
        v.state = r.state;
        v.text = std::string("text <") + r.state;
        v.lists_line = "lists line";
        v.renew = r.lists;
        v.retry = std::string(r.state) == "offline";
        const std::string html = alp::settings_html(on, v, false, "<input>");
        const std::string what = std::string("r12-03c: state ") + r.state;
        CHECK(has(html, "text &lt;") && !has(html, "text <"), what + ": the text is escaped");
        CHECK(has(html, "id=\"ab-lists\" data-optional hidden") == !r.lists, what + ": the Block lists row");
        CHECK(has(html, "id=\"ab-warn\" style=\"color:var(--danger)\" hidden") == !r.error, what + ": the warning icon");
        CHECK(has(html, "data-ab=\"renew\" hidden>Try again") == !v.retry, what + ": Try again");
        CHECK(has(html, ">Renewing\xE2\x80\xA6<") == (std::string(r.state) == "loading"), what + ": Renewing");
        CHECK(has(html, "Delete the lists too?") && has(html, alp::kCredit), what + ": the question and the credit");
    }
    al::View v;
    v.state = "own";
    const std::string own_html = alp::settings_html(own, v, false, "<input>");
    CHECK(has(own_html, "<details open>") && has(own_html, "data-ab=\"auto\"") && has(own_html, "data-own=\"1\""), "r12-03c: own file in use");
    v.state = "ready";
    const std::string auto_html = alp::settings_html(on, v, true, "<input>");
    CHECK(has(auto_html, "data-stored=\"1\"") && !has(auto_html, "data-ab=\"auto\"") && !has(auto_html, "data-own="),
          "r12-03c: kept lists");
    CHECK(has(alp::about_html(on), alp::kCredit) && alp::about_html(own).empty() && alp::about_html(fresh).empty(),
          "r12-03c: the credit in About only with the kept lists");

#if defined(__linux__)
    CHECK(has(horeyeus::build_onboarding_page_html(fresh), "name=\"adblock\""), "r12-03c: the walkthrough step has the question");
    CHECK(!has(horeyeus::build_onboarding_page_html(own), "name=\"adblock\" value"), "r12-03c: not for an own-file user");
#endif
    return 0;
}
