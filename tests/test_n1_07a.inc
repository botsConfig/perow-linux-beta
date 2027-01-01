// Tests of item n1_07a. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/shortcut_groups.hpp"
#include "../src/video_tools.hpp"

static int run_n1_07a_tests() {
    namespace vt = horeyeus::video_tools;

    CHECK(vt::result_text("filled").empty() && vt::result_text("unfilled").empty() && vt::result_text("nofill").empty(),
          "n1-07a: filling and going back say nothing");
    CHECK(vt::result_text("none") == "There is no video on this page.", "n1-07a: no video");
    CHECK(vt::result_text("frame") == "This video is in a part of the page PEROW cannot change. Use full screen.",
          "n1-07a: a video in a frame of another site");
    CHECK(vt::result_text("repeat_on") == "The video repeats." && vt::result_text("repeat_off") == "The video plays once.",
          "n1-07a: repeat on and off");
    CHECK(vt::result_text("notready") == "The video has no picture yet.", "n1-07a: no picture yet");
    CHECK(vt::result_text("error") == "That did not work for this video." && vt::result_text("") == vt::result_text("error") &&
          vt::result_text("<script>") == vt::result_text("error"), "n1-07a: an unknown code is never shown");

    const std::string png = std::string("\x89PNG\r\n\x1a\n", 8) + "data";
    CHECK(vt::png_ok(png), "n1-07a: a PNG signature passes");
    CHECK(!vt::png_ok("") && !vt::png_ok(png.substr(0, 8)) && !vt::png_ok("GIF89a0123456789"), "n1-07a: other bytes do not pass");
    CHECK(!vt::png_ok(png + std::string(vt::kMaxPng, 'x')), "n1-07a: more than 40 MB does not pass");
    CHECK(vt::decode_png("iVBORw0KGgpkYXRh") == png, "n1-07a: base64 of a PNG is decoded");
    CHECK(vt::decode_png("iVBORw0KGgphYg==") == std::string("\x89PNG\r\n\x1a\n", 8) + "ab", "n1-07a: padding");
    CHECK(vt::decode_png("aGVsbG8gd29ybGQh").empty() && vt::decode_png("iVBORw0KGgpkYXR!").empty() &&
          vt::decode_png("iVBORw0KGgpkYXR").empty() && vt::decode_png("iVBO=w0KGgpkYXRh").empty(),
          "n1-07a: no PNG, wrong characters and wrong lengths give nothing");

    vt::Rect r;
    int view = 0;
    CHECK(vt::parse_screen("screen:-20,30,640,360,1280", r, view) && r.x == -20 && r.y == 30 && r.w == 640 && r.h == 360 && view == 1280,
          "n1-07a: the rectangle of the video");
    CHECK(!vt::parse_screen("screen:1,2,3,4", r, view) && !vt::parse_screen("screen:1,2,3,4,0", r, view) &&
          !vt::parse_screen("screen:1,2,3,4,5,6", r, view) && !vt::parse_screen("screen:1,2,x,4,5", r, view) &&
          !vt::parse_screen("screen:12345678,2,3,4,5", r, view) && !vt::parse_screen("png:1,2,3,4,5", r, view),
          "n1-07a: a wrong rectangle is refused");

    const auto same = [](const vt::Rect& a, int x, int y, int w, int h) { return a.x == x && a.y == y && a.w == w && a.h == h; };
    CHECK(same(vt::crop({10, 20, 100, 50}, 1.0, 800, 600), 10, 20, 100, 50), "n1-07a: a rectangle inside stays");
    CHECK(same(vt::crop({-40, -10, 100, 50}, 1.0, 800, 600), 0, 0, 60, 40), "n1-07a: cut at the left and top");
    CHECK(same(vt::crop({750, 580, 100, 50}, 1.0, 800, 600), 750, 580, 50, 20), "n1-07a: cut at the right and bottom");
    CHECK(same(vt::crop({10, 20, 100, 50}, 1.5, 1200, 900), 15, 30, 150, 75), "n1-07a: zoom scales the rectangle");
    CHECK(same(vt::crop({500, 20, 400, 50}, 2.0, 1200, 900), 1000, 40, 200, 100), "n1-07a: zoomed and cut");
    CHECK(same(vt::crop({900, 20, 100, 50}, 1.0, 800, 600), 0, 0, 0, 0) && same(vt::crop({-200, 20, 100, 50}, 1.0, 800, 600), 0, 0, 0, 0) &&
          same(vt::crop({10, 20, 100, 50}, 0.0, 800, 600), 0, 0, 0, 0), "n1-07a: nothing inside gives nothing");

    CHECK(vt::offered("https://example.com/") && vt::offered("file:///x/a.webm") && !vt::offered("perow://settings/") &&
          !vt::offered("goudp://room") && !vt::offered("go://app") && !vt::offered(""), "n1-07a: not on built-in or goudp pages");
    CHECK(vt::fill_script().find("showPopover") != std::string::npos && vt::unfill_script().find("undo()") != std::string::npos &&
          vt::repeat_script().find("v.loop = !v.loop") != std::string::npos && vt::frame_script().find("toDataURL") != std::string::npos,
          "n1-07a: the four scripts");

#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
    const auto* fill = horeyeus::keybinds::find_action("video_fill");
    CHECK(fill && fill->defaults.size() == 1 && fill->defaults[0] == "ctrl+alt+v", "n1-07a: Ctrl+Alt+V fills the tab");
    for (const char* id : {"video_fill", "video_repeat", "video_frame"}) {
        CHECK(horeyeus::keybinds::find_action(id) != nullptr, std::string("n1-07a: action ") + id);
        CHECK(std::string(horeyeus::shortcut_groups::group_of(id)) == "On the page", std::string("n1-07a: group of ") + id);
    }
#endif
    return 0;
}
