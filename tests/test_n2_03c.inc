// Tests of item n2_03c (fetching the feeds). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/feed_fetch.hpp"

static int run_n2_03c_tests() {
    namespace ff = horeyeus::feeds::fetch;
    const auto has = [](const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); };

    // Due or not due.
    CHECK(ff::due(0, 100000), "Feeds: a feed that was never tried is due");
    CHECK(!ff::due(100000, 100000 + 30 * 60 - 1), "Feeds: data younger than 30 minutes is not asked again");
    CHECK(ff::due(100000, 100000 + 30 * 60), "Feeds: data 30 minutes old is due, as the page counts it");
    CHECK(ff::due(200000, 100000), "Feeds: a time in the future is due");
    {
        std::vector<horeyeus::feeds::Feed> all(3);
        all[0].url = "https://a.example/"; all[0].tried = 5000;
        all[1].url = "https://b.example/"; all[1].tried = 0;
        all[2].url = "https://c.example/"; all[2].tried = 0; all[2].error = "Not reachable";
        const std::map<std::string, int64_t> here{{"https://c.example/", 5000}};
        CHECK(ff::wanted(all, here, true, 5100) == std::vector<std::string>{"https://b.example/"},
              "Feeds: on opening only what is older than 30 minutes, also when the time could not be stored");
        CHECK(ff::wanted(all, here, false, 5100).size() == 3, "Feeds: Refresh loads every feed");
    }

    // Addresses and the redirect rule.
    CHECK(ff::clean_address("  HTTPS://Example.com/feed.xml ") == "https://Example.com/feed.xml", "Feeds: an address is trimmed");
    for (const char* bad : {"", "example.com", "ftp://example.com/a", "file:///etc/passwd", "javascript:alert(1)", "https://",
                            "https://user:pw@example.com/", "https://exa mple.com/", "http://%31%32%37.0.0.1/", "https://a.com/\n"
                            "b", "perow://settings/"})
        CHECK(ff::clean_address(bad).empty(), std::string("Feeds: address refused: ") + bad);
    for (const char* pub : {"https://example.com/a", "http://example.com:8080/a", "https://93.184.215.14/", "https://[2001:db8::1]/"})
        CHECK(ff::public_address(pub, false), std::string("Feeds: public address: ") + pub);
    for (const char* priv : {"http://127.0.0.1:8765/a.xml", "http://localhost/", "http://192.168.1.1/", "http://10.0.0.2:81/",
                             "http://router/", "http://nas.local/", "http://0177.0.0.1/", "http://[::1]/", "http://[fd00::1]:80/",
                             "http://[::ffff:127.0.0.1]/", "http://169.254.169.254/"})
        CHECK(!ff::public_address(priv, false), std::string("Feeds: private address: ") + priv);
    CHECK(ff::redirect_allowed("https://example.com/", "https://example.org/f", false), "Feeds: public to public");
    CHECK(!ff::redirect_allowed("https://example.com/", "http://127.0.0.1/f", false), "Feeds: public to local is refused");
    CHECK(!ff::redirect_allowed("https://example.com:8443/", "http://192.168.0.1/", false), "Feeds: a port does not make an address private");
    CHECK(!ff::redirect_allowed("https://example.com/", "file:///etc/passwd", false), "Feeds: only http and https");
    CHECK(ff::redirect_allowed("http://127.0.0.1:8765/a", "http://127.0.0.1:8765/b", false), "Feeds: a local address the user typed works");

    // curl: no cookies, limits, no redirects of its own; the proxy only when given.
    {
        const auto plain = ff::curl_args("https://example.com/f", "UA", "", 20);
        CHECK(plain.size() > 3 && plain[0].compare(0, 4, "curl") == 0 && plain[1] == "-q", "Feeds: no .curlrc is read");
        CHECK(plain.back() == "https://example.com/f", "Feeds: the address is the last argument");
        CHECK(has(plain, "=http,https") && has(plain, "--globoff") && has(plain, "2097152") && has(plain, "20"), "Feeds: protocol, size and time limits");
        CHECK(!has(plain, "--location") && !has(plain, "-L") && !has(plain, "--cookie") && !has(plain, "-b") && !has(plain, "--referer"),
              "Feeds: no cookies, no referrer, redirects by hand");
        CHECK(!has(plain, "--proxy") && !has(plain, "--noproxy"), "Feeds: no proxy without Tor");
        const auto tor = ff::curl_args("https://example.com/f", "UA", "socks5h://127.0.0.1:9050", 20);
        const auto at = std::find(tor.begin(), tor.end(), "--proxy");
        CHECK(at != tor.end() && *(at + 1) == "socks5h://127.0.0.1:9050", "Feeds: the Tor proxy resolves the names");
        const auto no = std::find(tor.begin(), tor.end(), "--noproxy");
        CHECK(no != tor.end() && (no + 1)->empty(), "Feeds: NO_PROXY is overruled");
        CHECK(ff::socks_proxy("socks5://127.0.0.1:9150") == "socks5h://127.0.0.1:9150", "Feeds: proxy argument");
        CHECK(ff::socks_proxy("socks5://10.0.0.1:9050").empty() && ff::socks_proxy("").empty(), "Feeds: only the local Tor proxy");
    }

    // One request, with a runner in place of curl.
    {
        std::vector<std::vector<std::string>> calls;
        std::vector<std::string> answers;
        const ff::Runner run = [&](const std::vector<std::string>& args, std::string& out, int& code) {
            calls.push_back(args);
            out = calls.size() <= answers.size() ? answers[calls.size() - 1] : std::string();
            code = 0;
        };
        ff::Policy policy;
        policy.user_agent = "UA";
        const auto ask = [&](const std::string& url, std::vector<std::string> with) {
            calls.clear();
            answers = std::move(with);
            return ff::get(url, policy, run);
        };
        ff::Answer a = ask("http://127.0.0.1:8765/a.xml", {"\n__HXF__302 http://127.0.0.1:8765/b.xml", "<rss/>\n__HXF__200 "});
        CHECK(a.error.empty() && a.body == "<rss/>" && a.final_url == "http://127.0.0.1:8765/b.xml" && calls.size() == 2,
              "Feeds: a redirect is followed by hand");
        a = ask("https://93.184.215.14/a", {"\n__HXF__301 http://127.0.0.1/secret"});
        CHECK(a.error == ff::kNotReachable && calls.size() == 1, "Feeds: the refused redirect is never requested");
        a = ask("http://127.0.0.1/a", std::vector<std::string>(10, "\n__HXF__302 http://127.0.0.1/a"));
        CHECK(!a.error.empty() && calls.size() == ff::kMaxRedirects + 1, "Feeds: at most 5 redirects");
        CHECK(!ask("http://127.0.0.1/a", {"gone\n__HXF__404 "}).error.empty(), "Feeds: an error status is not reachable");
        CHECK(!ask("http://127.0.0.1/a", {""}).error.empty(), "Feeds: no answer is not reachable");
        CHECK(!ask("http://127.0.0.1/a", {std::string(ff::kMaxBytes + 1, 'x') + "\n__HXF__200 "}).error.empty(), "Feeds: 2 MB at most");

        policy.tor = true;  // no proxy: nothing may be requested
        a = ask("https://example.com/f", {"<rss/>\n__HXF__200 "});
        CHECK(a.error == ff::kTorNotReady && calls.empty(), "Feeds: Tor on without a proxy makes no request");
        CHECK(!ff::tor_ready(policy), "Feeds: Tor without a proxy is not ready");
        policy.tor_proxy = "socks5://127.0.0.1:9050";
        a = ask("https://example.com/f", {"\n__HXF__302 https://example.com/g", "<rss/>\n__HXF__200 "});
        CHECK(a.error.empty() && calls.size() == 2 && has(calls[0], "socks5h://127.0.0.1:9050") && has(calls[1], "socks5h://127.0.0.1:9050"),
              "Feeds: every hop goes through Tor");

        policy.tor = false;
        policy.rules.https_only = true;
        a = ask("http://example.com/f", {"\n__HXF__302 http://example.com/g", "<rss/>\n__HXF__200 "});
        CHECK(calls.size() == 2 && calls[0].back() == "https://example.com/f" && calls[1].back() == "https://example.com/g",
              "Feeds: only secure connections, also after a redirect");
        a = ask("http://127.0.0.1:8765/a.xml", {"<rss/>\n__HXF__200 "});
        CHECK(calls.size() == 1 && calls[0].back() == "http://127.0.0.1:8765/a.xml", "Feeds: this computer needs no https");
    }

    // What the page is told after an address that was not added.
    CHECK(ff::result_url("a b&c", "Not reachable.") == "perow://feeds/?add=a%20b%26c&error=Not%20reachable.",
          "Feeds: the reason goes to the page in its address");
    CHECK(ff::result_url("", "", {{"https://e.com/f", "A=B"}}) == "perow://feeds/?add=&choose=https%3A%2F%2Fe.com%2Ff&name=A%3DB",
          "Feeds: the feeds to choose from go to the page in its address");

    // Web pages that name feeds.
    CHECK(ff::base_tag("<head><BASE href=\"/x/\"><link>") == "<BASE href=\"/x/\">" && ff::base_tag("<link>").empty(),
          "Feeds: a page's base address");
    CHECK(ff::looks_like_html("\n<!DOCTYPE html><html>") && !ff::looks_like_html("<?xml version=\"1.0\"?><rss>"), "Feeds: web page or not");
    const auto tags = ff::link_tags("<head><LINK rel=alternate title='A &amp; B' href=a.xml><link rel=icon href=i.png><p>");
    CHECK(tags.size() == 2 && ff::tag_title(tags[0]) == "A & B" && ff::tag_title(tags[1]).empty(), "Feeds: the titles of a page's feed links");
    CHECK(ff::tag_title("<link data-title=\"x\" title = \"News\">") == "News", "Feeds: only the title attribute");
    return 0;
}
