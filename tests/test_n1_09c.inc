// Tests of item n1_09c. Included by tests/test_suite.cpp after the CHECK macro.
// A page that did not load for want of a connection is not told as a typing mistake.
#include "../src/builtin_extra_pages.hpp"
#include "../src/net_state.hpp"
#if defined(__linux__)
#include "../src/gtk_net_state.hpp"
#endif

#include <string>

static int run_n1_09c_tests() {
    namespace hy = horeyeus;
    using Net = hy::NetState;
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    hy::UserConfig cfg;
    const std::string unknown_name = "Error resolving 'a.example': Name or service not known";
    const std::string lookup_down = "Error resolving 'a.example': Temporary failure in name resolution";
    const std::string timeout = "Error resolving 'a.example': Connection timed out";
    const std::string certificate = "Unacceptable TLS certificate";
    const std::string typo_hint = "Check the address for typing mistakes.";
    const std::string both_hint = "Check the address for typing mistakes. If other websites do not open either, check your internet connection.";
    const std::string portal_hint = "This network may ask you to sign in first.";
    const std::string offline_hint = "Check your internet connection or Wi-Fi, then try again.";

    // ---- the system's two answers ----
    CHECK(hy::net_state_from(false, 1) == Net::Offline && hy::net_state_from(false, 4) == Net::Offline, "n1-09c: no network is offline");
    CHECK(hy::net_state_from(true, 1) == Net::NoInternet && hy::net_state_from(true, 2) == Net::NoInternet, "n1-09c: local or limited has no internet");
    CHECK(hy::net_state_from(true, 3) == Net::Portal && hy::net_state_from(true, 4) == Net::Online, "n1-09c: portal and full");
    CHECK(hy::net_state_from(true, 0) == Net::Unknown && hy::net_state_from(true, 9) == Net::Unknown, "n1-09c: another value says nothing");
#if defined(__linux__)
    CHECK(hy::current_net_state() != Net::Unknown, "n1-09c: the system's network monitor answers");
#endif

    // ---- every state with both lookup texts ----
    const struct { Net net; const std::string& reason; const char* cause; const std::string& hint; const char* what; } rows[] = {
        {Net::Unknown, unknown_name, "not-found", typo_hint, "unknown state, unknown name"},
        {Net::Unknown, lookup_down, "offline", offline_hint, "unknown state, lookup down"},
        {Net::Online, unknown_name, "not-found", typo_hint, "online, unknown name"},
        {Net::Online, lookup_down, "offline", offline_hint, "online, lookup down"},
        {Net::NoInternet, unknown_name, "not-found", both_hint, "no internet, unknown name"},
        {Net::NoInternet, lookup_down, "offline", both_hint, "no internet, lookup down"},
        {Net::Portal, unknown_name, "not-found", portal_hint, "portal, unknown name"},
        {Net::Portal, lookup_down, "offline", portal_hint, "portal, lookup down"},
        {Net::Offline, unknown_name, "offline", offline_hint, "offline, unknown name"},
        {Net::Offline, lookup_down, "offline", offline_hint, "offline, lookup down"}};
    for (const auto& r : rows) {
        const hy::LoadErrorInfo e = hy::classify_load_error(r.reason, r.net);
        CHECK(e.cause == r.cause && e.hint == r.hint, std::string("n1-09c: cause and hint, ") + r.what);
        const std::string toast = hy::load_failed_toast(r.reason, "raw text", r.net);
        CHECK(toast == (r.net == Net::Offline ? "You appear to be offline." : "Page did not load: " + e.heading), std::string("n1-09c: toast, ") + r.what);
    }

    // ---- a timeout and a certificate error do not depend on the network ----
    for (const Net net : {Net::Unknown, Net::Online, Net::NoInternet, Net::Portal, Net::Offline}) {
        const std::string n = std::to_string(static_cast<int>(net));
        for (const std::string& reason : {timeout, certificate}) {
            const hy::LoadErrorInfo a = hy::classify_load_error(reason), b = hy::classify_load_error(reason, net);
            CHECK(a.cause == b.cause && a.heading == b.heading && a.text == b.text && a.hint == b.hint && a.art == b.art,
                  "n1-09c: same page in state " + n + ": " + reason);
            CHECK(hy::load_failed_toast(reason, "raw text", net) == "Page did not load: " + a.heading, "n1-09c: same toast in state " + n + ": " + reason);
        }
    }
    CHECK(hy::classify_load_error("Connection refused", Net::Offline).cause == "refused" &&
              hy::load_failed_toast("Connection refused", "raw text", Net::Offline) == "Page did not load: The site refused the connection",
          "n1-09c: only a failed lookup is retold as offline");

    // ---- the page ----
    const std::string search = "https://s.example/?q=gogle.com";
    const std::string off = hy::build_load_error_page_html(cfg, "https://gogle.com/", unknown_name, "gogle.com", "E", search, Net::Offline);
    CHECK(has(off, "data-cause=\"offline\"") && has(off, "<h1>You appear to be offline</h1>") && !has(off, "This site could not be found"),
          "n1-09c: offline from the first moment");
    CHECK(!has(off, "id=\"err-offline\"") && !has(off, "id=\"err-search\"") && !has(off, "id=\"err-guess\""),
          "n1-09c: the offline page offers no search and no other address");
    const std::string limited = hy::build_load_error_page_html(cfg, "https://gogle.com/", unknown_name, "gogle.com", "E", search, Net::NoInternet);
    CHECK(has(limited, "This site could not be found") && has(limited, both_hint) && has(limited, "id=\"err-search\""),
          "n1-09c: without full access the page stays and its hint names the connection");

    // ---- old calls ----
    const std::string old = hy::build_load_error_page_html(cfg, "https://gogle.com/", unknown_name);
    CHECK(old == hy::build_load_error_page_html(cfg, "https://gogle.com/", unknown_name, "", "", "", Net::Unknown) &&
              has(old, "data-cause=\"not-found\"") && has(old, typo_hint) && !has(old, both_hint),
          "n1-09c: a call without a state gives the old page");
    return 0;
}
