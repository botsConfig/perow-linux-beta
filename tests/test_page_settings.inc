// Settings that act in pages (src/page_settings.hpp). Included by a test unit after the CHECK macro.
#include "../src/page_settings.hpp"

static int run_page_settings_tests() {
    namespace ws = horeyeus::page_settings;
    using horeyeus::https_only::Hosts;
    auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };

    // ---- the same address, whatever the engine added ----
    CHECK(ws::same_address("http://example.org", "http://example.org/"), "page settings: slash after a bare host");
    CHECK(ws::same_address("https://example.org/a#x", "https://example.org/a"), "page settings: fragment does not count");
    CHECK(!ws::same_address("https://example.org/a/", "https://example.org/a"), "page settings: slash after a path counts");

    horeyeus::UserConfig cfg;
    cfg.bridge_token = "wstoken";
    cfg.https_only = true;
    cfg.https_only_sites.clear();

    // ---- typed http address -> https -> sent back to http -> question -> continue ----
    {
        ws::HttpsTab tab;
        Hosts session;
        CHECK(ws::on_navigation(tab, cfg, false, session, "http://example.org", false, false, false) == ws::Step::Upgrade,
              "page settings: http is tried over https");
        CHECK(ws::on_navigation(tab, cfg, false, session, "https://example.org/", false, false, false) == ws::Step::Load,
              "page settings: the https address loads");
        CHECK(ws::on_navigation(tab, cfg, false, session, "http://example.org/", true, false, false) == ws::Step::Question,
              "page settings: sent back to http asks");
        std::string host;
        CHECK(ws::on_navigation(tab, cfg, false, session, "http://example.org/", false, true, true, &host) == ws::Step::Allowed &&
                  host == "example.org" && session.count("example.org") == 1 && tab.allowed.empty(),
              "page settings: the question page's link is allowed for the session");
        CHECK(ws::on_navigation(tab, cfg, false, session, "http://example.org/b", false, true, false) == ws::Step::Load,
              "page settings: an allowed host is not asked again");
    }
    // ---- a web page cannot allow itself; private tabs keep their own list ----
    {
        ws::HttpsTab tab;
        Hosts session;
        tab.offer = "http://example.org/";
        CHECK(ws::on_navigation(tab, cfg, false, session, "http://example.org/", false, true, false) == ws::Step::Upgrade &&
                  session.empty(), "page settings: only the browser's page may continue");
        tab.offer = "http://example.org/";
        CHECK(ws::on_navigation(tab, cfg, true, session, "http://example.org/", false, true, true) == ws::Step::Allowed &&
                  session.empty() && tab.allowed.count("example.org") == 1, "page settings: a private tab leaves no trace");
    }
    // ---- a site that sends the browser round in circles ----
    {
        ws::HttpsTab tab;
        Hosts session;
        ws::on_navigation(tab, cfg, false, session, "http://example.org/0", false, false, false);
        bool asked = false;
        for (int i = 1; i <= 8 && !asked; ++i)
            asked = ws::on_navigation(tab, cfg, false, session, "http://example.org/" + std::to_string(i % 2 + 1), true, false,
                                      false) == ws::Step::Question;
        CHECK(asked, "page settings: a redirect circle ends in the question");
    }
    // ---- off, and addresses that are left alone ----
    {
        ws::HttpsTab tab;
        Hosts session;
        CHECK(ws::on_navigation(tab, cfg, false, session, "http://192.168.1.1/", false, true, false) == ws::Step::Load,
              "page settings: an IP address is not upgraded");
        horeyeus::UserConfig off = cfg;
        off.https_only = false;
        CHECK(ws::on_navigation(tab, off, false, session, "http://example.org/", false, true, false) == ws::Step::Load,
              "page settings: off changes nothing");
    }
    // ---- a failed load ----
    {
        ws::HttpsTab tab;
        Hosts session;
        ws::on_navigation(tab, cfg, false, session, "http://example.org/p", false, true, false);
        CHECK(ws::question_after_failure(tab, cfg, false, session, "https://example.org/p", "", true) == "http://example.org/p",
              "page settings: no secure version asks about the typed address");
        ws::on_loaded(tab);
        CHECK(tab.asked.empty() && tab.offer.empty(), "page settings: a loaded page ends the attempt");
        CHECK(ws::question_after_failure(tab, cfg, false, session, "https://name.org/", "https://name.org", true) ==
                  "http://name.org/", "page settings: a name the browser made https asks too");
        CHECK(ws::question_after_failure(tab, cfg, false, session, "https://name.org/", "https://name.org", false).empty(),
              "page settings: an unknown name keeps the error page");
        CHECK(ws::question_after_failure(tab, cfg, false, session, "https://typed.org/", "", true).empty(),
              "page settings: an address typed with https keeps the error page");
    }
    // ---- page scripts ----
    CHECK(has(ws::gpc_on_script(), "globalPrivacyControl") && has(ws::gpc_off_script(), "delete"), "page settings: GPC scripts");
    CHECK(ws::js_text("a\"b\\c\n") == "\"a\\\"b\\\\c\\u000a\"", "page settings: script strings are escaped");
    const std::string cookies = ws::cookie_on_script({"example.org"});
    CHECK(has(cookies, "indexOf(h)") && has(cookies, "[\"example.org\"]") && has(cookies, "replaceSync"),
          "page settings: the banner sheet skips sites with blocking off");
    CHECK(has(cookies, "onetrust"), "page settings: the banner sheet has the shared rules");
    CHECK(has(ws::cookie_off_script(), "adoptedStyleSheets"), "page settings: the banner sheet can be taken off");

    // ---- picture pages ----
    CHECK(has(ws::picture_page("T", "data:image/png;base64,AA", "#000"), "<img alt=\"\" src=\"data:image/png;base64,AA\">"),
          "page settings: a picture page shows its picture");
    CHECK(ws::favicon_query_host("perow://favicon/?host=example.org&v=2") == "example.org" &&
              ws::favicon_query_host("perow://favicon/").empty(), "page settings: the host of a favicon address");
    return 0;
}
