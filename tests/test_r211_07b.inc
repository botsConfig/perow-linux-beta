// Tests of item r211_07b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/help_page.hpp"

static std::string r211_07b_source() {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / "browser_ui.cpp", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// A function of browser_ui.cpp: from its first line to the closing brace at the left edge.
static std::string r211_07b_body(const std::string& source, const char* head) {
    const size_t at = source.find(head);
    if (at == std::string::npos) return "";
    const size_t end = source.find("\n}\n", at);
    return end == std::string::npos ? "" : source.substr(at, end - at);
}

static int run_r211_07b_tests() {
    const std::string ui = r211_07b_source();
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };

    const std::string changed = r211_07b_body(ui, "void BrowserApp::on_url_changed(");
    CHECK(has(changed, "if (rows.empty() && suggest_look::engines(app->config_, typed).empty()) app->url_suggest_hide();"),
          "r211_07b: without a row the list still shows Search with");
    CHECK(has(changed, "if (!merged.empty() || !suggest_look::engines(a->config_, m->typed).empty())"),
          "r211_07b: the same when the web suggestions arrive");
    const std::string keys = r211_07b_body(ui, "gboolean BrowserApp::on_url_key_press(");
    CHECK(has(keys, "if (left.empty() && suggest_look::engines("), "r211_07b: the same after Shift+Delete");
    CHECK(has(keys, "!g_scope.rows.empty()") && has(keys, "g_scope.rows.size() - 1"),
          "r211_07b: after Shift+Delete no engine button gets the mark");
    CHECK(has(keys, "if (n > listed && app->url_suggest_sel_ == n - 1) return 1;"), "r211_07b: Down stays on the last button");
    CHECK(has(keys, "if (!listed && app->url_suggest_sel_ == 0) app->url_suggest_select(-1);"),
          "r211_07b: Up from the first button without rows goes into the text");

    const std::string show = r211_07b_body(ui, "void BrowserApp::url_suggest_show(");
    CHECK(has(show, "suggest_look::engines(config_, typed)") && has(show, "url_suggest_values_.push_back(engine.value)"),
          "r211_07b: the values of the buttons stand behind those of the rows");
    CHECK(has(show, "suggest_look::text(s, title)") && !has(show, "fetch_web_suggestions") && !has(show, "expand_keyword") &&
              !has(show, "load_uri") && !has(show, "navigate_"),
          "r211_07b: showing the list asks no engine for anything");
    CHECK(has(show, "!private_tab && web_ctx_ ?") && has(show, "current_tab_->tor_enabled || current_tab_->isolated") &&
              has(show, "gtk_suggest_look::icon(icons, s.value, icon_px)"),
          "r211_07b: an isolated or Tor tab looks no website icon up");
    CHECK(has(show, "g_scope.rows = rows;") && has(show, "if (k) { gtk_widget_destroy(b); break; }"),
          "r211_07b: a button that does not fit is not made and has no value");
    CHECK(has(r211_07b_body(ui, "void BrowserApp::url_suggest_select("), "\"pw-engine-buttons\""),
          "r211_07b: the mark counts rows and buttons");
    CHECK(has(ui, "gtk_label_set_width_chars(reinterpret_cast<GtkLabel*>(address), keep);"),
          "r211_07b: the address keeps at least its host");

#if defined(__linux__)  // the help row is in the Linux build only
    bool help = false;
    for (const auto& e : horeyeus::help_page::entries())
        if (std::string(e.ours) == "Search with another engine") help = true;
    CHECK(help, "r211_07b: Where is it? knows the buttons");
#endif
    return 0;
}
