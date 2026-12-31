// Tests of item n1_01a (HTTPS-only mode: rules, page, settings). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/https_only.hpp"

static int run_n1_01a_tests() {
    namespace ho = horeyeus::https_only;
    using horeyeus::UserConfig;
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    const ho::Hosts none;

    // ---- what must go over https ----
    {
        UserConfig c;
        CHECK(!c.https_only && c.https_only_sites.empty(), "n1-01a: off by default");
        CHECK(!ho::applies(c, "http://example.com/", none, false), "n1-01a: nothing while the mode is off");
        c.https_only = true;
        CHECK(ho::applies(c, "http://example.com/a?b=1", none, false), "n1-01a: an http address");
        CHECK(ho::applies(c, "HTTP://Example.COM:8080/", none, false), "n1-01a: upper case and a port");
        CHECK(ho::applies(c, "http://router/", none, false) && ho::applies(c, "http://localhost.localdomain:8765/ok.html", none, false),
              "n1-01a: a single word and localhost.localdomain are not exempt");
        CHECK(ho::applies(c, "http://127.0.0.1@example.com/", none, false) && ho::applies(c, "http://localhost:80@example.com/", none, false),
              "n1-01a: the host stands after the @");
        CHECK(ho::applies(c, "http://example.com\\@127.0.0.1/", none, false), "n1-01a: a backslash ends the host");
        for (const char* url : {"http://127.0.0.1:8765/ok.html", "http://192.168.1.1/", "http://[::1]:80/", "http://[fe80::1]/",
                                "http://localhost/", "http://LOCALHOST:3000/", "http://localhost./", "http://nas.local/",
                                "http://Printer.LAN:631/", "http://app.localhost/", "http://u:p@10.0.0.1/"})
            CHECK(!ho::applies(c, url, none, false), std::string("n1-01a: exempt: ") + url);
        for (const char* url : {"https://example.com/", "file:///tmp.html", "perow://home/", "goudp://x", "", "http://", "example.com"})
            CHECK(!ho::applies(c, url, none, false), std::string("n1-01a: not an http address: ") + url);
        const ho::Hosts now = {"example.com"};
        CHECK(!ho::applies(c, "http://Example.com:81/x", now, false) && !ho::applies(c, "http://example.com./", now, true),
              "n1-01a: allowed until PEROW closes, any port");
        CHECK(ho::applies(c, "http://www.example.com/", now, false) && ho::applies(c, "http://other.org/", now, false),
              "n1-01a: exact hosts only");
        c.https_only_sites = "example.org";
        CHECK(!ho::applies(c, "http://EXAMPLE.org:8/", none, false), "n1-01a: a stored host opens");
        CHECK(ho::applies(c, "http://example.org/", none, true), "n1-01a: a private tab ignores stored hosts");
        CHECK(ho::applies(c, "http://a.example.org/", none, false), "n1-01a: not the subdomains of a stored host");
    }

    // ---- the secure form ----
    {
        CHECK(ho::secure_form("http://example.com/a?b#c") == "https://example.com/a?b#c", "n1-01a: path, query and fragment stay");
        CHECK(ho::secure_form("HTTP://Example.COM:8765/A") == "https://example.com:8765/A", "n1-01a: the same port, the path as written");
        CHECK(ho::secure_form("http://example.com:80/") == "https://example.com/", "n1-01a: port 80 is dropped");
        CHECK(ho::secure_form("http://u:P@example.com/") == "https://u:P@example.com/", "n1-01a: name and password stay");
        CHECK(ho::secure_form("https://example.com/").empty() && ho::secure_form("ftp://x/").empty() &&
                  ho::secure_form("javascript:alert(1)").empty() && ho::secure_form("http://").empty() && ho::secure_form("").empty(),
              "n1-01a: empty when not http");
    }

    // ---- which failures ask ----
    {
        CHECK(ho::no_secure_version("g-io-error-quark", 39, "Could not connect: Connection refused"), "n1-01a: refused");
        CHECK(ho::no_secure_version("g-tls-error-quark", 1, "Error performing TLS handshake: An unexpected TLS packet was received."),
              "n1-01a: the server does not speak TLS");
        CHECK(ho::no_secure_version("g-io-error-quark", 24, "Socket I/O timed out"), "n1-01a: the site did not answer");
        CHECK(ho::no_secure_version("g-io-error-quark", 37, "No route to host"), "n1-01a: host unreachable");
        CHECK(!ho::no_secure_version("g-resolver-error-quark", 0, "Error resolving \xE2\x80\x9Cx.invalid\xE2\x80\x9D: Name or service not known"),
              "n1-01a: name not found");
        CHECK(!ho::no_secure_version("WebKitNetworkError", 399, "Error resolving \"x\": Temporary failure in name resolution") &&
                  !ho::no_secure_version("g-resolver-error-quark", 1, "Timeout was reached"),
              "n1-01a: the name lookup");
        CHECK(!ho::no_secure_version("g-io-error-quark", 38, "Netzwerk nicht erreichbar") &&
                  !ho::no_secure_version("WebKitNetworkError", 399, "Network is unreachable"),
              "n1-01a: offline");
        CHECK(!ho::no_secure_version("WebKitNetworkError", 302, "Load request cancelled") &&
                  !ho::no_secure_version("g-io-error-quark", 19, "Operation was cancelled") &&
                  !ho::no_secure_version("WebKitPolicyError", 102, "Frame load interrupted"),
              "n1-01a: a stopped load");
    }

    // ---- the page ----
    {
        const UserConfig c;
        const std::string url = "http://example.com/a?x=\"><script>alert(1)</script>&y='";
        const std::string page = ho::page_html(c, url);
        CHECK(has(page, "<h1>This site has no secure version</h1>") &&
                  has(page, "Anyone on the same network can read and change what you see and type there."),
              "n1-01a: the words of the page");
        CHECK(!has(page, "<script>") && has(page, "&lt;script&gt;") && !has(page, "x=\">"), "n1-01a: the address is escaped");
        CHECK(has(page, "href=\"" + horeyeus::escape_html(url) + "\">Continue without protection</a>"),
              "n1-01a: Continue opens exactly the address asked for");
        CHECK(has(page, "btn-primary\" id=\"https-only-back\" autofocus") && has(page, ">Go back</button>"),
              "n1-01a: Go back comes first and has the focus");
        for (const char* other : {"https://example.com/", "javascript:alert(1)", "data:text/html,x", ""}) {
            const std::string p = ho::page_html(c, other);
            CHECK(!has(p, "<a ") && !has(p, "Continue without protection"), std::string("n1-01a: no http offer for: ") + other);
        }
        const std::string tail(5000, 'a');
        const std::string long_page = ho::page_html(c, "http://u:secret@example.com/" + tail);
        CHECK(has(long_page, "<p class=\"muted\" translate=\"no\">http://example.com/aaa") && has(long_page, "aaa...</p>") &&
                  !has(long_page, "<p class=\"muted\" translate=\"no\">http://example.com/" + std::string(400, 'a')),
              "n1-01a: the shown address is short and without name and password");
    }

    // ---- the stored list ----
    {
        UserConfig c;
        CHECK(ho::remember(c, "Example.COM:8080") && c.https_only_sites == "example.com", "n1-01a: lower case, no port");
        CHECK(ho::remember(c, "example.com") && c.https_only_sites == "example.com", "n1-01a: once");
        CHECK(ho::remember(c, "www.example.com") && c.https_only_sites == "example.com,www.example.com", "n1-01a: exact hosts");
        CHECK(!ho::remember(c, "") && !ho::remember(c, "a,b") && !ho::remember(c, "a b") && !ho::remember(c, "<x>") &&
                  !ho::remember(c, "a'b") && !ho::remember(c, std::string(300, 'a')),
              "n1-01a: an invalid host is refused");
        CHECK(ho::forget(c, "EXAMPLE.com") && c.https_only_sites == "www.example.com" && !ho::forget(c, "example.com"),
              "n1-01a: remove");
        UserConfig full;
        bool all = true;
        for (int i = 0; i < 500; ++i) all = ho::remember(full, "h" + std::to_string(i) + ".test") && all;
        const std::string before = full.https_only_sites;
        CHECK(all && !ho::remember(full, "one-more.test") && full.https_only_sites == before, "n1-01a: 500 hosts at most");
        CHECK(ho::remember(full, "h499.test"), "n1-01a: a full list still knows its hosts");
        UserConfig over;
        over.import_config_text("https_only_sites=" + before + ",one-more.test\n");
        CHECK(over.https_only_sites == before, "n1-01a: an imported list is cut at 500");
    }

    // ---- the configuration ----
    {
        UserConfig c;
        c.https_only = true;
        c.https_only_sites = "a.test,b.test";
        const std::string text = c.export_config_text();
        CHECK(has(text, "https_only=1\n") && has(text, "https_only_sites=a.test,b.test\n"), "n1-01a: written");
        UserConfig back;
        back.import_config_text(text);
        CHECK(back.https_only && back.https_only_sites == "a.test,b.test", "n1-01a: read back");
        back.import_config_text("https_only=0\nhttps_only_sites=B.test:1,,<bad>,b.test\n");
        CHECK(!back.https_only && back.https_only_sites == "b.test", "n1-01a: a hand-written list is cleaned");
        back.https_only = true;
        back.reset_to_defaults();
        CHECK(!back.https_only && back.https_only_sites.empty(), "n1-01a: reset");

        const std::string path = test_tmp_path("n1_01a_config.ini").string();
        std::filesystem::remove(path);
        UserConfig first;
        first.https_only_sites = "a.test";
        first.save(path);
        UserConfig one, two;
        one.load(path);
        two.load(path);
        ho::remember(one, "one.test");
        one.save(path);
        ho::forget(two, "a.test");
        ho::remember(two, "two.test");
        two.save(path);
        UserConfig merged;
        merged.load(path);
        CHECK(merged.https_only_sites == "one.test,two.test", "n1-01a: two windows are merged: " + merged.https_only_sites);
    }

#if defined(__linux__)
    // ---- settings, check-up and messages ----
    {
        namespace pm = horeyeus::page_messages;
        UserConfig c;
        CHECK(pm::find("cfg_https_only:") && pm::find("cfg_https_only_remove:"), "n1-01a: the messages are listed");
        CHECK(has(ho::sites_html(c), "data-optional data-empty hidden>"), "n1-01a: the list is hidden while off and empty");
        c.https_only = true;
        CHECK(has(ho::sites_html(c), "Sites that may open without protection"), "n1-01a: the list while on");
        c.https_only = false;
        c.https_only_sites = "a.test";
        CHECK(has(ho::sites_html(c), "post('cfg_https_only_remove:a.test')") && has(ho::sites_html(c), ">Remove</button>"),
              "n1-01a: a line with Remove for each stored host");

        bool line = false;
        for (const auto& it : horeyeus::privacy_checkup::items(c))
            if (it.id == "https")
                line = it.title == "Secure connections only" && it.button == "Turn on" && it.message == "cfg_https_only:1";
        CHECK(line, "n1-01a: the check-up line");

        horeyeus::keybinds::Keymap keys;
        horeyeus::site_modes::Rules rules;
        const std::string root = test_tmp_path("n1_01a_root").string();
        UserConfig live;
        CHECK(horeyeus::port::apply_setting("cfg_https_only:1", live, keys, rules, root).handled && live.https_only, "n1-01a: on");
        horeyeus::port::apply_setting("cfg_https_only:yes", live, keys, rules, root);
        CHECK(live.https_only, "n1-01a: another value changes nothing");
        horeyeus::port::apply_setting("cfg_https_only:0", live, keys, rules, root);
        CHECK(!live.https_only, "n1-01a: off");
        ho::remember(live, "a.test");
        CHECK(horeyeus::port::apply_setting("cfg_https_only_remove:a.test", live, keys, rules, root).handled &&
                  live.https_only_sites.empty(),
              "n1-01a: remove by message");
    }
#endif
    return 0;
}
