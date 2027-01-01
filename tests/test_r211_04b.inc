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
#endif
    return 0;
}
