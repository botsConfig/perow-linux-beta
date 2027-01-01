// Tests of item r211_04b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// The browser half of "What is playing" lives in the window code; what can be tried here is how one finds it.
static int run_r211_04b_tests() {
#if defined(__linux__)
    namespace hp = horeyeus::help_page;
    const auto row = [](const std::string& ours) -> const hp::Entry* {
        for (const auto& e : hp::entries())
            if (ours == e.ours) return &e;
        return nullptr;
    };
    const hp::Entry* list = row("What is playing");
    const hp::Entry* corner = row("Video in the corner");
    CHECK(list && std::string(list->group) == hp::kTabs && std::string(list->menu) == "Toolbar, What is playing",
          "r211-04b: the help page names the button of what is playing");
    CHECK(corner && std::string(corner->group) == hp::kTabs &&
              std::string(corner->menu) == "Quick find, Show the video in the corner",
          "r211-04b: the help page says where the video in the corner is");
    const auto found = [](const hp::Entry* e, const std::string& word) {
        return e && hp::find_text(*e).find(word) != std::string::npos;
    };
    CHECK(found(list, "media controls") && found(list, "sound") && found(list, "music"),
          "r211-04b: what is playing is found by the names of other browsers");
    CHECK(found(corner, "picture-in-picture") && found(corner, "pop out") && found(corner, "pip"),
          "r211-04b: the corner is found as picture-in-picture");

    // ---- the window's side: what cannot run without a window is looked up in its source ----
    const auto source = [](const char* name) {
        std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const std::string ui = source("browser_ui.cpp"), widget = source("gtk_playing.hpp");
    const auto in_ui = [&ui](const char* piece) { return ui.find(piece) != std::string::npos; };
    CHECK(in_ui("select_tab(raw);  // [fix3] 4\n        if (front && front != raw) playing_left(front->web_view);"),
          "r211-04b: a new tab in front leaves the tab that was there");
    CHECK(in_ui("row.site = PrivacyManager::extract_site_host(committed_uri(t->web_view));"),
          "r211-04b: the row names the host of the page shown, not of one still loading");
    CHECK(in_ui("if (!say_why) { video_tools::leave(v); return; }"),
          "r211-04b: the corner that opens by itself never takes the user out of the tab");
    CHECK(widget.find("if (g_list.button == w) g_list = List{};") != std::string::npos,
          "r211-04b: a list whose button is destroyed is forgotten, the button not touched");
#endif
    return 0;
}
