// Tests of fix fix2_02 (the checked address is the address used). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/favicon_fetch.hpp"
#include "../src/feed_fetch.hpp"

namespace fix2_02 {

// Stands in for the system's look-up. Each name has its answers in order; the last one repeats. Unknown names fail.
struct Names {
    std::map<std::string, std::vector<std::vector<std::string>>> answers;
    std::vector<std::string> asked;
    horeyeus::ai::LookupFn before = horeyeus::ai::lookup_fn();
    Names() {
        horeyeus::ai::lookup_fn() = [this](const std::string& host, std::vector<std::string>& out) {
            const size_t n = static_cast<size_t>(std::count(asked.begin(), asked.end(), host));
            asked.push_back(host);
            const auto it = answers.find(host);
            out = it == answers.end() ? std::vector<std::string>() : it->second[std::min(n, it->second.size() - 1)];
            return !out.empty();
        };
    }
    ~Names() { horeyeus::ai::lookup_fn() = before; }
    void reset() { answers.clear(); asked.clear(); }
};

// Stands in for curl.
struct Curl {
    std::vector<std::string> answers;
    std::vector<std::vector<std::string>> calls;
    std::function<void(const std::vector<std::string>&, std::string&, int&)> run = [this](const std::vector<std::string>& args,
                                                                                         std::string& out, int& code) {
        calls.push_back(args);
        out = calls.size() <= answers.size() ? answers[calls.size() - 1] : std::string();
        code = 0;
    };
    void reset(std::vector<std::string> with) { calls.clear(); answers = std::move(with); }
    // The value after --resolve of one call, "" when it has none.
    std::string pin(size_t call) const {
        if (call >= calls.size()) return "no such call";
        const auto at = std::find(calls[call].begin(), calls[call].end(), "--resolve");
        return at == calls[call].end() || at + 1 == calls[call].end() ? std::string() : *(at + 1);
    }
};

}  // namespace fix2_02

static int run_fix2_02_tests() {
    namespace ai = horeyeus::ai;
    namespace ff = horeyeus::feeds::fetch;
    namespace fav = horeyeus::favicon_fetch;
    const std::string pub = "93.184.215.14", pub2 = "93.184.215.15", pub6 = "2a00:1450::1";

    // The rule for numbers: what is wrongly judged is named.
    {
        std::string wrong;
        for (const char* bad : {"192.0.0.8", "198.18.0.1", "198.19.255.1", "0.1.2.3", "100.64.0.1", "224.0.0.1", "255.255.255.255",
                                "::", "::1", "fe80::1", "fc00::1", "ff02::1", "100::1", "64:ff9b::a00:1", "2002:7f00:1::",
                                "2001:0:4136:e378::1", "::ffff:192.168.0.1", "::ffff:198.18.0.1", "::7f00:1", "4000::1", "nonsense"})
            if (ai::address_is_public(bad)) wrong += std::string(" ") + bad;
        for (const char* good : {"93.184.215.14", "192.0.2.1", "198.20.0.1", "2a00:1450::1", "2001:db8::1", "::ffff:93.184.215.14"})
            if (!ai::address_is_public(good)) wrong += std::string(" ") + good;
        CHECK(wrong.empty(), "fix2_02: public or not:" + wrong);
    }
    CHECK(!ai::is_public_http_url("http://198.18.0.1/", false) && !ai::is_public_http_url("http://192.0.0.8/", false),
          "fix2_02: the new ranges also as written addresses");
    CHECK(!ff::public_address("https://[2002:c0a8:101::]/", false) && !ff::public_address("https://[2001::1]:8443/", false) &&
              ff::public_address("https://[::ffff:93.184.215.14]/", false),
          "fix2_02: the IPv6 rule for feed addresses");

    fix2_02::Names names;

    // The check keeps what it looked up.
    {
        names.answers["a.test"] = {{pub, pub6}};
        names.answers["mixed.test"] = {{pub, "127.0.0.1"}};
        std::vector<std::string> got;
        CHECK(ai::resolve_public("https://A.test/x", got) && got == std::vector<std::string>({pub, pub6}) && names.asked.size() == 1,
              "fix2_02: one look-up, its answer is handed on");
        const bool mixed = !ai::resolve_public("https://mixed.test/", got) && !ai::is_public_http_url("https://mixed.test/", true);
        names.asked.clear();
        CHECK(mixed && ai::resolve_public("http://93.184.215.14/", got) && got.empty() && names.asked.empty(),
              "fix2_02: a public and a private answer together are refused; a number is not looked up");
        names.answers["x%41.a.test"] = {{pub}};
        CHECK(!ai::resolve_public("https://x%41.a.test/", got) && names.asked.empty(), "fix2_02: a name curl would rewrite is refused");
        CHECK(ai::resolve_entry("https://Ex.COM:8443/a?b#c", {pub, pub6}) == "ex.com:8443:93.184.215.14,[2a00:1450::1]",
              "fix2_02: the entry, with port and IPv6 in brackets");
        CHECK(ai::resolve_entry("http://ex.com./", {pub}) == "ex.com.:80:93.184.215.14" &&
                  ai::resolve_entry("https://ex.com", {pub}) == "ex.com:443:93.184.215.14",
              "fix2_02: the host as written, the usual ports");
        CHECK(ai::resolve_entry("https://-ex.com/", {pub}).empty() && ai::resolve_entry("https://+ex.com/", {pub}).empty(),
              "fix2_02: no entry that means something else to curl");
    }

    // Feeds.
    {
        fix2_02::Curl curl;
        ff::Policy policy;
        policy.user_agent = "UA";
        const std::string ok = "<rss/>\n__HXF__200 ";
        const auto to = [](const std::string& url) { return "\n__HXF__302 " + url; };
        const auto ask = [&](const std::string& url, std::vector<std::string> with) {
            curl.reset(std::move(with));
            return ff::get(url, policy, curl.run);
        };

        names.reset();
        names.answers["rebind.test"] = {{pub}, {"127.0.0.1"}};
        ff::Answer a = ask("https://rebind.test/f", {ok});
        CHECK(a.error.empty() && curl.pin(0) == "rebind.test:443:93.184.215.14" && names.asked.size() == 1,
              "fix2_02 feeds: curl gets the address that was checked, one look-up");

        names.reset();
        names.answers["rebind.test"] = {{pub}, {"127.0.0.1"}};
        a = ask("https://rebind.test/f", {to("https://rebind.test/g"), ok});
        CHECK(!a.error.empty() && curl.calls.size() == 1 && names.asked.size() == 2, "fix2_02 feeds: the second step is checked again");

        names.reset();
        names.answers["a.test"] = {{pub}};
        names.answers["b.test"] = {{pub2}};
        a = ask("https://a.test/f", {to("https://B.test:8443/g"), ok});
        CHECK(a.error.empty() && curl.pin(0) == "a.test:443:93.184.215.14" && curl.pin(1) == "b.test:8443:93.184.215.15" &&
                  names.asked == std::vector<std::string>({"a.test", "b.test"}),
              "fix2_02 feeds: another host has its own entry, one look-up per step");

        names.reset();
        names.answers["a.test"] = {{pub}};
        names.answers["private.test"] = {{"192.168.1.5"}};
        names.answers["mixed.test"] = {{pub, "10.0.0.1"}};
        a = ask("https://a.test/f", {to("https://private.test/g"), ok});
        CHECK(!a.error.empty() && curl.pin(0) == "a.test:443:93.184.215.14" && curl.calls.size() == 1,
              "fix2_02 feeds: public to a private name is refused");
        a = ask("https://a.test/f", {to("https://mixed.test/g"), ok});
        CHECK(!a.error.empty() && curl.pin(0) == "a.test:443:93.184.215.14" && curl.calls.size() == 1,
              "fix2_02 feeds: a mixed answer on the way is refused");
        a = ask("https://a.test/f", {to("http://localhost/g"), ok});
        CHECK(!a.error.empty() && curl.pin(0) == "a.test:443:93.184.215.14" && curl.calls.size() == 1,
              "fix2_02 feeds: public to localhost is refused");

        names.reset();
        names.answers["nas.test"] = {{"192.168.1.5"}};
        a = ask("http://nas.test/f", {to("http://192.168.1.6/g"), ok});
        CHECK(a.error.empty() && !a.from_public && curl.pin(0) == "nas.test:80:192.168.1.5" && curl.pin(1).empty() && curl.calls.size() == 2,
              "fix2_02 feeds: the user's own network works and is pinned");

        names.reset();
        a = ask("https://gone.test/f", {ok});
        CHECK(!a.error.empty() && curl.calls.empty(), "fix2_02 feeds: without an address nothing is requested");

        names.answers["v6.test"] = {{pub6}};
        a = ask("https://v6.test/f", {ok});
        CHECK(a.error.empty() && a.from_public && curl.pin(0) == "v6.test:443:[2a00:1450::1]", "fix2_02 feeds: IPv6 form");

        names.reset();
        names.answers["own.test"] = {{"127.0.0.1"}};
        curl.reset({ok});
        a = ff::get("https://own.test/f", policy, curl.run, true);
        CHECK(!a.error.empty() && curl.calls.empty(), "fix2_02 feeds: a page's link may not lead to a private address");

        names.reset();
        names.answers["a.test"] = {{pub}};
        names.answers["b.test"] = {{pub2}};
        policy.tor = true;
        policy.tor_proxy = "socks5://127.0.0.1:9050";
        a = ask("https://a.test/f", {to("https://b.test/g"), ok});
        const bool tor = a.error.empty() && names.asked.empty() && curl.calls.size() == 2 && curl.pin(0).empty() && curl.pin(1).empty();
        policy.tor = false;
        a = ask("https://a.test/f", {ok});
        CHECK(tor && curl.pin(0) == "a.test:443:93.184.215.14", "fix2_02 feeds: with Tor no look-up and no entry, without it both");

        // A web page names its feed on a name that answers public for the list and private for the load.
        names.reset();
        names.answers["page.test"] = {{pub}};
        names.answers["feed.test"] = {{pub}, {"127.0.0.1"}};
        curl.reset({"<html><link rel=\"alternate\" type=\"application/rss+xml\" href=\"https://feed.test/f\"></html>\n__HXF__200 ", ok});
        const fs::path root = test_tmp_path("fix2_02_feeds");
        fs::create_directories(root);
        const ff::Added added = ff::add_address(root.string(), "https://page.test/", policy, 1000, curl.run);
        CHECK(added.error == ff::kNotReachable && curl.calls.size() == 1 && horeyeus::feeds::feeds(root.string()).empty(),
              "fix2_02 feeds: the feed a public page names is not loaded from a private address");
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    // Site icons.
    {
        fix2_02::Curl curl;
        const auto get = [&](const std::string& url, std::vector<std::string> with) {
            curl.reset(std::move(with));
            return fav::detail::get(url, "UA", 1000, false, curl.run);
        };
        names.reset();
        names.answers["a.test"] = {{pub}, {"127.0.0.1"}};
        names.answers["b.test"] = {{pub6}};
        fav::detail::Page page = get("https://a.test/", {"\n__HXI__302 https://b.test/i", "icon\n__HXI__200 "});
        const bool own = page.got && curl.pin(0) == "a.test:443:93.184.215.14" && curl.pin(1) == "b.test:443:[2a00:1450::1]" && names.asked.size() == 2;
        const bool no_rc = curl.calls.size() == 2 && curl.calls[0][1] == "-q";
        page = get("https://a.test/", {"icon\n__HXI__200 "});  // a.test answers private now
        CHECK(own && page.outcome == fav::Outcome::Retry && curl.calls.empty(),
              "fix2_02 icons: each host is given the checked address, a private answer is not requested");
        CHECK(no_rc, "fix2_02 icons: no .curlrc is read");
    }

    // The AI's pages.
    {
        std::vector<std::vector<std::string>> pins;
        std::string next;
        ai::ToolEnv env;
        env.http = [&](const ai::HttpRequest& q) {
            pins.push_back(q.resolve);
            ai::HttpResult x;
            if (pins.size() == 1 && !next.empty()) { x.status = 302; x.headers["location"] = next; return x; }
            x.status = 200;
            x.body = "text";
            return x;
        };
        std::string error;
        names.reset();
        names.answers["a.test"] = {{pub}, {"127.0.0.1"}};
        names.answers["b.test"] = {{pub2, pub6}};
        next = "https://b.test/x";
        ai::fetch_public(env, "https://a.test/", false, error);
        CHECK(error.empty() && pins.size() == 2 && pins[0] == std::vector<std::string>{"a.test:443:93.184.215.14"} &&
                  pins[1] == std::vector<std::string>{"b.test:443:93.184.215.15,[2a00:1450::1]"} && names.asked.size() == 2,
              "fix2_02 AI: every step carries the checked address");
        pins.clear();
        names.reset();
        names.answers["a.test"] = {{pub}};
        env.tor = true;
        ai::fetch_public(env, "https://a.test/", false, error);
        const bool tor = error.empty() && names.asked.empty() && pins.size() == 2 && pins[0].empty() && pins[1].empty();
        pins.clear();
        next.clear();
        env.tor = false;
        ai::fetch_public(env, "https://a.test/", false, error);
        CHECK(tor && pins.size() == 1 && pins[0].size() == 1, "fix2_02 AI: with Tor no look-up and no entry, without it both");
    }

#if !defined(_WIN32)
    // libcurl itself uses the entry: the name does not exist, so only the entry can lead to the closed port.
    if (ai::curl_detail::api().ok) {
        ai::HttpRequest q;
        q.url = "http://pin.invalid:1/";
        q.resolve = {"pin.invalid:1:127.0.0.1"};
        const ai::HttpResult r = ai::http_curl(q);
        CHECK(r.status == 0 && r.error.find("connect") != std::string::npos, "fix2_02: libcurl connects to the given address: " + r.error);
    }
#endif
    return 0;
}
