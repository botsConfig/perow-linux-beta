// Drawing less on battery (frame_rate.hpp, the setting and its row). Included by tests/test_unit_4.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
#include "../src/builtin_pages.hpp"
#include "../src/frame_rate.hpp"

static int run_r12_06f_tests() {
    namespace fr = horeyeus::frame_rate;
    using horeyeus::UserConfig;

    const fr::Power plugged{true, false}, unplugged{true, true}, none{false, true};
    struct Monitor { int millihertz; int64_t own; };
    for (const Monitor m : {Monitor{60000, 16666}, Monitor{120000, 8333}, Monitor{144000, 6944}, Monitor{240000, 4166}}) {
        const int64_t slow = m.millihertz == 60000 ? m.own : fr::kDefaultIntervalUs;
        CHECK(fr::interval_us(m.millihertz, fr::limits(true, unplugged, false)) == slow, "r12-06f: on battery 60 a second at most");
        CHECK(fr::interval_us(m.millihertz, fr::limits(true, plugged, false)) == m.own, "r12-06f: plugged in, the monitor's rate");
        CHECK(fr::interval_us(m.millihertz, fr::limits(true, none, false)) == m.own, "r12-06f: no battery, the monitor's rate");
        CHECK(fr::interval_us(m.millihertz, fr::limits(true, unplugged, true)) == m.own, "r12-06f: full screen is left out");
        CHECK(fr::interval_us(m.millihertz, fr::limits(false, unplugged, false)) == m.own, "r12-06f: switched off");
    }
    CHECK(fr::interval_us(48000, true) == fr::interval_us(48000) && fr::interval_us(0, true) == 0,
          "r12-06f: slower and unknown monitors are unchanged");

    UserConfig off;
    CHECK(off.battery_less_drawing, "r12-06f: on by default");
    off.battery_less_drawing = false;
    UserConfig read;
    read.import_config_text(off.export_config_text());
    CHECK(!read.battery_less_drawing, "r12-06f: the choice round-trips");

    const fr::Power before = fr::power();
    horeyeus::ExtensionsManager extensions;
    const auto page = [&] { return horeyeus::build_settings_page_html(UserConfig(), extensions, "appearance"); };
    const auto listed = [&] {
        for (const auto& row : horeyeus::changed_settings::changed(off))
            if (row.key == "battery_less_drawing") return true;
        return false;
    };
    fr::power() = {};
    CHECK(page().find("cfg_battery_drawing") == std::string::npos && !listed(), "r12-06f: no battery, no row");
    fr::power() = plugged;
    CHECK(page().find("data-post=\"cfg_battery_drawing\" checked") != std::string::npos, "r12-06f: a battery, the row");
#if defined(__linux__) && !defined(__APPLE__)
    CHECK(listed(), "r12-06f: and its line in the changed settings");
#endif
    fr::power() = before;
    return 0;
}
