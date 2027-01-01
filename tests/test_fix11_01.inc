// Tests of fix 11 of 2.11.0 (windows draw at the monitor's refresh rate). Included by tests/test_suite.cpp after CHECK.
#include "../src/frame_rate.hpp"

static int run_fix11_01_tests() {
    namespace fr = horeyeus::frame_rate;
    // The monitor's own rate, not a fixed one.
    CHECK(fr::interval_us(239970) == 4167, "240 Hz: a frame every 4.167 ms");
    CHECK(fr::interval_us(144000) == 6944 && fr::interval_us(59940) == 16683, "144 Hz and 59.94 Hz");
    CHECK(fr::interval_us(60000) >= 16666 && fr::interval_us(60000) <= fr::kDefaultIntervalUs, "60 Hz stays what it was");
    CHECK(fr::interval_us(0) == 0 && fr::interval_us(-1) == 0 && fr::interval_us(1) == 0, "an unknown rate changes nothing");
    CHECK(fr::interval_us(2000000000) == 0, "a rate nobody builds changes nothing");

    // Which sessions are helped.
    CHECK(fr::helps_on("GdkWaylandDisplay"), "a Wayland session is helped");
    CHECK(!fr::helps_on("GdkX11Display") && !fr::helps_on("GdkBroadwayDisplay") && !fr::helps_on(nullptr), "other sessions are left alone");

    // A window nobody sees falls back to the slow pace, and returns from it.
    fr::OnShow s;
    CHECK(s.yes(5000000) && s.must_ask(), "a window counts as shown until an answer is missing");
    s.asked(5000000);
    CHECK(!s.must_ask(), "one request at a time");
    CHECK(s.yes(5004167) && s.yes(5099999), "a late answer is no hidden window");
    CHECK(!s.yes(5100000) && !s.yes(9000000), "no answer for a tenth of a second: hidden");
    s.answered();
    CHECK(s.yes(9000001) && s.must_ask(), "the answer brings the full rate back");

    // The interval goes into GDK's record only where it is proven to belong.
    struct Record { int64_t w[10]; };
    const auto reader = [](Record& r, int place) { return [&r, place] { return r.w[place]; }; };
    Record now{{1, 42, 0, 7000, 7100, 0, 0, 0, 9000, 0}};  // GTK 3.24 with smoothed times
    CHECK(fr::put_interval(now.w, 42, 7000, 4167, reader(now, 7)) && now.w[7] == 4167 && now.w[6] == 0, "the newer layout");
    Record old{{1, 42, 0, 7000, 0, 0, 0, 9000, 0, 0}};  // before: one field less
    CHECK(fr::put_interval(old.w, 42, 7000, 4167, reader(old, 6)) && old.w[6] == 4167 && old.w[7] == 9000, "the older layout");
    Record set{{1, 42, 0, 7000, 7100, 0, 0, 6944, 9000, 0}};
    CHECK(fr::put_interval(set.w, 42, 7000, 4167, reader(set, 7)) && set.w[7] == 6944, "a rate GDK found by itself stays");
    const Record before{{1, 42, 0, 7000, 7100, 0, 0, 0, 9000, 0}};
    Record other = before;
    CHECK(!fr::put_interval(other.w, 42, 7000, 4167, reader(other, 9)) && std::memcmp(&other, &before, sizeof before) == 0,
          "an unknown layout is left exactly as it was");
    CHECK(!fr::put_interval(other.w, 43, 7000, 4167, reader(other, 7)) && !fr::put_interval(other.w, 42, 7001, 4167, reader(other, 7)) &&
              std::memcmp(&other, &before, sizeof before) == 0, "nor when the known values stand elsewhere");
    CHECK(!fr::put_interval(nullptr, 42, 7000, 4167, [] { return int64_t{0}; }), "no record");
    return 0;
}
