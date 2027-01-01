// Tests of the parts of the macOS page tools that need no window, and of the page messages macOS now takes. Included by
// tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/mac_page_tools_logic.hpp"
#include "../src/page_messages.hpp"

static int run_m05_tests() {
    namespace pt = horeyeus::pt_logic;
    CHECK(pt::shown_address(true, "https://next.example/", "https://shown.example/") == "https://shown.example/",
          "m05: while a load is under way the committed address is the page's");
    CHECK(pt::shown_address(false, "https://a.example/#part", "https://a.example/") == "https://a.example/#part",
          "m05: a page that stands has the view's address");

    std::string mime, bytes;
    CHECK(pt::data_picture("data:image/PNG;base64,aGVsbG8=", mime, bytes) && mime == "image/png" && bytes == "hello",
          "m05: a base64 picture in an address");
    CHECK(pt::data_picture("data:image/svg+xml,%3Csvg%3E%zz", mime, bytes) && mime == "image/svg+xml" && bytes == "<svg>%zz",
          "m05: a picture with percent codes, a broken one stays");
    CHECK(!pt::data_picture("data:image/png;base64,", mime, bytes) && !pt::data_picture("data:image/png", mime, bytes) &&
              !pt::data_picture("", mime, bytes),
          "m05: an address that holds no picture");

    const pt::Box page{100, 100, 800, 600};
    pt::Box at = pt::bar_spot(page, 500, 400, 200, 36, false);
    CHECK(at.x == 400 && at.y == 412, "m05: the bar stands over the place of the release");
    at = pt::bar_spot(page, 500, 690, 200, 36, false);
    CHECK(at.y == 642, "m05: under it when there is no room above");
    CHECK(pt::bar_spot(page, 90, 400, 200, 36, false).x == 100 && pt::bar_spot(page, 2000, 400, 200, 36, false).x == 700,
          "m05: never outside the page at the sides");
    at = pt::bar_spot(page, 0, 0, 200, 36, true);
    CHECK(at.x == 400 && at.y == 656, "m05: opened with the keyboard it stands at the top, in the middle");
    CHECK(pt::bar_spot({0, 0, 100, 20}, 50, 10, 200, 36, false).x == 0, "m05: a page smaller than the bar");

    CHECK(pt::list_height(72, 0, 900) == 72, "m05: the list is as high as its controls when it has no lines");
    CHECK(pt::list_height(72, 2000, 900) == 360, "m05: at most 40 percent of the window");
    CHECK(pt::list_height(72, 2000, 200) == 132, "m05: a low window keeps a few lines");

    namespace pm = horeyeus::page_messages;
    for (const char* name : {"cfg_selection_bar:", "cfg_selection_bar_again:", "cfg_aid:", "cfg_aid_skip:", "cfg_aid_skip_remove:",
                             "highlight-note:", "highlight-color:", "highlight-delete:", "highlight-undo:", "highlight-show:",
                             "highlight-export", "highlight-delete-all"}) {
        const auto* m = pm::find(name);
        CHECK(m && (m->ports & pm::kMac), std::string("m05: handled on macOS: ") + name);
    }
    return 0;
}
