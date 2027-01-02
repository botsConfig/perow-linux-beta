// A page that hangs (hung_page.hpp): the states of a tab, the times, the words and the stopped page.
// Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/hung_page.hpp"

static int run_r12_12_tests() {
    namespace hp = horeyeus::hung_page;
    using S = hp::State;

    // ---- in front: at once; "Wait" for 20 seconds; an answer in between ----
    {
        hp::Tab t;
        t.comes_front(0);
        t.not_responsive();
        CHECK(t.state == S::Shown && t.bar_visible() && t.buttons_enabled() && t.due < 0, "r12-12: in front at once");
        t.wait_pressed(1000);
        CHECK(t.state == S::PutOff && !t.bar_visible() && t.due == 21000, "r12-12: Wait puts it off");
        t.not_responsive();
        CHECK(!t.tick(20999) && t.state == S::PutOff, "r12-12: not before 20 seconds");
        CHECK(t.tick(21000) && t.state == S::Shown && t.due < 0, "r12-12: back after 20 seconds");
        t.responsive();
        CHECK(t.state == S::Fine && !t.bar_visible(), "r12-12: goes by itself");
        t.not_responsive();
        t.wait_pressed(0);
        t.responsive();
        CHECK(t.state == S::Fine && t.due < 0 && !t.tick(30000), "r12-12: answered while put off");
    }
    // ---- tab change ----
    {
        hp::Tab t;
        t.not_responsive();
        CHECK(t.state == S::Waiting && !t.bar_visible() && t.due < 0, "r12-12: no bar in the background");
        t.comes_front(100);
        CHECK(t.state == S::Waiting && t.due == 5100 && !t.tick(5099), "r12-12: chosen, not yet");
        t.comes_front(3000);
        CHECK(t.due == 5100, "r12-12: chosen twice does not start again");
        CHECK(t.tick(5100) && t.state == S::Shown, "r12-12: 5 seconds after it was chosen");
        t.leaves_front();
        CHECK(t.state == S::Waiting && !t.bar_visible() && t.due < 0, "r12-12: left");
        t.comes_front(6000);
        t.leaves_front();
        CHECK(!t.tick(11000) && t.state == S::Waiting, "r12-12: left before the 5 seconds");
        t.comes_front(20000);
        t.tick(25000);
        t.wait_pressed(25000);
        t.leaves_front();
        CHECK(t.state == S::PutOff && t.due == 45000, "r12-12: Wait goes on counting in the background");
        CHECK(t.tick(45000) && t.state == S::Waiting && t.due < 0, "r12-12: 20 seconds over in the background");
    }
    // ---- developer tools ----
    {
        hp::Tab t;
        t.comes_front(0);
        t.set_debugger(true, 0);
        t.not_responsive();
        CHECK(t.state == S::Waiting && !t.bar_visible(), "r12-12: no bar while a debugger is open");
        t.set_debugger(false, 10);
        CHECK(t.due == 5010 && t.tick(5010) && t.state == S::Shown, "r12-12: after the debugger");
        t.set_debugger(true, 6000);
        CHECK(t.state == S::Waiting && !t.bar_visible(), "r12-12: a debugger hides the bar");
    }
    // ---- stop, once; load again ----
    {
        hp::Tab t;
        t.comes_front(0);
        CHECK(!t.stop_pressed(), "r12-12: nothing to stop");
        t.not_responsive();
        CHECK(t.stop_pressed() && !t.stop_pressed(), "r12-12: stop twice is once");
        CHECK(t.state == S::Stopping && t.bar_visible() && !t.buttons_enabled(), "r12-12: buttons disabled");
        t.responsive();
        CHECK(t.state == S::Stopping, "r12-12: a late answer changes nothing");
        CHECK(t.process_ended(hp::kEndedByUs) && t.stopped() && !t.bar_visible(), "r12-12: stopped");
        CHECK(t.load_again() && t.state == S::Fine && !t.load_again(), "r12-12: load again");
    }
    // ---- another tab of the same process ----
    {
        hp::Tab t;
        t.not_responsive();
        t.stopped_with_another();
        CHECK(t.state == S::Stopping && t.together && !t.bar_visible(), "r12-12: stopped together");
        t.comes_front(0);
        CHECK(!t.bar_visible(), "r12-12: no bar in a tab that only goes along");
        CHECK(t.process_ended(2) && t.stopped() && t.together, "r12-12: it shows the stopped page too");
    }
    // ---- the reason table ----
    for (int reason = 0; reason <= 2; ++reason) {
        hp::Tab fine, stopping;
        fine.comes_front(0);
        CHECK(!fine.process_ended(reason) && fine.state == S::Fine, "r12-12: not stopping is a crash " + std::to_string(reason));
        stopping.comes_front(0);
        stopping.not_responsive();
        stopping.stop_pressed();
        CHECK(stopping.process_ended(reason) == (reason == 2), "r12-12: reason " + std::to_string(reason));
        CHECK(stopping.state == (reason == 2 ? S::Stopped : S::Fine), "r12-12: state after reason " + std::to_string(reason));
    }

    // ---- the line about the other tabs ----
    CHECK(hp::also_stops({}).empty(), "r12-12: no other tab");
    CHECK(hp::also_stops({"Payment"}) == "This also stops 1 other tab: \"Payment\".", "r12-12: one");
    CHECK(hp::also_stops({"Payment", "Help"}) == "This also stops 2 other tabs: \"Payment\" and \"Help\".", "r12-12: two");
    CHECK(hp::also_stops({"Payment", "Help", "C"}) == "This also stops 3 other tabs: \"Payment\", \"Help\" and 1 more.", "r12-12: three");
    CHECK(hp::also_stops({"A", "B", "C", "D", "E"}) == "This also stops 5 other tabs: \"A\", \"B\" and 3 more.", "r12-12: five");
    CHECK(hp::short_title("abcdefghijklmnopqrstuvwxyz") == "abcdefghijklmnopqrstuvw\xE2\x80\xA6", "r12-12: 24 characters");
    CHECK(hp::short_title("a\nb\xE2\x80\xAE" "c") == "a bc", "r12-12: control and direction characters");

    // ---- the stopped page ----
    {
        horeyeus::UserConfig cfg;
        cfg.bridge_token = "tok";
        const auto has = [](const std::string& page, const std::string& part) { return page.find(part) != std::string::npos; };
        const std::string address = "https://a.example/?q=\"><script>x</script>";
        const std::string page = horeyeus::build_stopped_page_html(cfg, address);
        CHECK(has(page, "<title>Stopped // PEROW</title>") && has(page, "You stopped this page.") &&
                  has(page, "It did not answer any more. What you typed there is gone.</p>") && has(page, "post('hung-reload')") &&
                  has(page, "@internal:tok:") && has(page, "translate=\"no\""),
              "r12-12: the stopped page");
        CHECK(!has(page, "<script>x") && has(page, "&lt;script&gt;x"), "r12-12: the address is escaped");
        CHECK(!has(page, "isolated tab"), "r12-12: not isolated");
        CHECK(has(horeyeus::build_stopped_page_html(cfg, address, true), "gone. You stay in this isolated tab."), "r12-12: isolated");
        const std::string other = horeyeus::build_stopped_page_html(cfg, address, false, "<b>Shop</b>");
        CHECK(has(other, "This page was stopped.") && has(other, "It was stopped together with \"<span translate=\"no\">&lt;b&gt;Shop") &&
                  !has(other, "<b>Shop") && !has(other, "It did not answer") && has(other, "What you typed there is gone."),
              "r12-12: stopped together with another tab");
    }
    return 0;
}
