// Tests of item r211_08b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// The browser side links only with 08a's home_day.hpp, so it is checked in the source.
static std::string r211_08b_source() {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / "browser_ui.cpp", std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// The text from `from` to the next `to`, "" when either is missing.
static std::string r211_08b_part(const std::string& s, const std::string& from, const std::string& to) {
    const size_t a = s.find(from);
    if (a == std::string::npos) return {};
    const size_t b = s.find(to, a + from.size());
    return b == std::string::npos ? std::string() : s.substr(a, b - a);
}

static int run_r211_08b_tests() {
    const std::string src = r211_08b_source();
    const auto has = [](const std::string& s, const char* w) { return s.find(w) != std::string::npos; };

    const std::string head = "} else if (trusted && (msg.rfind(\"todo-\", 0) == 0 || msg.rfind(\"home-article-\", 0) == 0) "
                             "&& source_uri.rfind(\"perow://home\", 0) == 0) {";
    const std::string branch = r211_08b_part(src, head, "msg == \"driftline_local_start\"");
    CHECK(!branch.empty(), "r211-08b: trusted, todo- or home-article-, from perow://home");
    CHECK(has(branch, "home_day::handle(") && has(branch, "app->tab_alive(sender)") && has(branch, "only_on(source_uri, answer.script)"),
          "r211-08b: the answer goes to the living sender, and only while it shows the start page");

    const std::string home = r211_08b_part(src, "if (host == \"home\" || host.empty()) {", "build_home_page_html(");
    CHECK(has(home, "g_home_private = true;") && has(home, "t->isolated || t->tor_enabled || app->config_.tor_whole_browser"),
          "r211-08b: the source is told about isolated and Tor tabs before the page is built");

    const std::string source = r211_08b_part(src, "home_day::source() = [this]() {", "g_downloads_push = ");
    CHECK(!source.empty(), "r211-08b: init_ui sets the source");
    const size_t gate = source.find("if (day.is_private) return day;");
    CHECK(gate != std::string::npos && gate < source.find("feeds::feeds(") && gate < source.find("reading_.items()"),
          "r211-08b: nothing saved is read for a private tab");
    CHECK(has(source, "home_day::newest(day.data_root, 5)") && has(source, "unread.resize(3)"), "r211-08b: 5 articles, 3 pages to read");
    CHECK(has(r211_08b_part(src, "BrowserApp::~BrowserApp() {", "++g_filter_generation;"), "home_day::source() = nullptr;"),
          "r211-08b: the source does not outlive the browser");

    bool row = false;
    for (const auto& e : horeyeus::help_page::entries())
        if (std::string(e.ours) == "Your day on the start page") row = std::string(e.href) == "perow://home/";
#if defined(__linux__) || defined(_WIN32)
    CHECK(row, "r211-08b: Where is it? has the row");
#else
    CHECK(!row, "r211-08b: not in the macOS build");
#endif
    return 0;
}
