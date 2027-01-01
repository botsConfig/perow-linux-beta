// Tests of the decisions of the macOS toolbar, side panel and downloads list (src/mac_panels_logic.hpp). Included by
// tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/chrome_layout.hpp"
#include "../src/mac_panels_logic.hpp"
#include "../src/page_messages.hpp"

namespace m06_test {
// The names the macOS toolbar has a view for, in the order apply_layout() hands them to with_extras().
inline std::string bar_of(const std::string& toolbar) {
    using I = horeyeus::chrome::Item;
    const auto plan = horeyeus::chrome::toolbar_plan(toolbar, "top", "end");
    std::vector<std::string> planned;
    for (const auto& sl : plan.order) {
        if (plan.is_hidden(sl.item)) continue;
        const char* name = nullptr;
        switch (sl.item) {
            case I::Back: name = "back"; break;           case I::Forward: name = "forward"; break;
            case I::Reload: name = "reload"; break;       case I::Home: name = "home"; break;
            case I::Security: name = "security"; break;   case I::Address: name = "address"; break;
            case I::Bookmark: name = "bookmark"; break;   case I::Downloads: name = "downloads"; break;
            case I::Passwords: name = "key"; break;       case I::Ai: name = "ai"; break;
            case I::Privacy: name = "privacy"; break;     case I::Settings: name = "settings"; break;
            case I::Extensions: name = "extensions"; break; case I::Menu: name = "menu"; break;
            default: break;
        }
        if (name) planned.emplace_back(name);
    }
    std::string out;
    for (const auto& n : horeyeus::mac_panels::with_extras<std::string>(planned, "bookmark", "downloads", "menu", "side", "playing"))
        out += (out.empty() ? "" : " ") + n;
    return out;
}
struct Bare {
    int opened = 0;
    void mac_key_default() { ++opened; }
};
struct Key {
    bool shown, dot, open;
    std::string tip;
};
struct Full {
    int key = 0, playing = 0, opened = 0;
    void mac_key_default() { ++opened; }
    Key mac_key_state() { return {true, true, false, "Password manager"}; }
    void mac_key_clicked() { ++key; }
    bool mac_playing_visible() { return true; }
    void mac_playing_clicked() { ++playing; }
};
}  // namespace m06_test

static int run_m06_tests() {
    namespace mp = horeyeus::mac_panels;
    namespace dl = horeyeus::dl_pause;

    CHECK(m06_test::bar_of("classic") ==
              "back forward reload home security address bookmark side downloads playing key ai privacy settings extensions menu",
          "m06: the buttons stand as on Linux: " + m06_test::bar_of("classic"));
    CHECK(m06_test::bar_of("minimal") == "back reload address extensions playing menu",
          "m06: no side panel button without a bookmark button: " + m06_test::bar_of("minimal"));

    CHECK(std::string(mp::badge_of(horeyeus::addrbar::security_state("http://a.example/", false)).word) == "Not secure" &&
              mp::badge_of(horeyeus::addrbar::security_state("http://a.example/", false)).warn,
          "m06: http is not secure");
    CHECK(std::string(mp::badge_of(horeyeus::addrbar::security_state("perow://home/", false)).word) == "Local",
          "m06: a built-in page is local");
    CHECK(mp::badge_of(horeyeus::addrbar::security_state("https://a.example/", true)).warn, "m06: a page that did not load warns");

    CHECK(mp::side_panel_shows(true, 900, 1.0, false) && !mp::side_panel_shows(false, 900, 1.0, false), "m06: the panel is the remembered one");
    CHECK(!mp::side_panel_shows(true, 699, 1.0, false) && !mp::side_panel_shows(true, 900, 1.5, false) &&
              !mp::side_panel_shows(true, 900, 1.0, true),
          "m06: not in a narrow window or in media full screen");
    CHECK(mp::width_after_drag(450, 1.5) == 300 && mp::width_after_drag(10, 1.0) == 240 && mp::width_after_drag(9000, 1.0) == 480,
          "m06: the dragged width");

    CHECK(mp::only_mac_builtin("x();") == "if(location.protocol==='perow:'){x();}", "m06: rows reach only a built-in page");

    {
        horeyeus::downloads_panel::Row row;
        row.id = "1";
        row.line = "1 MB";
        row.percent = 10;
        row.running = true;
        row.buttons.push_back({"Pause", "download-pause:1", true});
        const std::string shape = mp::list_shape({row}, "");
        row.line = "2 MB";
        row.percent = 20;
        CHECK(mp::list_shape({row}, "") == shape, "m06: new numbers keep the list");
        CHECK(mp::list_shape({row}, "1") != shape, "m06: a row that asks builds it again");
        row.buttons[0] = {"Resume", "download-resume:1", true};
        CHECK(mp::list_shape({row}, "") != shape, "m06: other buttons build it again");
    }
    {
        const dl::State running{dl::Phase::Running, true};
        const dl::State pausing = dl::step(running, dl::Event::Pause);
        CHECK(pausing.phase == dl::Phase::Pausing, "m06: pause asks the engine");
        CHECK(dl::resumable(mp::pause_answered(pausing, true)), "m06: with resume data the download can go on");
        CHECK(mp::pause_answered(pausing, false).phase == dl::Phase::Dead, "m06: without it only a new start is left");
        CHECK(mp::pause_answered(running, true).phase == dl::Phase::Running, "m06: a late answer changes nothing");
        CHECK(mp::broke(running, true).phase == dl::Phase::Stopped && dl::resumable(mp::broke(running, true)),
              "m06: a broken connection leaves a download to continue");
        CHECK(mp::broke(running, false).phase == dl::Phase::Running && mp::broke({dl::Phase::Running, false}, true).phase == dl::Phase::Running,
              "m06: else it failed as before");
    }
    {
        using C = mp::ContinueIn;
        CHECK(mp::continue_in(true, true, false) == C::OwnView && mp::continue_in(true, true, true) == C::OwnView,
              "m06: a private download goes on in its own tab");
        CHECK(mp::continue_in(true, false, false) == C::NoPrivateTab, "m06: never in the shared profile");
        CHECK(mp::continue_in(false, true, true) == C::NotOverTor && mp::continue_in(false, false, true) == C::NotOverTor,
              "m06: nothing goes round Tor");
        CHECK(mp::continue_in(false, false, false) == C::SharedProfile && mp::continue_in(false, true, false) == C::OwnView,
              "m06: a normal download");
    }

    CHECK(mp::pasted_address("  https://example.org/a  \n") == "https://example.org/a", "m06: paste and go takes the address");
    CHECK(mp::pasted_address(" \n ").empty(), "m06: nothing to go to");
    {
        std::string big(19999, 'a');
        big += "\xC3\xA9tail";
        CHECK(mp::pasted_address(big).size() == 19999, "m06: never cut inside a character");
    }

    {
        m06_test::Bare bare;
        mp::key_clicked(bare);
        mp::playing_clicked(bare);
        CHECK(bare.opened == 1 && mp::key_look(bare, true).shown && !mp::key_look(bare, true).dot && !mp::key_look(bare, false).shown &&
                  !mp::playing_visible(bare),
              "m06: the defaults without M-03 and M-07");
        m06_test::Full full;
        mp::key_clicked(full);
        mp::playing_clicked(full);
        CHECK(full.key == 1 && full.playing == 1 && full.opened == 0 && mp::key_look(full, false).dot && mp::key_look(full, false).shown &&
                  mp::key_look(full, false).tip == "Password manager" && mp::playing_visible(full),
              "m06: their own functions are used when they are there");
    }

    for (const char* name : {"side-list:", "side-open:", "side-read:", "side-remove:", "side-save-page", "side-close",
                             "download-pause:", "download-resume:", "cfg_downloads_popup:"}) {
        const auto* m = horeyeus::page_messages::find(name);
        CHECK(m && (m->ports & horeyeus::page_messages::kMac), std::string("m06: handled on macOS: ") + name);
    }
    return 0;
}
