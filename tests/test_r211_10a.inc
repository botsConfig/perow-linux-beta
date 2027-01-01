// Tests of item r211_10a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
static int run_r211_10a_tests() {
    namespace fs = std::filesystem;
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };

    // D1: the About page and the copied text name the build, not only the version.
    {
        horeyeus::UserConfig cfg;
        horeyeus::AboutInfo info;
        info.version = "1.2.3";
        info.release = "1.2.3-4";
        info.is_beta = false;
        CHECK(has(horeyeus::about_page_html(info, cfg), "PEROW 1.2.3-4</h2>"), "r211-10a: the About header shows the release");
        CHECK(horeyeus::report_text(info).rfind("PEROW 1.2.3-4\n", 0) == 0, "r211-10a: the copied text names the release");
        CHECK(!has(horeyeus::report_text(info), "Beta release"), "r211-10a: no beta line for a stable build");
        for (const char* other : {"9.9.9-1", "", "1.2.30-1"}) {
            info.release = other;
            CHECK(horeyeus::shown_version(info) == "1.2.3", "r211-10a: a release of another version is not shown");
            CHECK(horeyeus::report_text(info).rfind("PEROW 1.2.3\n", 0) == 0, "r211-10a: the copied text keeps the version");
        }
        CHECK(horeyeus::shown_version("1.2.3", "1.2.3") == "1.2.3", "r211-10a: a release equal to the version");
        info.release = "1.2.3-4";
        info.is_beta = true;
        CHECK(has(horeyeus::about_page_html(info, cfg), "PEROW 1.2.3</h2>"), "r211-10a: a beta build keeps the version header");
        CHECK(horeyeus::report_text(info).rfind("PEROW 1.2.3\nBeta release: 1.2.3-4\n", 0) == 0,
              "r211-10a: a beta build keeps the beta line");

        const horeyeus::AboutInfo built = horeyeus::collect(cfg, 0, "", "", "");
        CHECK(has(horeyeus::about_page_html(built, cfg), std::string("PEROW ") + horeyeus::kBetaRelease + "</h2>"),
              "r211-10a: this build's About page names its release");
    }

    // D2: the camera bar resumes; "Continue" is the word for the next step of a setup.
    {
        const std::pair<const char*, const char*> words[] = {{"de", "Fortsetzen"}, {"fr", "Reprendre"}, {"es", "Reanudar"}};
        for (const auto& [lang, word] : words) {
            CHECK(horeyeus::ui_i18n::plain(lang, "Resume") == word, "r211-10a: the word for Resume");
            CHECK(horeyeus::ui_i18n::plain(lang, "Resume") != horeyeus::ui_i18n::plain(lang, "Continue"),
                  "r211-10a: Resume is not the next-step word");
        }
        for (const char* lang : {"ru", "zh"})
            CHECK(horeyeus::ui_i18n::plain(lang, "Resume") != "Resume", "r211-10a: Resume is translated");

        std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / "gtk_capture_bar.hpp", std::ios::binary);
        const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const size_t from = src.find("inline bool capture_refresh() {");
        const size_t to = from == std::string::npos ? from : src.find("\n}", from);
        const std::string body = to == std::string::npos ? std::string() : src.substr(from, to - from);
        CHECK(has(body, "\"Resume\""), "r211-10a: the camera bar says Resume");
        CHECK(!body.empty() && !has(body, "\"Continue\""), "r211-10a: the camera bar never says Continue");
    }
    return 0;
}
