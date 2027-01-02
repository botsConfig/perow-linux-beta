// The side panel beside a private tab and its bookmarks of PEROW's own pages, the Tor page with and without an address,
// and the note in Settings. Included by tests/test_unit_1.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/builtin_pages.hpp"
#include "../src/side_panel.hpp"
#include "../src/tor_page.hpp"

static int run_r12_08b_tests() {
    namespace sp = horeyeus::side_panel;
    namespace tp = horeyeus::tor_page;
    horeyeus::UserConfig cfg;
    cfg.bridge_token = "r1208b";

    // ---- the line above the history of a private tab ----
    {
        CHECK(sp::private_kind(false, false) == 0 && sp::private_kind(true, false) == 1 && sp::private_kind(false, true) == 2 &&
                  sp::private_kind(true, true) == 2,
              "r12-08b: a normal, an isolated and a Tor tab");
        const std::string html = sp::page_html(cfg);
        const size_t tabs = html.find("role=\"tablist\""), line = html.find("id=\"private\" role=\"status\"></p>"), list = html.find("<div id=\"list\">");
        CHECK(tabs != std::string::npos && line != std::string::npos && list != std::string::npos && tabs < line && line < list,
              "r12-08b: the line stands between the three lists and the first row, empty at first");
        CHECK(html.find("History of your normal tabs. This private tab is not recorded.") != std::string::npos &&
                  html.find("function sidePrivate(kind)") != std::string::npos && html.find("var kind=section==='history'?front:0;") != std::string::npos &&
                  html.find("<template id=\"i-shield\">") != std::string::npos && html.find("<template id=\"i-globe\">") != std::string::npos,
              "r12-08b: its text and icons, for the history list only");
    }

    // ---- bookmarks of PEROW's own pages ----
    {
        sp::List l;
        l.ok = true;
        l.section = "bookmarks";
        const char* pages[] = {"perow://home", "perow://home/", "perow://settings/?tab=privacy", "horeyeus://notes/", "PEROW://history/"};
        const char* refused[] = {"perow://act/?t=x&m=priv_js_toggle", "horeyeus://act/", "perow://side/", "perow://", "perow:home",
                                 "javascript:alert(1)", "data:text/html,x"};
        std::vector<sp::Row> rows;
        for (const char* url : pages) {
            CHECK(sp::opens(url) && sp::parse_act(std::string("{\"url\":\"") + url + "\"}").ok, std::string("r12-08b: opened: ") + url);
            sp::Row r;
            r.kind = "bookmark";
            r.url = url;
            rows.push_back(r);
        }
        for (const char* url : refused) {
            CHECK(!sp::opens(url) && !sp::parse_act(std::string("{\"url\":\"") + url + "\"}").ok, std::string("r12-08b: refused: ") + url);
            sp::Row r;
            r.kind = "bookmark";
            r.url = url;
            rows.push_back(r);
        }
        bool more = false;
        CHECK(sp::pick(l, rows, 1800000000, more).size() == 5, "r12-08b: the panel lists the pages the bookmarks page opens");
    }

    // ---- was an address asked for ----
    {
        CHECK(!tp::has_address("") && !tp::has_address("perow://home/") && !tp::has_address("perow://tor-blocked/") &&
                  !tp::has_address("horeyeus://home/") && !tp::has_address("about:blank"),
              "r12-08b: a new tab's start page is no address");
        CHECK(tp::has_address("https://example.org/") && tp::has_address("http://abc.onion/") && tp::has_address("file:///tmp/a"),
              "r12-08b: a website is");
        CHECK(tp::reached_the_site("g-tls-error-quark") && !tp::reached_the_site("g-io-error-quark") &&
                  !tp::reached_the_site("WebKitNetworkError") && !tp::reached_the_site(""),
              "r12-08b: only a TLS or certificate error came from the site");
    }

    // ---- both texts of the Tor page ----
    {
        const std::string sentence = "The address has not been opened, because Tor is not available.";
        const std::string with = horeyeus::build_tor_blocked_page_html(cfg);
        CHECK(with.find("<title>Tor is not running // PEROW</title>") != std::string::npos &&
                  with.find("<h1>Tor is not running</h1><p>Nothing was sent.</p>") != std::string::npos &&
                  with.find(sentence) != std::string::npos && with.find("post('tor_retry')") != std::string::npos &&
                  with.find("post('tor_direct')") != std::string::npos && with.find(" autofocus ") != std::string::npos,
              "r12-08b: with an address, the sentence and both buttons");
        const std::string none = horeyeus::build_tor_blocked_page_html(cfg, true, false);
        CHECK(none.find("<p>Start it to use this tab.</p>") != std::string::npos && none.find(sentence) == std::string::npos &&
                  none.find("post('tor_retry')") != std::string::npos && none.find("tor_direct") == std::string::npos,
              "r12-08b: without one, only Retry Tor");
        const std::string app = horeyeus::build_tor_blocked_page_html(cfg, true, true, true);
        CHECK(app.find("<p>Start Tor to open this app.</p>") != std::string::npos && app.find("tor_direct") == std::string::npos,
              "r12-08b: an app window");
        const std::string onion = horeyeus::build_tor_blocked_page_html(cfg, false, true);
        CHECK(onion.find(sentence) == std::string::npos && onion.find("tor_direct") == std::string::npos,
              "r12-08b: nothing speaks of a normal connection where there is none");
        CHECK(with.find("Connecting") == std::string::npos && with.find("Still no connection") == std::string::npos,
              "r12-08b: a port that does not replace the page does not say Connecting");
        const std::string waits = horeyeus::build_tor_blocked_page_html(cfg, true, true, false, tp::Retry::Waits);
        const std::string failed = horeyeus::build_tor_blocked_page_html(cfg, true, true, false, tp::Retry::Failed);
        CHECK(waits.find("this.disabled=true;this.textContent='Connecting\xE2\x80\xA6'") != std::string::npos &&
                  waits.find("post('tor_retry')") != std::string::npos && waits.find("Still no connection") == std::string::npos &&
                  failed.find("<span>Still no connection to Tor.</span>") != std::string::npos,
              "r12-08b: Connecting while it tries, and the line after a try that found no Tor");
    }

    // ---- the note in Settings moves nothing ----
    {
        const fs::path dir = test_tmp_path("r12-08b-settings");
        fs::remove_all(dir);
        fs::create_directories(dir);
        horeyeus::ExtensionsManager em;
        em.init((dir / "extensions").string());
        horeyeus::PrivacyManager pm;
        pm.init_directories((dir / "privacy").string());
        const std::string html = horeyeus::build_settings_page_html(cfg, em, "privacy", &pm);
        const size_t last = html.rfind("</section>"), bar = html.find("id=\"reload-hint\""), end = html.find("</main>");
        CHECK(last != std::string::npos && bar != std::string::npos && last < bar && bar < end, "r12-08b: the note is outside the sections");
        CHECK(html.find(".rh{position:fixed;bottom:16px") != std::string::npos && html.find(".main.rh-open{padding-bottom:80px}") != std::string::npos &&
                  html.find("role=\"status\"></span>") != std::string::npos && html.find("aria-label=\"Close\"") != std::string::npos &&
                  html.find("t.textContent='Applies to pages you load from now on.'") != std::string::npos &&
                  html.find(",20000);") != std::string::npos,
              "r12-08b: fixed at the bottom, space for it at the end, said when shown, gone after 20 seconds");
        fs::remove_all(dir);
    }
    return 0;
}
