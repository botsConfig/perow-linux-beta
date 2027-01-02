// Tests of item n3_00b (a tab's view shown outside the tab area; toolbar ranks 2 to 4). Included by tests/test_suite.cpp
// after the CHECK macro.
#if defined(__linux__)
#include "../src/held_view.hpp"
#endif

#include "../src/toolbar_choice.hpp"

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
    // The order is in toolbar_choice.hpp: every button has a step of its own, the one of what is playing goes first.
    namespace tb = horeyeus::toolbar_choice;
    const char* const order[] = {"playing", "ai", "passwords", "side", "command", "downloads", "forward", "home", "shield", "extensions"};
    int step = 0;
    for (const char* name : order)
        CHECK(tb::hide_rank(name) == ++step && rank.find(std::string(", \"") + name + "\"}") != std::string::npos,
              std::string("n3-00b: the step at which a button gives way: ") + name);
    CHECK(tb::kHideCount == step && rank.find("toolbar_choice::hide_rank(name)") != std::string::npos && rank.find("sec_badge_") == std::string::npos,
          "n3-00b: no other button gives way");
    CHECK(tb::hide_rank("settings") == 0 && tb::hide_rank("menu") == 0 && tb::hide_rank("reload") == 0, "n3-00b: these always stay");
    const std::string fit = n3_00b_body(ui, "\nvoid BrowserApp::fit_homebar_to_window(");
    CHECK(fit.find("int extra[toolbar_choice::kHideCount + 1] = {};") != std::string::npos && fit.find("r <= toolbar_choice::kHideCount; ++r") != std::string::npos &&
              fit.find("int tier = toolbar_choice::kHideCount;") != std::string::npos && fit.find("t <= toolbar_choice::kHideCount; ++t") != std::string::npos,
          "n3-00b: the fit counts every step");
    // No comparison of the step with a number: the two outside the fit ask for the step of their button.
    const std::string name = "homebar_fit_tier_ ";
    for (size_t at = ui.find(name); at != std::string::npos; at = ui.find(name, at + name.size())) {
        const std::string after = ui.substr(at + name.size(), 4);
        const size_t digit = after.find_first_of("0123456789");
        CHECK(digit == std::string::npos || after.find_first_of("<>=!") != 0, "n3-00b: no comparison with a step number");
    }
    CHECK(ui.find("homebar_fit_tier_ < homebar_fit_rank(downloads_btn_)") != std::string::npos &&
              ui.find("homebar_fit_tier_ >= homebar_fit_rank(forward_btn_)") != std::string::npos,
          "n3-00b: room for the downloads button and the extra lines of the menu");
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
