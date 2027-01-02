// Tests of item n3_00b (a tab's view shown outside the tab area; toolbar ranks 2 to 4). Included by tests/test_suite.cpp
// after the CHECK macro.
#if defined(__linux__)
#include "../src/held_view.hpp"
#endif

static std::string n3_00b_source(const char* name) {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
// One member function, from its signature to the closing brace in the first column.
static std::string n3_00b_body(const std::string& source, const std::string& signature) {
    const size_t from = source.find(signature);
    if (from == std::string::npos) return std::string();
    const size_t to = source.find("\n}\n", from);
    return to == std::string::npos ? std::string() : source.substr(from, to - from);
}
static size_t n3_00b_count(const std::string& text, const std::string& what) {
    size_t n = 0;
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size())) ++n;
    return n;
}

static int n3_00b_test_calls() {
    const std::string ui = n3_00b_source("browser_ui.cpp");
    auto has = [&](const char* function, const char* lines) {
        return n3_00b_body(ui, std::string("\nvoid BrowserApp::") + function + "(").find(lines) != std::string::npos;
    };
    CHECK(has("select_tab", "if (tab == split_tab_) { swap_split_tabs(); return; }\n    held_view::put_back(tab->web_view);\n"),
          "n3-00b: a selected tab gets its view back, after the split pane is dealt with");
    CHECK(has("split_with_tab", "if (split_tab_ == tab) return;\n    held_view::put_back(tab->web_view);\n"),
          "n3-00b: the split pane takes a held view from the tab area");
    CHECK(has("close_tab", "held_view::put_back(tab->web_view);\n    if (split_tab_ && (tab == split_tab_ || tab == current_tab_)) "
                           "close_split_screen();"),
          "n3-00b: a closed tab takes its view back first");
    CHECK(has("rebuild_tab_webview", "held_view::put_back(tab->web_view);\n    bool was_split = (tab == split_tab_);"),
          "n3-00b: a view is rebuilt only from the tab area");
    CHECK(has("unload_tab", "held_view::put_back(t->web_view);  // a held view is not emptied where it is shown\n"
                            "        memory_saver_put_to_sleep(t);"),
          "n3-00b: Unload tab takes the view back before emptying it");
    // The preview card and the like put their own view back (gtk_*::view()); those calls are counted apart.
    CHECK(n3_00b_count(ui, "held_view::put_back(") - n3_00b_count(ui, "held_view::put_back(gtk_") == 7,  // 6th, 7th: the corner ends
          "n3-00b: no other place puts a view back");
    CHECK(has("playing_read", "const bool back = info.unfilled && gtk_playing::corner_view() == v;\n"
                              "        if (back) held_view::put_back(v);"),
          "n3-00b: only the corner's own view goes back when its page takes the video back");
    CHECK(has("playing_page_left", "if (gtk_playing::corner_view() == view) held_view::put_back(view);"),
          "n3-00b: only the corner's own view goes back when its page is left");

    // ---- a held view counts as shown
    CHECK(ui.find("t.get() == app->split_tab_ || held_view::is_held(t->web_view) ||") != std::string::npos,
          "n3-00b: the memory saver timer leaves a held view loaded");
    CHECK(ui.find("tab == app->split_tab_ || held_view::is_held(view) ||") != std::string::npos,
          "n3-00b: so does the answer of the page, which comes later");
    CHECK(ui.find("return t == current_tab_ || t == split_tab_ || held_view::is_held(t->web_view); },") != std::string::npos,
          "n3-00b: for a tab that reloads itself a held view is in front");
    return 0;
}

static int n3_00b_test_ranks() {
    const std::string ui = n3_00b_source("browser_ui.cpp");
    const std::string rank = n3_00b_body(ui, "\nint BrowserApp::homebar_fit_rank(");
    CHECK(rank.find("if (w == share_btn_) return 2;") != std::string::npos && rank.find("sec_badge_") == std::string::npos && rank.find("w == ai_btn_) return 3;") != std::string::npos &&
              rank.find("w == extensions_btn_) return 4;") != std::string::npos,
          "n3-00b: the buttons that had ranks 1 to 3 have 2 to 4");
    CHECK(rank.find("if (w == playing_btn_) return 1;") != std::string::npos && n3_00b_count(rank, "return 1;") == 1,
          "n3-00b: rank 1 is for the button of what is playing alone");
    const std::string fit = n3_00b_body(ui, "\nvoid BrowserApp::fit_homebar_to_window(");
    CHECK(fit.find("int extra[5] = {0, 0, 0, 0, 0};") != std::string::npos && fit.find("r <= 4; ++r") != std::string::npos &&
              fit.find("int tier = 4;") != std::string::npos && fit.find("t <= 4; ++t") != std::string::npos,
          "n3-00b: the fit counts four tiers");
    // Every comparison of the tier with a number: the two that were < 2 and > 0.
    size_t with_number = 0;
    const std::string name = "homebar_fit_tier_ ";
    for (size_t at = ui.find(name); at != std::string::npos; at = ui.find(name, at + name.size())) {
        const std::string after = ui.substr(at + name.size(), 4);
        const size_t digit = after.find_first_of("0123456789");
        if (digit == std::string::npos || after.find_first_of("<>=!") != 0) continue;
        CHECK(after.rfind("< 3", 0) == 0 || after.rfind("> 1", 0) == 0, "n3-00b: no comparison with an old tier number");
        ++with_number;
    }
    CHECK(with_number == 2, "n3-00b: room for the downloads button and the extra lines of the menu");
    return 0;
}

// The list of held views, without a screen: the entries are made by hand, no widget is touched.
static int n3_00b_test_held() {
#if defined(__linux__)
    namespace hv = horeyeus::held_view;
    int one = 0, two = 0;
    auto* a = reinterpret_cast<WebKitWebView*>(&one);
    auto* b = reinterpret_cast<WebKitWebView*>(&two);
    CHECK(!hv::is_held(a) && !hv::is_held(nullptr), "n3-00b: nothing is held at the start");
    hv::put_back(a);
    hv::put_back(nullptr);
    CHECK(hv::holders().empty(), "n3-00b: putting back what is not held changes nothing");
    int backs = 0;
    bool held_inside = true;
    hv::holders()[a] = [&]() {
        ++backs;
        held_inside = hv::is_held(a);
        hv::put_back(a);
    };
    hv::holders()[b] = []() {};
    hv::put_back(a);
    CHECK(backs == 1 && !held_inside && !hv::is_held(a), "n3-00b: back once, and no longer held while it goes back");
    CHECK(hv::is_held(b), "n3-00b: another held view stays where it is");
    hv::holders()[a] = [&]() { ++backs; };
    hv::forget_destroyed(reinterpret_cast<GtkWidget*>(&one), nullptr);
    CHECK(!hv::is_held(a) && backs == 1 && hv::is_held(b), "n3-00b: a destroyed view is forgotten, nothing is moved");
    hv::forget_destroyed(reinterpret_cast<GtkWidget*>(&two), nullptr);
    CHECK(hv::holders().empty(), "n3-00b: no entry is left behind");
#endif
    return 0;
}

static int run_n3_00b_tests() {
    if (int r = n3_00b_test_calls()) return r;
    if (int r = n3_00b_test_ranks()) return r;
    return n3_00b_test_held();
}
