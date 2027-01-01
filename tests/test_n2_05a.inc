// Tests of item n2_05a. Included by tests/test_suite.cpp after the CHECK macro.
static bool n2_05a_has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

static size_t n2_05a_count(const std::string& s, const std::string& part) {
    size_t n = 0;
    for (size_t p = s.find(part); p != std::string::npos; p = s.find(part, p + part.size())) ++n;
    return n;
}

static std::string n2_05a_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

static std::string n2_05a_urls_json(size_t n) {
    std::string s = "{\"urls\":[";
    for (size_t i = 0; i < n; ++i) s += std::string(i ? "," : "") + "\"https://a.example/" + std::to_string(i) + "\"";
    return s + "]}";
}

static int run_n2_05a_tests() {
    namespace hs = horeyeus::history_select;
    namespace fs = std::filesystem;

    // ---- history-remove-many: ----
    {
        CHECK(!hs::parse_urls("{\"urls\":[]}"), "n2-05a: no address is no request");
        const auto one = hs::parse_urls("{\"urls\":[\"https://a.example/?q=\\\"1\\\"\"]}");
        CHECK(one && one->size() == 1 && (*one)[0] == "https://a.example/?q=\"1\"", "n2-05a: one address, unescaped");
        const auto full = hs::parse_urls(n2_05a_urls_json(500));
        CHECK(full && full->size() == 500 && full->back() == "https://a.example/499", "n2-05a: 500 addresses");
        CHECK(!hs::parse_urls(n2_05a_urls_json(501)), "n2-05a: 501 addresses are refused");
        for (const char* bad : {"", "[]", "{}", "{\"urls\":\"https://a.example/\"}", "{\"urls\":[1]}", "{\"urls\":[\"\"]}", "{\"urls\":[null]}",
                                "{\"url\":[\"https://a.example/\"]}", "{\"urls\":[\"https://a.example/\"],\"all\":true}",
                                "{\"urls\":[\"https://a.example/\"]}x"})
            CHECK(!hs::parse_urls(bad), std::string("n2-05a: refused: ") + bad);
        const std::string longer = "https://a.example/" + std::string(5000 - 18, 'x');
        const auto big = hs::parse_urls("{\"urls\":[\"" + longer + "\"]}");
        CHECK(big && (*big)[0] == longer && longer.size() == 5000, "n2-05a: what the history holds can be removed, however long");
    }

    // ---- history-remove-site: ----
    {
        const auto host = [](const std::string& json) { return hs::parse_host(json).value_or("-"); };
        CHECK(host("{\"host\":\"example.org\"}") == "example.org" && host("{\"host\":\"127.0.0.1\"}") == "127.0.0.1" &&
                  host("{\"host\":\"localhost\"}") == "localhost",
              "n2-05a: a host name");
        CHECK(host("{\"host\":\"Example.ORG\"}") == "example.org", "n2-05a: upper case is lowered");
        CHECK(host("{\"host\":\"\"}") == "-" && host("{\"host\":\".\"}") == "-", "n2-05a: no name, no request");
        CHECK(host("{\"host\":\"example.org/a\"}") == "-" && host("{\"host\":\"https://example.org\"}") == "-" &&
                  host("{\"host\":\"example.org:80\"}") == "-" && host("{\"host\":\"a b\"}") == "-",
              "n2-05a: a path, an address, a port or a blank is no host");
        CHECK(host("{\"host\":1}") == "-" && host("{\"site\":\"a.example\"}") == "-" && host("{\"host\":\"a.example\",\"x\":1}") == "-" &&
                  host("{\"host\":\"" + std::string(254, 'a') + "\"}") == "-",
              "n2-05a: wrong type, wrong or extra member, too long");
    }

    // ---- the page ----
    horeyeus::UserConfig cfg;
    cfg.bridge_token = "tok";
    const long long now = 1700100000;
    {
        const std::string none = horeyeus::build_history_page_dated_html({}, cfg, now, 0);
        const std::string one = horeyeus::build_history_page_dated_html({{"https://a.example/x", now - 60, "<i>\"T\"</i>"}}, cfg, now, 0);
        std::vector<horeyeus::HistoryEntry> many;
        for (int i = 0; i < 300; ++i) many.push_back({"https://a.example/" + std::to_string(i), now - 1000 + i});
        many.push_back({"https://a.example/0", now - 5});
        const std::string full = horeyeus::build_history_page_dated_html(many, cfg, now, 0);
        if (hs::kDrawn) {
            CHECK(n2_05a_has(none, "id=\"hist-pick\" aria-pressed=\"false\" disabled>Select</button>") && n2_05a_count(none, " data-pick ") == 0,
                  "n2-05a: empty history: Select is disabled, no tick box");
            CHECK(n2_05a_has(one, "id=\"hist-pick\" aria-pressed=\"false\">Select</button>") && one.find("id=\"hist-pick\"") < one.find("id=\"hist-exp\""),
                  "n2-05a: Select stands before Export");
            CHECK(n2_05a_count(one, "<input type=\"checkbox\" data-pick ") == 1 &&
                      n2_05a_has(one, "aria-label=\"Select &lt;i&gt;&quot;T&quot;&lt;/i&gt;\"") && !n2_05a_has(one, "<i>\"T"),
                  "n2-05a: one tick box, named by the escaped title");
            CHECK(n2_05a_count(full, "<input type=\"checkbox\" data-pick ") == 300 && n2_05a_count(full, " data-v=\"") == 1 &&
                      n2_05a_has(full, "data-url=\"https://a.example/0\" data-ts=\"1700099995\" data-v=\"2\">"),
                  "n2-05a: a tick box per row, and the visits of a row with several");
            CHECK(full.find("id=\"hist-bar\"") < full.find("class=\"row hist-row\"") && full.find("id=\"hist-site\"") < full.find("id=\"hist-bar\"") &&
                      full.find("id=\"hist-q\"") < full.find("id=\"hist-site\""),
                  "n2-05a: site line and bar stand above the rows, below the search");
            CHECK(full.find("function filterHist()") < full.find("window.filterHist=function()") && n2_05a_has(full, "id=\"hist-toast\""),
                  "n2-05a: the script comes after the page's own and wraps its filter");
        } else {
            CHECK(!n2_05a_has(full, "hist-pick") && !n2_05a_has(full, "history-remove-many:"), "n2-05a: not drawn where it is not handled");
        }
    }

    // ---- the messages ----
    {
        const std::string page = horeyeus::build_history_page_dated_html({{"https://a.example/", now}}, cfg, now, 0);
        for (const char* name : {"history-remove-many:", "history-remove-site:"}) {
            CHECK(horeyeus::page_messages::find(name) != nullptr, std::string("n2-05a: listed: ") + name);
            const auto& live = horeyeus::page_actions::live_page_messages();
            CHECK(std::find(live.begin(), live.end(), name) != live.end(), std::string("n2-05a: no reload: ") + name);
            CHECK(!hs::kDrawn || n2_05a_has(page, std::string("post('") + name + "'+JSON.stringify("), std::string("n2-05a: posted: ") + name);
        }
    }

    // ---- gone from the file at once, also with a second window open ----
    {
        std::error_code ec;
        const fs::path root = test_tmp_path("horeyeus_test_n2_05a");
        const fs::path dir = root / "saved_data", file = dir / "history.txt";
        fs::create_directories(root, ec);
        std::ofstream(root / "config.ini") << "history_keep=90\n";
        const int64_t at = static_cast<int64_t>(std::time(nullptr));
        {
            horeyeus::PrivacyManager a, b;
            a.init_directories(dir.string());
            b.init_directories(dir.string());
            a.record_history_at("https://keep.example/", at);
            a.record_history_at("https://one.example/", at);
            b.record_history_at("https://two.example/", at);
            b.record_history_at("https://www.site.example/x", at);
            b.record_history_at("https://mail.site.example/", at);
            const auto urls = hs::parse_urls("{\"urls\":[\"https://one.example/\",\"https://two.example/\"]}");
            CHECK(urls.has_value(), "n2-05a: the request is read");
            for (const auto& url : *urls) a.remove_history_entry(url);
            CHECK(!n2_05a_has(n2_05a_text(file), "one.example") && !n2_05a_has(n2_05a_text(file), "two.example"),
                  "n2-05a: removed addresses leave the file, also those of the other window");
            CHECK(a.remove_history_for_host(hs::parse_host("{\"host\":\"site.example\"}").value_or("")) == 2, "n2-05a: a site with its subdomains");
            b.record_history_at("https://after.example/", at);
            a.record_history_at("https://later.example/", at);
            const std::string left = n2_05a_text(file);
            CHECK(!n2_05a_has(left, "one.example") && !n2_05a_has(left, "two.example") && !n2_05a_has(left, "site.example") &&
                      n2_05a_has(left, "keep.example") && n2_05a_has(left, "after.example"),
                  "n2-05a: no later visit writes them back");
        }
        fs::remove_all(root, ec);
    }

#if defined(__linux__)
    // ---- the page counts by the rule the browser removes by ----
    if (std::system("node --version >/dev/null 2>&1") == 0) {
        const std::string script = hs::script_html();
        const size_t from = script.find("/* hs-begin"), to = script.find("/* hs-end */");
        CHECK(from != std::string::npos && to != std::string::npos, "n2-05a: the host rule is marked");
        const std::vector<std::string> urls = {
            "https://www.Example.org/a?b#c", "http://user:pw@host.example:8080/", "http://127.0.0.1:8765/x", "https://a.example./",
            "https://www.com/", "https://[::1]:8/x", "file:///tmp/x", "perow://home/", "about:blank", "data:text/plain,x",
            "https://a..example/", "https://under_score.example/", "mailto:x@y.example"};
        std::string js = script.substr(from, to - from) + "\n[";
        for (const auto& u : urls) js += "\"" + u + "\",";
        js += "].forEach(function(u){console.log('='+histSiteHost(u));});\n";
        const fs::path in = test_tmp_path("n2_05a.js"), out = test_tmp_path("n2_05a.txt");
        std::ofstream(in, std::ios::binary) << js;
        const std::string run = "node '" + in.string() + "' >'" + out.string() + "' 2>&1";
        CHECK(std::system(run.c_str()) == 0, "n2-05a: the host rule runs");
        std::string want;
        for (const auto& u : urls) {
            std::string host = horeyeus::PrivacyManager::extract_site_host(u);
            if (host.rfind("www.", 0) == 0 && host.size() > 4) host.erase(0, 4);
            want += "=" + host + "\n";
        }
        CHECK(n2_05a_text(out) == want, "n2-05a: same hosts as the browser: " + n2_05a_text(out));
    }
#endif
    return 0;
}
