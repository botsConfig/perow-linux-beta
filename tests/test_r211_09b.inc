// Tests of item r211_09b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// Split screen in a large window: the divider is set once more after the first layout that has both halves.
#include "test_shared.hpp"

static int run_r211_09b_tests() {
    using test_fix2_13_detail::body;
    using test_fix2_13_detail::count;
    using test_fix2_13_detail::source;

    const std::string ui = source("browser_ui.cpp");
    const std::string split = body(ui, "void BrowserApp::split_with_tab(");
    const std::string build = body(ui, "void BrowserApp::build_window(");

    const std::size_t shown = split.find("gtk_widget_show_all(split_container_)");
    const std::size_t asked = split.find("g_object_set_data(split_container_, \"even-split\", split_container_)");
    CHECK(shown != std::string::npos && asked != std::string::npos && asked > shown,
          "r211-09b: showing the split asks for the halves to be set once more");

    const std::size_t hook = build.find("horeyeus_signal_connect(split_container_, \"size-allocate\"");
    const std::string once = hook == std::string::npos ? "" : build.substr(hook, build.find("}), this);", hook) - hook);
    CHECK(once.find("if (!g_object_get_data(half, \"even-split\")) return;") != std::string::npos &&
              once.find("g_object_set_data(half, \"even-split\", nullptr)") != std::string::npos,
          "r211-09b: one shot, so a later drag or resize stays");
    CHECK(once.find("g_idle_add(") != std::string::npos && once.find("app_alive_flag()") != std::string::npos &&
              once.find("even->alive->load()") != std::string::npos && once.find("!even->app->split_tab_") != std::string::npos,
          "r211-09b: it runs after the layout and looks at the window and the split again");
    CHECK(count(once, "gtk_paned_set_position(") == 1 && once.find("if (w > 400)") != std::string::npos &&
              once.find("w / 2") != std::string::npos,
          "r211-09b: half of the width of that layout");

    // A name that starts with "#" is a button with that word; any other is the name of an icon.
    CHECK(build.find("make_plain(\"#Swap sides\", \"Swap split tabs\"") != std::string::npos &&
              build.find("make_plain(\"#End split\", \"Exit split-screen mode\"") != std::string::npos &&
              build.find("if (icon[0] == '#') {") != std::string::npos &&
              build.find("gtk_label_new(ui_i18n::say(icon + 1).c_str())") != std::string::npos,
          "r211-09b: Swap and Unsplit show their words");
    return 0;
}
