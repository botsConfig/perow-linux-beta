// "All open tabs" with workspaces: the badge that names another workspace. Included by tests/test_unit_3.cpp.
#include "../src/tabs_page.hpp"

static int run_r12_04c_tests() {
    namespace tp = horeyeus::tabs_page;
    tp::TabRow row;
    row.id = 1;
    row.title = "A";
    row.url = "https://a.org/";
    const std::string none = tp::detail::row_html(row, 0);
    CHECK(none.find("<span class=\"pick-marks\"></span>") != std::string::npos, "workspaces: no badge without a name");
    row.workspace = "<b>\"Trip\"";
    const std::string html = tp::detail::row_html(row, 0);
    CHECK(html.find("<span class=\"badge\" translate=\"no\">&lt;b&gt;&quot;Trip&quot;</span>") != std::string::npos &&
              html.find("<b>") == std::string::npos,
          "workspaces: the badge's name is escaped plain text");
    return 0;
}
