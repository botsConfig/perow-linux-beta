// Tests of item r211_05b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// The tools beside selected text, browser side: the hooks stand where the item says, and no button does anything before
// the tab is looked up again and the website of the page shown is compared. Source checks: the window is not linked here.
#include "../src/help_page.hpp"

static std::string r211_05b_source(const char* name) {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Every part is there, each one after the one before it.
static bool r211_05b_in_order(const std::string& text, const std::vector<std::string>& parts) {
    size_t from = 0;
    for (const std::string& p : parts) {
        const size_t at = text.find(p, from);
        if (at == std::string::npos) return false;
        from = at + p.size();
    }
    return true;
}

// From `head` to the end of that function; "" when it is not there.
static std::string r211_05b_function(const std::string& text, const std::string& head) {
    const size_t from = text.find(head);
    if (from == std::string::npos) return std::string();
    const size_t to = text.find("\n}\n", from);
    return to == std::string::npos ? std::string() : text.substr(from, to - from);
}

static int run_r211_05b_tests() {
    const std::string ui = r211_05b_source("browser_ui.cpp");
    const std::string rebuild = r211_05b_function(ui, "void BrowserApp::rebuild_tab_webview(");
    const std::string attach_call = "gtk_selection_bar::attach(tab->web_view, {&config_,";
    const std::string wheel_call = "horeyeus_signal_connect(tab->web_view, \"scroll-event\"";
    CHECK(r211_05b_in_order(rebuild, {attach_call, wheel_call}), "r211-05b: every view gets the bar, before the wheel handler");

    const size_t from = rebuild.find(attach_call), to = rebuild.find(wheel_call);
    const std::string host = from < to && to != std::string::npos ? rebuild.substr(from, to - from) : std::string();
    CHECK(r211_05b_in_order(host, {"place.url = committed_uri(view);", "place.goudp_tab = !!t->udp;",
                                   "place.app_window = app_window::active();",
                                   "place.full_screen = is_window_fullscreen_ || is_html_fullscreen_;",
                                   "place.is_private = t->isolated || t->tor_enabled || config_.tor_whole_browser;",
                                   "\"pw-selection-site\", new std::string(SitePrefs::host_of(place.url))"}),
          "r211-05b: what the rules are told about the place, and the website kept when the bar opens");

    const size_t act_at = host.find("const selection_bar::Button& button, const std::string& text");
    const std::string act = act_at == std::string::npos ? std::string() : host.substr(act_at);
    const std::string look = "for (const auto& t : tabs_) if (t->web_view == view)";
    const std::string compare = "if (!opened || host.empty() || host != *opened) return;";
    CHECK(r211_05b_in_order(act, {"app_alive_flag()", look, "if (!src) return;", "SitePrefs::host_of(committed_uri(view))", compare,
                                  "switch (button.what)"}),
          "r211-05b: look up, compare, act");
    const size_t compared = act.find(compare);
    for (const char* deed : {"copy_text_to_clipboard(", "open_link_tab(", "select_tab(", "run_action(", "config_.selection_bar",
                             "config_.save()"})
        CHECK(compared != std::string::npos && act.find(deed) != std::string::npos && act.find(deed) > compared,
              std::string("r211-05b: nothing happens before the comparison: ") + deed);
    CHECK(r211_05b_in_order(act, {"Do::Search:", "ui_life::clean_selection(text)", "inherited_tab_mode(src->isolated, src->tor_enabled",
                                  "open_link_tab(src, config_.search_url_for(url_encode(q)), true, m.isolated, m.tor)"}),
          "r211-05b: the search opens in front, with the mode of the tab");
    CHECK(r211_05b_in_order(act, {"Do::Highlight:", "Do::Link:", "if (src != current_tab_) select_tab(src);", "\"highlight\"",
                                  "\"copy_text_link\""}),
          "r211-05b: highlight and link act on the tab the bar stands on");
    CHECK(r211_05b_in_order(act, {"Do::Never:", "if (src->isolated || src->tor_enabled || config_.tor_whole_browser) break;",
                                  "const std::string site = button.value;", "config_.selection_bar_never_sites", "config_.save();", "\"Undo\"",
                                  "if (h != site)", "config_.save();", "Do::Off:", "config_.selection_bar = false;",
                                  "config_.save();"}),
          "r211-05b: a private tab stores no address; both choices are saved, and one is undone");
    // The bar itself keeps its Host on the view as "pw-selection-host": the website needs a key of its own.
    CHECK(ui.find("\"pw-selection-host\"") == std::string::npos, "r211-05b: the data of the bar on the view is left alone");

    CHECK(r211_05b_in_order(r211_05b_function(ui, "void BrowserApp::run_action("),
                            {"else if (id == \"highlight\")", "else if (id == \"selection_tools\")",
                             "gtk_selection_bar::open_for_keyboard(wv);", "else if (id == \"reading_list\")"}),
          "r211-05b: the keyboard action stands after highlight");
    CHECK(r211_05b_in_order(r211_05b_function(ui, "void BrowserApp::select_tab("),
                            {"gtk_selection_bar::close();", "capture_refresh();"}),
          "r211-05b: another tab closes the bar");
    CHECK(r211_05b_in_order(r211_05b_function(ui, "void BrowserApp::on_load_changed("),
                            {"if (ev == WEBKIT_LOAD_COMMITTED) {\n        gtk_find_list::page_changed(view);",
                             "gtk_selection_bar::close(view);", "apply_site_view_settings("}),
          "r211-05b: a new page closes the bar");
    const std::string widget = r211_05b_source("gtk_selection_bar.hpp");
    CHECK(r211_05b_function(ui, "void BrowserApp::on_load_changed(").find("gtk_selection_bar::close();") == std::string::npos &&
              widget.find("if (view && (detail::state().view == view || detail::state().asked == view)) detail::dismiss();") !=
                  std::string::npos &&
              r211_05b_in_order(widget, {"explicit Ask(WebKitWebView* v)", "state().asked = v;", "inline void dismiss() {",
                                         "state().asked = nullptr;"}),
          "r211-05b: a load closes only the bar, or the waiting question, of its own view");
    CHECK(r211_05b_in_order(host, {"case selection_bar::Do::Copy:",
                                   "if (button.value == \"page\") webkit_web_view_execute_editing_command(view, \"Copy\");",
                                   "else copy_text_to_clipboard(text);", "case selection_bar::Do::Result:"}),
          "r211-05b: a selection longer than what was read is copied by the engine");

#if defined(__linux__) || defined(_WIN32)
    const horeyeus::help_page::Entry* row = nullptr;
    for (const auto& e : horeyeus::help_page::entries())
        if (std::string(e.ours) == "Tools for the selected text") row = &e;
    CHECK(row != nullptr && *row->menu, "r211-05b: Where is it? knows the tools and says where they are");
#endif
    return 0;
}
