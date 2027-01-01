// Tests of item r211_03b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// Link preview, browser side: the help row, and that each hook stands where it has to. Nothing here calls the card.
#include "../src/help_page.hpp"

static std::string r211_03b_source(const char* name) {
    std::ifstream in(std::filesystem::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The part of `ui` from `from` up to the next `to`; "" when either is missing.
static std::string r211_03b_part(const std::string& ui, const std::string& from, const std::string& to) {
    const size_t a = ui.find(from);
    const size_t b = a == std::string::npos ? a : ui.find(to, a + from.size());
    return b == std::string::npos ? std::string() : ui.substr(a, b - a);
}

// `first` and then `second` are both in `part`.
static bool r211_03b_order(const std::string& part, const std::string& first, const std::string& second) {
    const size_t a = part.find(first);
    return a != std::string::npos && part.find(second, a) != std::string::npos;
}

static int run_r211_03b_tests() {
    const std::string page = horeyeus::help_page::page_html(horeyeus::UserConfig(), horeyeus::keybinds::Keymap());
#if defined(__linux__) || defined(_WIN32)
    CHECK(page.find("Preview a link") != std::string::npos && page.find("Preview Link") != std::string::npos,
          "r211-03b: Where is it? names the link preview");
#else
    CHECK(page.find("Preview a link") == std::string::npos, "r211-03b: no preview row outside Linux");
#endif

    const std::string ui = r211_03b_source("browser_ui.cpp");
    const std::string policy = r211_03b_part(ui, "gboolean BrowserApp::on_decide_policy(", "\n}\n");
    CHECK(r211_03b_order(policy, "gtk_perow_access::navigation(", "peek::wants(") &&
              r211_03b_order(policy, "peek::wants(", "const ui_life::LinkOpen lo = ui_life::link_open_mode(\n            webkit_navigation_action_get_navigation_type(action) == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED,\n            webkit_navigation_action_is_user_gesture"),
          "r211-03b: Alt+click opens the card after the security checks and before Ctrl+click");
    const std::string run = r211_03b_part(ui, "void BrowserApp::run_action(", "if (id == \"tab_switcher\")");
    CHECK(r211_03b_order(run, "peek::for_action(id)", "WebKitWebView* wv ="),
          "r211-03b: a shortcut settles the card before it picks the view it works on");
    const std::string keys = r211_03b_part(ui, "gboolean BrowserApp::on_window_key_press(", "gboolean BrowserApp::on_window_key_release(");
    CHECK(r211_03b_order(keys, "gtk_peek::view(); card && !app->is_html_fullscreen_", "// A video that fills the tab goes back first."),
          "r211-03b: Escape reaches the card first");
    const std::string select = r211_03b_part(ui, "void BrowserApp::select_tab(", "current_tab_ = tab;");
    CHECK(r211_03b_order(select, "gtk_find_list::tab_selected(", "held_view::put_back(gtk_peek::view());"),
          "r211-03b: another tab in front leaves the card's page as a tab");
    const std::string menu = r211_03b_part(ui, "void BrowserApp::life_extend_context_menu(", "\n}\n");
    CHECK(r211_03b_order(menu, "life_menu_add(\"Open Link in New Tab\", 0, link_uri);", "life_menu_add(\"Preview Link\", 8, link_uri)") &&
              menu.find("a->kind == 8") != std::string::npos,
          "r211-03b: Preview Link in the menu of a link");
    const std::string failed = r211_03b_part(ui, "gboolean BrowserApp::on_load_failed(", "load failed, code ");
    CHECK(r211_03b_order(failed, "is_download_handoff_failure(", "g_peek.close(view)"), "r211-03b: a download closes the card");
    // ---- the fix round ----
    CHECK(r211_03b_order(failed, "!gtk_peek::has_shown()", "g_peek.close(view)"),
          "r211-03b: a download link on a page in the card leaves the card open");
    const std::string card = r211_03b_source("gtk_peek.hpp");
    CHECK(r211_03b_order(card, "g_card.shown = false;", "if (event == WEBKIT_LOAD_COMMITTED) detail::g_card.shown = true;"),
          "r211-03b: every card starts without a page and notes its first one");
    CHECK(r211_03b_order(card, "\"focus\", reinterpret_cast<GCallback>(detail::tabbed_into)", "gtk_widget_set_sensitive") &&
              r211_03b_order(card, "gtk_widget_grab_focus(page);", "gtk_widget_event(page, event);"),
          "r211-03b: Tab into the page of the card gives the page the key");
    const std::string active = r211_03b_part(ui, "void BrowserApp::navigate_active(", "\n}\n");
    CHECK(r211_03b_order(active, "peek_dismiss();", "load_uri_in_tab(current_tab_, raw_input);"),
          "r211-03b: a bookmark or Home closes the card before the page behind loads");
    const std::string typed = r211_03b_part(ui, "void BrowserApp::navigate_typed(", "\n}\n");
    CHECK(r211_03b_order(typed, "peek_dismiss();", "site_modes::rules_apply("),
          "r211-03b: a typed address closes the card before a website's mode rebuilds the tab");
    CHECK(r211_03b_order(ui, "app->select_tab(sender);  // [peek]", "app->rebuild_tab_webview(sender,true,msg==\"tor_retry\");"),
          "r211-03b: Try again in the card brings its tab in front before the rebuild");
    const std::string corner = r211_03b_part(ui, "void BrowserApp::playing_to_corner(", "video_tools::fill_script()");
    CHECK(r211_03b_order(corner, "if (view == gtk_peek::view()) g_peek.keep(view);", "video_tools::leave(view);"),
          "r211-03b: Show in the corner makes a tab of the card first");
    CHECK(r211_03b_source("gtk_theme_css.hpp").find("box-shadow: 0px 0px 0px 1px \" << bar") != std::string::npos,
          "r211-03b: the card has a second ring in the bar colour");
    CHECK(r211_03b_order(ui, "gtk_peek::build(page_overlay, notebook_,", "page_question_gtk::set_tab_area(page_overlay);"),
          "r211-03b: the card lies under a page's question");
    CHECK(ui.find("gtk_peek::update(t.web_view, t.title == \"New Tab\" ? std::string() : t.title, committed_uri(t.web_view), loading)") !=
              std::string::npos,
          "r211-03b: the card's address is that of the page shown");
    return 0;
}
