// The pure parts of the filter compiler (make_filter.hpp: arguments and the answer line) and the two host lists of the
// filters. Included by tests/test_unit_1.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/gtk_ad_filter.hpp"
#include "../src/make_filter.hpp"
#include "../src/page_actions.hpp"
#include "../src/page_identity.hpp"

static int run_r12_03b_tests() {
    namespace mf = horeyeus::make_filter;

    // ---- arguments ----
    {
        const mf::Request request{{"/a/easylist.txt", "/a/germany.txt"}, "/a/compiled", "ads-0123abcd"};
        const std::vector<std::string> args = mf::args("/usr/bin/perow", request);
        CHECK(args == std::vector<std::string>({"/usr/bin/perow", "--make-filter", "/a/easylist.txt", "/a/germany.txt",
                                                "/a/compiled", "ads-0123abcd"}),
              "r12-03b: program, flag, lists, folder, name");
        mf::Request back;
        CHECK(mf::parse_request({args.begin() + 2, args.end()}, back) && back.lists == request.lists &&
                  back.store == request.store && back.name == request.name,
              "r12-03b: read back");
        CHECK(!mf::parse_request({"/a/compiled", "ads"}, back), "r12-03b: no list file");
        CHECK(!mf::parse_request({"l", "s", "../ads"}, back) && !mf::parse_request({"l", "s", ""}, back) &&
                  !mf::parse_request({"l", "", "ads"}, back),
              "r12-03b: a name that is no file name, no folder");
    }
    // ---- the answer line ----
    {
        mf::Result r;
        CHECK(mf::parse_ok(mf::ok_line({143000, 1204, 7}) + "\n", r) && r.rules == 143000 && r.left_out == 1204 &&
                  r.unsupported == 7,
              "r12-03b: ok line read back");
        for (const char* bad : {"", "ok", "ok 1 2", "ok 1 2 3 4", "ok 1 -2 3", "ok  1 2 3", "fail 1 2 3", "ok 1 2 3x"})
            CHECK(!mf::parse_ok(bad, r), "r12-03b: not an ok line");
    }
    // ---- two host lists ----
    {
        horeyeus::FilterHosts hosts;
        CHECK(!hosts.covers("ads.test"), "r12-03b: empty");
        hosts.ads = horeyeus::HostIndex::from_list("||ads.test^\n@@||track.test^\n");
        hosts.trackers = horeyeus::HostIndex::from_list("||track.test^\n");
        CHECK(hosts.covers("ads.test") && hosts.covers("a.track.test") && !hosts.covers("other.test"),
              "r12-03b: either list counts; an exception stays inside its own");
    }
    // ---- when a request goes out ----
    {
        namespace af = horeyeus::ad_filter;
        namespace al = horeyeus::ad_lists;
        horeyeus::UserConfig cfg;
        CHECK(!af::may_request(cfg, true), "r12-03b: no request before the answer");
        al::answer(cfg, false);
        CHECK(!af::may_request(cfg, true), "r12-03b: no request after no");
        al::answer(cfg, true);
        CHECK(af::may_request(cfg, false), "r12-03b: yes, without Tor");
        cfg.tor_whole_browser = true;
        CHECK(!af::may_request(cfg, false) && af::may_request(cfg, true), "r12-03b: Tor not ready, no request");

        al::State state;
        CHECK(af::wants_download(af::PassKind::Start, true, state, 1000) &&
                  !af::wants_download(af::PassKind::Start, false, state, 1000) &&
                  af::wants_download(af::PassKind::Now, false, state, 1000),
              "r12-03b: missing lists at once, otherwise by the timer");
        state.problem = "offline";
        state.tried = 1000;
        CHECK(!af::wants_download(af::PassKind::Tick, true, state, 2000) &&
                  af::wants_download(af::PassKind::Tick, true, state, 1000 + al::kRetry),
              "r12-03b: the timer waits after a failure");
    }
    // ---- a refused list keeps the old one ----
    {
        namespace af = horeyeus::ad_filter;
        horeyeus::ad_lists::Stored stored{"easylist", "abc", 100, 0};
        std::string problem;
        CHECK(!af::settle(stored, true, af::Fetched::Text, "<html></html>", problem) && problem == "refused" &&
                  stored.hash == "abc" && stored.lines == 100,
              "r12-03b: old list, hash and so the old filter stay");
        CHECK(!af::settle(stored, true, af::Fetched::TooLarge, "", problem) && problem == "refused", "r12-03b: too large");
        CHECK(!af::settle(stored, true, af::Fetched::Failed, "", problem) && problem == "offline", "r12-03b: no connection");
        std::string good = "[Adblock Plus 2.0]\n";
        while (good.size() < horeyeus::ad_lists::kMinBytes) good += "||ads.test^\n";
        std::string none;
        CHECK(af::settle(stored, true, af::Fetched::Text, good, none) && none.empty() && stored.hash != "abc",
              "r12-03b: a good list is taken");

        horeyeus::ad_lists::State state;
        state.renewed = 5;
        af::close_download(state, "refused", true, 100, 0);
        CHECK(state.renewed == 5 && state.tried == 100 && state.problem == "refused", "r12-03b: not renewed");
        af::close_download(state, "", true, 200, 0);
        CHECK(state.renewed == 200 && state.due > 200 && state.problem.empty(), "r12-03b: renewed");

        size_t rules = 0, left = 0;
        CHECK(af::counts_of("ads-a=10/2;trackers-b=7/0;", "trackers-b", rules, left) && rules == 7 && left == 0 &&
                  !af::counts_of("ads-a=10/2;", "ads-z", rules, left),
              "r12-03b: counts of each filter");
    }

    // ---- who asks: the list server hears nothing about PEROW ----
    {
        std::string ua = horeyeus::page_identity::plain_user_agent();
        for (char& c : ua) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        CHECK(ua.rfind("mozilla/5.0 (", 0) == 0 && ua.find("perow") == std::string::npos && ua.find("horeyeus") == std::string::npos &&
                  ua.find(horeyeus::updater::kHorEyeUsVersion) == std::string::npos,
              "r12-03b: a general user agent");
    }

    // ---- the pages keep standing while the lists are loaded ----
    {
        const std::string route = horeyeus::page_actions::route_script("tok");
        CHECK(route.find("'cfg_adblock_auto:'") != std::string::npos && route.find("'adblock-'") != std::string::npos,
              "r12-03b: no reload after the answer or Renew now");
    }
    return 0;
}
