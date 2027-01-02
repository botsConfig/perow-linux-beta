// Tests of item r12_09b, what the warning on copycat websites keeps: the setting, the file of remembered answers and its
// limits, private tabs, and which visits make a site known. Included by tests/test_unit_2.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
#include "../src/copycat_store.hpp"

static int run_r12_09b_tests() {
    namespace cc = horeyeus::copycat;
    using horeyeus::UserConfig;
    std::error_code ec;
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    const auto slurp = [](const fs::path& file) {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };

    // ---- which visits make a site known
    {
        // Noon, so that a change of the clock moves no visit to another day.
        const std::int64_t noon = 1790000000 - 1790000000 % 86400 + 43200, day = 86400;
        const std::vector<cc::Visit> history = {
            {"https://often.example/a", noon - 5 * day}, {"https://www.often.example/b", noon - 4 * day},
            {"https://often.example/c", noon - 3 * day},
            {"https://sameday.example/", noon - 2 * day}, {"https://sameday.example/x", noon - 2 * day + 60},
            {"https://sameday.example/y", noon - day},
            {"https://undated.example/", 0}, {"https://undated.example/", 0}, {"https://undated.example/", noon},
            {"https://today.example/", noon},
            {"perow://settings/", noon - day}, {"http://127.0.0.1/", noon - day}};
        const cc::Visits v = cc::count_visits(history);
        CHECK(v.often == std::vector<std::string>{"often.example"}, "r12-09b: three different days, subdomains together");
        const long today = cc::local_day(noon);
        CHECK(cc::used_before(v, "often.example", today) && cc::used_before(v, "sameday.example", today), "r12-09b: visited before");
        CHECK(!cc::used_before(v, "today.example", today) && !cc::used_before(v, "undated.example", today) &&
                  !cc::used_before(v, "never.example", today),
              "r12-09b: only today, or no time, is no earlier day");
        CHECK(v.first_day.size() == 4, "r12-09b: own pages and addresses are not counted");

        // ---- one warning: login, bookmark, history, built-in
        std::vector<cc::Visit> three;
        for (int d = 1; d <= 3; ++d) three.emplace_back("https://paypaz.com/", noon - d * day);
        const cc::Index index = cc::build_index(three);
        cc::Fresh fresh;
        const auto warned = [&](const std::string& url) {
            const auto w = cc::choose(url, fresh.sites, index, today);
            return w ? w->known + "|" + std::to_string(static_cast<int>(w->source)) : std::string();
        };
        cc::refresh(fresh, {}, {});
        CHECK(warned("https://paypax.com/") == "paypaz.com|2", "r12-09b: a site of the history before the built-in list");
        CHECK(warned("https://paypaz.com/").empty(), "r12-09b: a site of the history is never warned about");
        cc::refresh(fresh, {"https://paypay.com/"}, {});
        CHECK(warned("https://paypax.com/") == "paypay.com|1", "r12-09b: a bookmark before the history");
        cc::refresh(fresh, {"https://paypay.com/"}, {"paypaw.com"});
        CHECK(warned("https://paypax.com/") == "paypaw.com|0", "r12-09b: a saved login first");
        CHECK(warned("https://paypay.com/").empty() && warned("https://paypaw.com/").empty(),
              "r12-09b: a bookmark or a login is never warned about");
        cc::refresh(fresh, {}, {});
        CHECK(warned("https://paypax.com/") == "paypaz.com|2", "r12-09b: locked again: the login is not read");
    }

    // ---- the file of the answers
    {
        const fs::path dir = test_tmp_path("r12-09b-answers");
        fs::remove_all(dir, ec);
        fs::create_directories(dir);
        const fs::path file = cc::answers_file(dir);
        CHECK(file.filename() == "known-sites.txt" && cc::read_answers(dir).empty() && cc::sites_html(dir).empty(),
              "r12-09b: nothing remembered, nothing listed");

        cc::Answers run;
        run.remember(dir, "rnybank.test", true);
        CHECK(run.answered(dir, "rnybank.test") && !fs::exists(file), "r12-09b: a private tab writes nothing");
        CHECK(!cc::Answers().answered(dir, "rnybank.test"), "r12-09b: and is forgotten when PEROW closes");
        run.forget(dir, "rnybank.test", true);
        CHECK(!run.answered(dir, "rnybank.test") && !fs::exists(file), "r12-09b: Undo in a private tab");

        run.remember(dir, "paypa1.com", false);
        CHECK(slurp(file) == "paypa1.com\n" && cc::Answers().answered(dir, "paypa1.com"), "r12-09b: kept for the next start");
        run.remember(dir, "paypa1.com", false);
        run.remember(dir, "secret.example", true);
        CHECK(slurp(file) == "paypa1.com\n", "r12-09b: once each, and still nothing of a private tab");
        CHECK(!cc::change_answers(dir, "www.paypa1.com", true) && !cc::change_answers(dir, "<b>", true) &&
                  !cc::change_answers(dir, "", true) && slurp(file) == "paypa1.com\n",
              "r12-09b: only a base domain is written");
        run.forget(dir, "paypa1.com", false);
        CHECK(slurp(file).empty() && !cc::Answers().answered(dir, "paypa1.com"), "r12-09b: Undo takes it out again");

        CHECK(cc::parse_answers("a.example\r\n\n<script>\nwww.b.example\nlocalhost\na.example\nc.example") ==
                  std::vector<std::string>({"a.example", "c.example"}),
              "r12-09b: other lines of the file are left out");
        std::string many;
        for (std::size_t i = 0; i < cc::kMaxAnswers + 20; ++i) many += "s" + std::to_string(i) + ".example\n";
        CHECK(cc::parse_answers(many).size() == cc::kMaxAnswers && cc::parse_answers(many).front() == "s20.example",
              "r12-09b: at most 500, the newest");
        { std::ofstream(file, std::ios::binary) << many; }
        cc::change_answers(dir, "newest.example", true);
        const std::vector<std::string> after = cc::read_answers(dir);
        CHECK(after.size() == cc::kMaxAnswers && after.back() == "newest.example" && after.front() == "s21.example",
              "r12-09b: a full list loses the oldest");
        { std::ofstream(file, std::ios::binary) << std::string(cc::kMaxAnswerBytes * 2, 'x') + "\nlate.example\n"; }
        CHECK(cc::read_answers(dir).empty(), "r12-09b: no more of the file is read than it can hold");

        { std::ofstream(file, std::ios::binary) << "a.example\nb.example\n"; }
        const std::string html = cc::sites_html(dir);
        CHECK(has(html, "<summary>Sites you know (2)</summary>") && has(html, "cfg_copycat_remove:a.example") &&
                  has(html, "aria-label=\"Remove b.example\""),
              "r12-09b: the list in Settings");
        horeyeus::keybinds::Keymap keys;
        horeyeus::site_modes::Rules rules;
        UserConfig s;
        CHECK(horeyeus::port::apply_setting("cfg_copycat_remove:a.example", s, keys, rules, dir.string()).handled &&
                  slurp(file) == "b.example\n",
              "r12-09b: Remove in Settings");
        horeyeus::port::apply_setting("cfg_copycat_remove:../x", s, keys, rules, dir.string());
        CHECK(slurp(file) == "b.example\n", "r12-09b: a name that is not listed changes nothing");
        fs::remove_all(dir, ec);
    }

    // ---- the setting
    {
        const fs::path dir = test_tmp_path("r12-09b-settings");
        fs::create_directories(dir);
        const fs::path ini = UserConfig().config_path();
        const fs::path keep = dir / "config.before";
        const bool had = fs::copy_file(ini, keep, fs::copy_options::overwrite_existing, ec);
        horeyeus::keybinds::Keymap keys;
        horeyeus::site_modes::Rules rules;
        UserConfig s;
        CHECK(s.copycat_warning, "r12-09b: on by default");
        const auto r = horeyeus::port::apply_setting("cfg_copycat:0", s, keys, rules, dir.string());
        UserConfig off;
        off.load();
        CHECK(r.handled && !s.copycat_warning && !off.copycat_warning, "r12-09b: the message turns it off and saves");
        horeyeus::port::apply_setting("cfg_copycat:1", s, keys, rules, dir.string());
        UserConfig again;
        again.copycat_warning = false;
        again.load();
        CHECK(again.copycat_warning, "r12-09b: and on again");
        if (had) fs::copy_file(keep, ini, fs::copy_options::overwrite_existing, ec);
        else fs::remove(ini, ec);
        fs::remove_all(dir, ec);
    }
    CHECK(horeyeus::page_messages::find("cfg_copycat:") && horeyeus::page_messages::find("cfg_copycat_remove:"),
          "r12-09b: the messages are on the list");
    CHECK(horeyeus::settings_follow::table().count("copycat_warning") == 1, "r12-09b: other windows know the setting");
#if defined(__linux__)
    {
        bool listed = false;
        for (const auto& k : horeyeus::changed_settings::all_known())
            listed = listed || (k.key == "copycat_warning" && k.linux_only);
        CHECK(listed, "r12-09b: listed under settings you changed");
        UserConfig c;
        horeyeus::ExtensionsManager exts;
        const std::string page = horeyeus::build_settings_page_html(c, exts, "privacy");
        CHECK(has(page, "data-post=\"cfg_copycat\" checked") && has(page, "Warn about copycat websites"),
              "r12-09b: the switch is in Settings, on");
    }
#endif
    return 0;
}
