// The kept block lists (ad_lists.hpp), the rule cap of the converter and the stored form of the host index. Included by
// tests/test_unit_1.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/ad_lists.hpp"
#include "../src/changed_settings.hpp"
#include "../src/filter_hosts.hpp"

static int run_r12_03a_tests() {
    namespace al = horeyeus::ad_lists;
    using horeyeus::UserConfig;
    const auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };
    const std::string own = test_tmp_path("r12-03a-list.txt").string();
    std::ofstream(own) << "||a.test^\n";

    // ---- who is asked, and the modes ----
    {
        UserConfig fresh;
        CHECK(al::should_ask(fresh) && al::mode(fresh) == al::Mode::Off, "r12-03a: a new user is asked, nothing is on");
        UserConfig updating;
        updating.adblock_enabled = true;
        CHECK(al::should_ask(updating), "r12-03a: switched on without a file: asked");
        UserConfig mine;
        mine.adblock_enabled = true;
        mine.filter_list_path = own;
        CHECK(!al::should_ask(mine) && al::mode(mine) == al::Mode::Own, "r12-03a: an own file is left alone");
        mine.filter_list_path = own + ".gone";
        CHECK(al::mode(mine) == al::Mode::OwnMissing && !al::should_ask(mine), "r12-03a: own file missing");

        UserConfig c = fresh;
        al::answer(c, false);
        CHECK(!al::should_ask(c) && al::mode(c) == al::Mode::Off && c.adblock_source.empty(), "r12-03a: no");
        c = fresh;
        al::answer(c, true);
        CHECK(c.adblock_asked && al::mode(c) == al::Mode::Auto, "r12-03a: yes");
        c = fresh;
        al::switch_to(c, true);
        CHECK(c.adblock_asked && al::mode(c) == al::Mode::Auto, "r12-03a: the switch takes the kept lists");
        al::switch_to(c, false);
        CHECK(al::mode(c) == al::Mode::Off && !al::should_ask(c), "r12-03a: and off again");
        al::set_own_file(c, own);
        CHECK(c.adblock_source == "own" && c.filter_list_path == own && c.adblock_asked, "r12-03a: own file set");
        al::switch_to(c, true);
        CHECK(al::mode(c) == al::Mode::Own, "r12-03a: the switch keeps the own file");
        al::set_own_file(c, "");
        CHECK(al::mode(c) == al::Mode::Auto, "r12-03a: own file removed while on: the kept lists");
        al::set_own_file(c, "");
        CHECK(c.adblock_source.empty(), "r12-03a: an empty path without an own file leaves no source");

        UserConfig keys;
        CHECK(has(keys.export_config_text(), "adblock_source=\n") && has(keys.export_config_text(), "adblock_asked=0\n"),
              "r12-03a: both keys are written");
        CHECK(horeyeus::settings_follow::table().at("adblock_source") == horeyeus::settings_follow::kFilter &&
                  horeyeus::settings_follow::table().at("adblock_asked") == horeyeus::settings_follow::kPages &&
                  horeyeus::changed_settings::not_listed().count("adblock_source") == 1,
              "r12-03a: other windows know the keys");
    }

    // ---- the lists and the request ----
    {
        const auto en = al::lists_for("en"), de = al::lists_for("de");
        CHECK(en.size() == 2 && de.size() == 3 && std::string(de[2].id) == "easylistgermany" && !en[0].tracker && en[1].tracker,
              "r12-03a: lists per language");
        CHECK(al::address(en[0], "") == "https://easylist.to/easylist/easylist.txt", "r12-03a: address");
        CHECK(al::address(en[1], "http://127.0.0.1:8000/") == "http://127.0.0.1:8000/easylist/easyprivacy.txt", "r12-03a: test server");
        for (const char* bad : {"http://example.com", "http://127.0.0.1:1@example.com", "https://127.0.0.1:1"})
            CHECK(al::address(en[0], bad).rfind("https://easylist.to/", 0) == 0, std::string("r12-03a: not a test address: ") + bad);

        const auto line = [](const std::vector<std::string>& a) {
            std::string s;
            for (const auto& x : a) s += x + " ";
            return s;
        };
        const auto args = al::curl_args(al::address(en[0], ""), "Mozilla/5.0", "", "/x/out", 60);
        const std::string s = line(args);
        CHECK(args[1] == "-q" && has(s, "-o /x/out ") && has(s, "--proto =https --proto-redir =https --max-redirs 5 ") &&
                  has(s, "--max-filesize 10485760 ") && has(s, "Accept: text/plain,*/*;q=0.5"),
              "r12-03a: the request");
        for (const char* no : {"PEROW", "perow", "2.12", "--cookie", "Cookie", "ETag", "--etag", "If-", "--referer", ";auto", "--proxy", "-b ", "-z "})
            CHECK(!has(s, no), std::string("r12-03a: the request has no ") + no);
        const std::string tor = line(al::curl_args("https://easylist.to/a", "M", "socks5h://127.0.0.1:9050", "o", 60));
        CHECK(has(tor, "--proxy socks5h://127.0.0.1:9050 --noproxy  "), "r12-03a: through Tor");
        CHECK(has(line(al::curl_args("http://127.0.0.1:8000/a", "M", "", "o", 60)), "--proto =http,https"), "r12-03a: test server may be http");
    }

    // ---- what is accepted ----
    {
        std::string good = "[Adblock Plus 2.0]\n! comment\n";
        while (good.size() < 60 * 1024) good += "||ads.example^\n";
        int halves = 0;
        CHECK(al::check(good, 100, 0, halves) == al::Verdict::Take, "r12-03a: a good list");
        CHECK(al::check("<html>" + good, 100, 0, halves) == al::Verdict::Refuse, "r12-03a: no header");
        CHECK(al::check("", 0, 0, halves) == al::Verdict::Refuse, "r12-03a: empty");
        CHECK(al::check("[Adblock Plus 2.0]\n", 100, 0, halves) == al::Verdict::Refuse, "r12-03a: too small");
        CHECK(al::check(good + std::string(20 * 1024 * 1024, 'a'), 100, 0, halves) == al::Verdict::Refuse, "r12-03a: too big");
        CHECK(al::check(good + "\xff\n", 100, 0, halves) == al::Verdict::Refuse, "r12-03a: not UTF-8");
        CHECK(al::check(good, 50, 100, halves) == al::Verdict::Take && halves == 0, "r12-03a: half is enough");
        CHECK(al::check(good, 49, 100, halves) == al::Verdict::KeepOld && halves == 1, "r12-03a: less than half");
        CHECK(al::check(good, 49, 100, halves) == al::Verdict::KeepOld && halves == 2, "r12-03a: again");
        CHECK(al::check(good, 49, 100, halves) == al::Verdict::Take && halves == 0, "r12-03a: the third is believed");
        CHECK(al::rule_lines("[Adblock Plus 2.0]\n! c\n\n  \r\n||a^\r\n##.x\nplain") == 3, "r12-03a: rule lines");
    }

    // ---- times and names ----
    {
        al::State s;
        const int64_t now = 2000000000;
        CHECK(al::due(s, now), "r12-03a: never loaded: due");
        CHECK(al::next_due(now, 0) == now + 4 * 86400 && al::next_due(now, 86400) == now + 5 * 86400, "r12-03a: 4 days and up to one more");
        s.due = al::next_due(now, 5);
        CHECK(!al::due(s, now) && al::due(s, s.due), "r12-03a: due at its time");
        CHECK(al::due(s, now - 100 * 86400), "r12-03a: a clock set back does not stop it");
        s.problem = "offline";
        s.tried = now;
        s.due = 0;
        CHECK(!al::due(s, now + 6 * 3600 - 1) && al::due(s, now + 6 * 3600) && al::due(s, now - 10), "r12-03a: 6 hours after a failure");
        CHECK(al::first_wait_seconds(0) == 300 && al::first_wait_seconds(600) == 900 && al::first_wait_seconds(601) == 300,
              "r12-03a: first wait");
        const std::string a = al::filter_name("ads", "h1", "2.46");
        CHECK(a.rfind("ads-", 0) == 0 && a.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos &&
                  a == al::filter_name("ads", "h1", "2.46"),
              "r12-03a: filter name");
        CHECK(a != al::filter_name("trackers", "h1", "2.46") && a != al::filter_name("ads", "h2", "2.46") &&
                  a != al::filter_name("ads", "h1", "2.48"),
              "r12-03a: the name changes with each input");
        CHECK(al::content_hash("a") != al::content_hash("b"), "r12-03a: hash");
    }

    // ---- the state file ----
    {
        al::State s;
        s.renewed = 5;
        s.tried = 6;
        s.due = 7;
        s.problem = "refused";
        s.rules = 143000;
        s.left_out = 1204;
        s.rules_for = "ads-1 \"q\" \\ \n";
        s.lists = {{"easylist", "abc", 88359, 2}, {"easyprivacy", "def", 58131, 0}};
        const std::string text = al::write_state(s);
        const al::State r = al::read_state(text);
        CHECK(al::write_state(r) == text && r.lists.size() == 2 && r.lists[0].halves == 2 && r.rules_for == s.rules_for,
              "r12-03a: state round trip");
        CHECK(al::write_state(al::read_state(al::write_state(al::State()))) == al::write_state(al::State()), "r12-03a: empty state");
        for (const std::string& bad : {std::string(), std::string("nonsense"), text.substr(0, text.size() / 2), text + "x",
                                       std::string("{\"renewed\":\"a\"}"), std::string("{\"problem\":\"x\",\"rules\":3}")}) {
            const al::State e = al::read_state(bad);
            CHECK(e.renewed == 0 && e.rules == 0 && e.lists.empty() && e.problem.empty(), "r12-03a: damaged state is empty");
        }
    }

    // ---- what the pages show ----
    {
        UserConfig c;
        al::Live live;
        CHECK(al::view(c, live, "en").state == "off" && has(al::view(c, live, "de").text, "Three block lists"), "r12-03a: off");
        al::answer(c, true);
        live.loading = true;
        CHECK(al::view(c, live, "en").state == "loading", "r12-03a: loading");
        live.loading = false;
        live.state.problem = "offline";
        CHECK(al::view(c, live, "en").state == "offline" && al::view(c, live, "en").retry, "r12-03a: offline");
        live.state.problem = "refused";
        CHECK(al::view(c, live, "en").state == "refused", "r12-03a: refused");
        live.state.problem.clear();
        live.ready = true;
        live.state.renewed = 1798812345;
        live.state.rules = 143000;
        live.state.left_out = 1204;
        const al::View v = al::view(c, live, "de");
        CHECK(v.state == "ready" && v.renew && !v.retry && has(v.lists_line, "EasyList Germany") && has(v.lists_line, "Renewed ") &&
                  has(v.lists_line, "143,000 rules.") && v.left_line == "1,204 rules did not fit and are not used.",
              "r12-03a: ready");
        UserConfig mine;
        mine.adblock_enabled = true;
        mine.filter_list_path = own;
        CHECK(al::view(mine, live, "en").text == "Uses your list file " + std::filesystem::path(own).filename().string() + ".", "r12-03a: own file");
        al::View bad;
        bad.text = "\"</script>\n'";
        const std::string js = al::view_js(bad);
        CHECK(js.rfind("if(window.adblockStatus)adblockStatus({", 0) == 0 && !has(js, "</script") && !has(js, "\n"),
              "r12-03a: strings are escaped");
    }

    // ---- the rule cap ----
    {
        std::string list = "##.banner\n@@||ok.test^\n@@||fine.test^\n";
        for (size_t i = 0; i < horeyeus::kWebKitMaxRules; ++i) list += "||h" + std::to_string(i) + ".test^\n";
        list += "||bad$unknownoption\n";
        size_t skipped = 0, blocks = 0, left = 0;
        const std::string json = horeyeus::abp_to_content_rules_json(list, horeyeus::kWebKitMaxRules, &skipped, &blocks, &left);
        CHECK(horeyeus::kWebKitMaxRules == 150000 && horeyeus::count_rules(json) == 150000 && blocks == 149998 && left == 3 &&
                  skipped == 4 && has(json, "fine\\\\.test"),
              "r12-03a: 150,000 rules, exceptions kept, hiding dropped first");
    }

    // ---- the stored host index ----
    {
        std::string list = "@@||ok.ads.test^\n";
        for (int i = 0; i < 500; ++i) list += "||h" + std::to_string(i) + ".test^\n";
        list += "||ads.test^\n||a^\n||zz.test^\n";
        const auto index = horeyeus::HostIndex::from_list(list);
        const std::string stored = index.serialized();
        const auto again = horeyeus::HostIndex::from_serialized(stored);
        for (const auto* h : {&index, &again}) {
            bool all = true;
            for (int i = 0; i < 500; ++i) all = all && h->covers("h" + std::to_string(i) + ".test") && h->covers("x.h" + std::to_string(i) + ".test");
            CHECK(all && h->covers("ADS.test") && h->covers("a") && h->covers("zz.test") && !h->covers("ok.ads.test") &&
                      !h->covers("h500.test") && !h->covers("test") && !h->covers(""),
                  "r12-03a: host index answers");
        }
        CHECK(again.serialized() == stored && !horeyeus::HostIndex().covers("a"), "r12-03a: host index round trip");
        std::string flipped = stored;
        flipped[flipped.size() - 3] ^= 1;
        for (const std::string& bad : {std::string(), std::string("x\n"), stored.substr(0, stored.size() - 1), stored + "y\n", flipped,
                                       std::string("hosts1 999999 0 0\na\n")})
            CHECK(!horeyeus::HostIndex::from_serialized(bad).covers("zz.test") && !horeyeus::HostIndex::from_serialized(bad).covers("a"),
                  "r12-03a: a damaged index is empty");
    }
    return 0;
}
