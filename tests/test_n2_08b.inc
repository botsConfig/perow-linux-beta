// Tests of item n2_08b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/app_window.hpp"

static int run_n2_08b_tests() {
    namespace aw = horeyeus::app_window;
    const std::string app = "https://mail.example.org/inbox";

    // ---- addresses ----
    CHECK(aw::web("https://User:pw@Mail.Example.org:443/x").host == "mail.example.org", "app window: addresses");
    CHECK(aw::web("https://User:pw@Mail.Example.org:443/x").port.empty(), "app window: addresses");
    CHECK(aw::web("http://[::1]:8765/a").host == "[::1]", "app window: addresses");
    CHECK(aw::web("http://[::1]:8765/a").port == "8765", "app window: addresses");
    CHECK(!aw::web("data:text/html,x").ok, "app window: addresses");
    CHECK(!aw::web("https:///nohost").ok, "app window: addresses");
    CHECK(aw::own_site(app, "https://www.mail.example.org/"), "app window: addresses");
    CHECK(aw::own_site("http://mail.example.org/", "https://mail.example.org/"), "app window: addresses");
    CHECK(!aw::own_site(app, "https://user.mail.example.org/"), "app window: addresses");
    CHECK(!aw::own_site(app, "https://mail.example.org:8443/"), "app window: addresses");

    // ---- which links stay ----
    auto link = [&](const std::string& to) { return aw::leaves(app, app, to, aw::Nav::Link, false); };
    CHECK(!link("https://mail.example.org/two"), "app window: which links stay");
    CHECK(!link("https://www.mail.example.org/two"), "app window: which links stay");
    CHECK(!link("http://mail.example.org/two"), "app window: which links stay");
    CHECK(!link("https://files.mail.example.org/a"), "app window: which links stay");   // a subdomain stays in the window
    CHECK(link("https://example.org/"), "app window: which links stay");                // the parent domain is another website
    CHECK(link("https://evilmail.example.org/"), "app window: which links stay");
    CHECK(link("https://mail.example.org.evil.example/"), "app window: which links stay");
    CHECK(link("https://mail.example.org@evil.example/"), "app window: which links stay");
    CHECK(link("https://mail.example.org:8443/"), "app window: which links stay");
    CHECK(aw::leaves("http://127.0.0.1:8765/app.html", "http://127.0.0.1:8765/app.html", "http://localhost:8765/other.html",
                     aw::Nav::Link, false), "app window: which links stay");
    CHECK(aw::leaves(app, app, "https://mail.example.org/two", aw::Nav::Link, true), "app window: which links stay");  // a new-window link
    CHECK(!aw::leaves(app, app, "https://login.example.net/", aw::Nav::Redirect, false), "app window: which links stay");
    CHECK(!aw::leaves(app, app, "https://login.example.net/", aw::Nav::Form, false), "app window: which links stay");
    CHECK(!aw::leaves(app, app, "https://login.example.net/", aw::Nav::Form, true), "app window: which links stay");
    CHECK(!aw::leaves(app, app, "https://login.example.net/", aw::Nav::Other, true), "app window: which links stay");  // window.open: a pop-up
    // on a sign-in page its own links stay; a link to a third website does not
    CHECK(!aw::leaves(app, "https://login.example.net/a", "https://login.example.net/forgot", aw::Nav::Link, false), "app window: which links stay");
    CHECK(aw::leaves(app, "https://login.example.net/a", "https://ads.example.com/", aw::Nav::Link, false), "app window: which links stay");
    CHECK(link("perow://home/"), "app window: which links stay");
    CHECK(!link("perow://act/?t=1"), "app window: which links stay");
    CHECK(link("goudp://somewhere/"), "app window: which links stay");
    CHECK(!link("mailto:a@example.org"), "app window: which links stay");

    // ---- the address line ----
    auto line = [&](const std::string& at, bool failed) { return aw::facts(app, at, failed, false); };
    CHECK(!line("https://mail.example.org/x", false).show, "app window: address line");
    CHECK(!line("https://www.mail.example.org/x", false).show, "app window: address line");
    CHECK(!line("https://mail.example.org/x", true).show, "app window: address line");  // the error page says it
    CHECK(!line("", false).show, "app window: address line");
    {
        const aw::Facts f = line("http://mail.example.org/x", false);
        CHECK(f.show && f.not_secure && f.words.empty(), "app window: address line");
        CHECK(!line("http://mail.example.org/x", true).show, "app window: address line");
    }
    CHECK(!aw::facts("http://127.0.0.1:8765/a", "http://127.0.0.1:8765/b", false, false).show, "app window: address line");
    CHECK(!aw::facts("http://localhost/a", "http://localhost/b", false, false).show, "app window: address line");
    CHECK(!aw::facts("http://[::1]/a", "http://[::1]/b", false, false).show, "app window: address line");
    {
        const aw::Facts f = aw::facts("http://127.0.0.1:8765/app.html", "http://localhost:8765/other.html", false, false);
        CHECK(f.show && f.not_secure && f.words == "Another website" && f.host == "localhost:8765", "app window: address line");
    }
    {
        const aw::Facts f = line("https://user.mail.example.org/", false);
        CHECK(f.show && !f.not_secure && f.words == "Another website" && f.host == "user.mail.example.org", "app window: address line");
    }
    {
        const aw::Facts f = line("https://mail.example.org@evil.example/p", false);
        CHECK(f.show && f.host == "evil.example", "app window: address line");
        CHECK(f.address == "https://evil.example/p", "app window: address line");
    }
    {
        const aw::Facts f = line("http://other.example/", true);
        CHECK(f.show && f.not_secure && f.words == "Did not load", "app window: address line");
    }
    {
        const aw::Facts f = line("about:blank", false);
        CHECK(f.show && f.host.empty() && f.address == "about:blank" && !f.not_secure, "app window: address line");
        CHECK(line("data:text/html,a\nb", false).address == "data:text/html,a b", "app window: address line");
    }
    {
        const std::string longhost = std::string(180, 'a') + ".bank.example.evil.test";
        CHECK(line("https://" + longhost + "/", false).host == longhost, "app window: address line");  // nothing is cut here: the label cuts at the start
    }
    CHECK(line("https://x.example/" + std::string(500, 'a'), false).address.size() < 210, "app window: address line");
    CHECK(aw::facts(app, "https://mail.example.org/", false, true).show, "app window: address line");  // a pop-up always has its line
    CHECK(aw::facts(app, "https://mail.example.org/", false, true).words.empty(), "app window: address line");
    CHECK(aw::facts(app, "", false, true).show, "app window: address line");
    CHECK(aw::spoken_lead(app, "https://accounts.example.org/") == "Another website: ", "app window: address line");
    CHECK(aw::spoken_lead(app, "http://accounts.example.org/") == "Another website, not secure: ", "app window: address line");
    CHECK(aw::spoken_lead(app, "http://mail.example.org/") == "Not secure: ", "app window: address line");
    CHECK(aw::printable("a\xE2\x80\xAE" "b\tc") == "ab c", "app window: address line");

    // ---- the window title ----
    CHECK(aw::title(app, "Mail", app, "Inbox", "?") == "Inbox, Mail", "app window: title");
    CHECK(aw::title(app, "Mail", app, "", "?") == "Mail", "app window: title");
    CHECK(aw::title(app, "Mail", "", "", "?") == "Mail", "app window: title");
    CHECK(aw::title(app, "Mail", "https://accounts.example.org/l", "Mail", "?") == "accounts.example.org: Mail, Mail", "app window: title");
    CHECK(aw::title(app, "Mail", "about:blank", "x", "Unknown address") == "Unknown address: x, Mail", "app window: title");

    // ---- "Make this website an app" ----
    CHECK(aw::add_address("https://u:p@mail.example.org/a b", "Mail & more", false) ==
          "perow://apps/?add=https%3A%2F%2Fmail.example.org%2Fa%20b&name=Mail%20%26%20more", "app window: menu entry");
    CHECK(aw::add_address("https://mail.example.org/", "New Tab", false) == "perow://apps/?add=https%3A%2F%2Fmail.example.org%2F", "app window: menu entry");
    CHECK(aw::add_address("https://x.example/", std::string(60, 'n'), false).find("&name=" + std::string(40, 'n')) != std::string::npos, "app window: menu entry");
    CHECK(aw::add_address("https://x.example/", std::string(60, 'n'), false).find(std::string(41, 'n')) == std::string::npos, "app window: menu entry");
    CHECK(aw::add_address("https://mail.example.org/", "Mail", true).empty(), "app window: menu entry");
    CHECK(aw::add_address("perow://home/", "Home", false).empty(), "app window: menu entry");
    CHECK(aw::add_address("file:///etc/hosts", "x", false).empty(), "app window: menu entry");

    // ---- the start argument ----
    {
        const char* none[] = {"perow", "https://a.example/"};
        CHECK(!aw::argument(2, none).given, "app window: --app= argument");
        const char* good[] = {"perow", "--app=http://127.0.0.1:8765/app.html"};
        CHECK(aw::argument(2, good).valid && aw::argument(2, good).url == "http://127.0.0.1:8765/app.html", "app window: --app= argument");
        const char* bad[] = {"perow", "--app=javascript:alert(1)"};
        CHECK(aw::argument(2, bad).given && !aw::argument(2, bad).valid, "app window: --app= argument");
        CHECK(!aw::valid_address("file:///etc/passwd"), "app window: --app= argument");
        CHECK(!aw::valid_address("https://a.example/\nx"), "app window: --app= argument");
        CHECK(!aw::valid_address("https://" + std::string(3000, 'a')), "app window: --app= argument");
    }

    // ---- what would be a new tab opens a normal window ----
    {
        const aw::State before = aw::state();
        aw::state() = aw::State{};
        std::vector<std::string> opened;
        auto spawn = [&](const std::string& url) { opened.push_back(url); return true; };
        CHECK(!aw::active(), "app window: new tabs go out");
        CHECK(aw::open_outside("https://a.example/", false, spawn, 1000) == "Opened in a PEROW window.", "app window: new tabs go out");
        CHECK(aw::open_outside("https://b.example/", false, spawn, 1200).empty(), "app window: new tabs go out");  // not one window after the other
        CHECK(aw::open_outside("perow://home/", false, spawn, 2000) == "Opened in a PEROW window.", "app window: new tabs go out");
        CHECK(aw::open_outside("https://c.example/", true, spawn, 3000) == "Isolated and Tor tabs cannot be opened from an app window.", "app window: new tabs go out");
        CHECK(aw::open_outside("perow://act/?t=secret", false, spawn, 4000).empty(), "app window: new tabs go out");
        CHECK(opened.size() == 2 && opened[0] == "https://a.example/" && opened[1] == "perow://home/", "app window: new tabs go out");
        CHECK(aw::open_outside("https://d.example/", false, [](const std::string&) { return false; }, 5000) ==
              "Could not open a new window.", "app window: new tabs go out");
        aw::state().address = app;
        CHECK(aw::active(), "app window: new tabs go out");
        CHECK(aw::add_address("https://x.example/", "x", false).empty(), "app window: new tabs go out");  // not offered in an app window
        aw::state() = before;
    }
    return 0;
}
