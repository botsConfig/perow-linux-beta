// Tests of item r211_02b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// The list under the downloads button, browser side: the hooks in the window, its help row, and when it opens by itself.
#include "../src/downloads_panel_api.hpp"

static int run_r211_02b_tests() {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / "browser_ui.cpp", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const std::string ui = text.str();
    const auto has = [&ui](const char* piece) { return ui.find(piece) != std::string::npos; };
    CHECK(has("gtk_downloads_panel::toggle(app->downloads_btn_, g_downloads_host,"), "r211-02b: the button opens the list");
    CHECK(has("if (app_window::active()) { app->open_downloads_page(); return; }"), "r211-02b: an app window opens the page");
    CHECK(has("handle_page_message(this, current_tab_, \"perow://downloads/\", \"@internal:\" + config_.bridge_token + \":\" + message)"),
          "r211-02b: a press goes through the page's message");
    CHECK(has("gtk_downloads_panel::update(downloads_panel::rows(downloads_, &g_download_live))"), "r211-02b: the list follows");
    CHECK(has("downloads_panel::may_open_itself(when))") && has("gtk_downloads_panel::started(anchor, g_downloads_host,"),
          "r211-02b: a new download opens the list only when it may");
    CHECK(has("completed && !dest.empty() && !gtk_downloads_panel::is_open()") &&
              has("completed && !gtk_downloads_panel::is_open()) c->app->show_status_toast(\"DOWNLOADED: \""),
          "r211-02b: no message over the open list");
    CHECK(has("    gtk_find_list::tab_selected(tab->web_view);\n    downloads_page_in_front(tab);\n") &&
              has("if (tab == app->current_tab_ || tab == app->split_tab_) downloads_page_in_front(tab);") &&
              has("tab->uri.rfind(\"perow://downloads\", 0) == 0) gtk_downloads_panel::dismiss();"),
          "r211-02b: the list does not stay over the downloads page");
    {
        std::ifstream w(fs::path(__FILE__).parent_path().parent_path() / "src" / "gtk_downloads_panel.hpp", std::ios::binary);
        std::ostringstream widget;
        widget << w.rdbuf();
        CHECK(widget.str().find("gtk_widget_get_pointer(g.window, &wx, &wy);") != std::string::npos &&
                  widget.str().find("gtk_widget_get_pointer(g.pop,") == std::string::npos,
              "r211-02b: the pointer over the list is asked of the window");
    }

#if defined(__linux__) || defined(_WIN32)  // the help row is not in the macOS build
    bool listed = false;
    for (const auto& e : horeyeus::help_page::entries())
        if (std::string(e.ours) == "Downloads under the button") listed = true;
    CHECK(listed, "r211-02b: the help page names the list");
#endif

#if __has_include("../src/downloads_panel.hpp")  // may_open_itself comes with the list itself
    using horeyeus::downloads_panel::When;
    using horeyeus::downloads_panel::may_open_itself;
    CHECK(may_open_itself(When{}), "r211-02b: opens by itself");
    When off; off.setting = false;
    CHECK(!may_open_itself(off), "r211-02b: not when the switch is off");
    When app; app.app_window = true;
    CHECK(!may_open_itself(app), "r211-02b: not in an app window");
    When full; full.full_screen = true;
    CHECK(!may_open_itself(full), "r211-02b: not in full screen");
    When page; page.page_in_front = true;
    CHECK(!may_open_itself(page), "r211-02b: not over the downloads page");
    When other; other.other_popover = true;
    CHECK(!may_open_itself(other), "r211-02b: not over another popover");
#endif
    return 0;
}
