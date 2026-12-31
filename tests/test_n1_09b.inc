// Tests of item n1_09b. Included by tests/test_suite.cpp after the CHECK macro.
static int run_n1_09b_tests() {
    int bad = 0;
    const auto defect = [&](bool ok, const char* what) {
        if (!ok) { std::cerr << "[FAIL] " << what << "\n"; ++bad; }
    };
    const fs::path dir = test_tmp_path("n1-09b-saved");
    fs::create_directories(dir);
    { std::ofstream f(dir / "trackers.txt"); f << "doubleclick.net\nhotjar.com\n"; }
    {
        horeyeus::PrivacyManager pm;
        pm.init_directories(dir.string());
        defect(pm.stats().observed_trackers == 0, "09b restored log: saved hosts are counted as seen since the start");
    }
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / "browser_ui.cpp", std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const size_t a = src.find("} else if (msg.rfind(\"resources:\", 0) == 0) {");
    const size_t b = src.find("PAGE LOAD AND NAVIGATION CALLBACKS", a);
    defect(a != std::string::npos && b != std::string::npos, "09b: the resources branch is found");
    if (a != std::string::npos && b != std::string::npos)
        defect(src.substr(a, b - a).find("note_blocked") == std::string::npos,
               "09b strict cookie blocking: hosts that did load are counted as blocked");
    defect(src.find(".covers(") != std::string::npos, "09b list without the host: the filter list is never asked what it stops");
    return bad == 0 ? 0 : 1;
}
