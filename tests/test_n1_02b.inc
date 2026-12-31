// Tests of item n1_02b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/gtk_save_login.hpp"

#include <memory>

static int run_n1_02b_tests() {
    namespace ui = horeyeus::save_login_ui;
    namespace sl = horeyeus::save_login;

    // ---- a held form is submitted once, whatever comes first ----
    {
        int sent = 0;
        {
            ui::SubmitGuard guard([&sent]() { ++sent; });
            CHECK(sent == 0, "n1_02b: the form is held");
            CHECK(guard.fire() && sent == 1, "n1_02b: the answer submits");
            CHECK(!guard.fire() && sent == 1, "n1_02b: the late timeout does not submit again");
        }
        CHECK(sent == 1, "n1_02b: nor does the end of the guard");
        sent = 0;
        {
            auto guard = std::make_shared<ui::SubmitGuard>([&sent]() { ++sent; });
            auto of_timer = guard;
            CHECK(of_timer->fire() && sent == 1, "n1_02b: the timeout submits");
            of_timer.reset();
            CHECK(!guard->fire() && sent == 1, "n1_02b: the late answer does not submit again");
        }
        CHECK(sent == 1, "n1_02b: once");
        sent = 0;
        { ui::SubmitGuard guard([&sent]() { ++sent; }); }
        CHECK(sent == 1, "n1_02b: an error path that drops the guard submits");
    }

    // ---- no scan result: the form goes, nothing is offered ----
    {
        int sent = 0;
        {
            ui::SubmitGuard guard([&sent]() { ++sent; });
            CHECK(ui::may_offer(guard, "[{}]") && sent == 1, "n1_02b: a scan in time: submitted and offered");
        }
        sent = 0;
        {
            ui::SubmitGuard guard([&sent]() { ++sent; });
            CHECK(!ui::may_offer(guard, "") && sent == 1, "n1_02b: an error or empty scan: submitted, no offer");
        }
        sent = 0;
        {
            ui::SubmitGuard guard([&sent]() { ++sent; });
            guard.fire();  // the 400 ms fallback
            CHECK(!ui::may_offer(guard, "[{}]") && sent == 1, "n1_02b: a scan after the fallback: no offer");
        }
    }

    // ---- the waiting login ends and is empty afterwards ----
    {
        const sl::Login login{"example.com", "me@x.org", "s3cret"};
        sl::Offer offer;
        offer.kind = sl::Offer::Save;
        offer.text = "Save the password for me@x.org on example.com?";
        const auto wiped = [](const ui::Waiting& w) {
            return w.empty() && w.login.host.empty() && w.login.user.empty() && w.login.password.empty() &&
                   w.offer.text.empty() && w.offer.kind == sl::Offer::None && !w.for_unlock;
        };

        ui::Waiting w;
        CHECK(wiped(w) && !w.live(0), "n1_02b: nothing waits at first");
        const uint64_t first = w.hold(login, offer, 1000);
        CHECK(w.live(1000 + ui::kLifeMs - 1) && w.login.password == "s3cret" && w.offer.text == offer.text, "n1_02b: waits five minutes");
        CHECK(!w.live(1000 + ui::kLifeMs), "n1_02b: expired");
        CHECK(wiped(w), "n1_02b: empty after the deadline");

        const uint64_t second = w.hold(login, offer, 2000);
        CHECK(second != first, "n1_02b: an old timer cannot end a new question");
        const uint64_t unlock = w.wait_for_unlock(100000);
        CHECK(unlock != second && w.for_unlock, "n1_02b: the tab of the question no longer ends it");
        CHECK(w.live(2000 + ui::kLifeMs) && w.login.password == "s3cret", "n1_02b: the five minutes start again at Save");
        CHECK(!w.live(100000 + ui::kLifeMs) && wiped(w), "n1_02b: never unlocked, wiped");

        w.hold(login, offer, 0);
        w.clear();
        CHECK(wiped(w), "n1_02b: empty after an answer");
    }
    return 0;
}
