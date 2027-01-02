// The pure parts of the filter compiler (make_filter.hpp: arguments and the answer line) and the two host lists of the
// filters. Included by tests/test_unit_1.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/make_filter.hpp"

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
    return 0;
}
