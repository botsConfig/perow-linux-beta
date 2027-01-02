// The address bar's rule on macOS. Included by tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/mac_address_rules.hpp"

static int run_m14_tests() {
    namespace bar = horeyeus::mac_address;

    CHECK(bar::origin_prefix("https://example.com/a/b?c#d") == "https://example.com", "m14: origin of a web address");
    CHECK(bar::origin_prefix("http://127.0.0.1:8765?x") == "http://127.0.0.1:8765", "m14: origin keeps the port");
    CHECK(bar::origin_prefix("perow://home/") == "perow://home", "m14: origin of a built-in page");
    CHECK(bar::origin_prefix("about:blank").empty() && bar::origin_prefix("data:text/html,a://b/").empty() &&
              bar::origin_prefix("example.com/x").empty() && bar::origin_prefix("").empty() && bar::origin_prefix("://x").empty(),
          "m14: addresses that name no site");

    // A page on screen: its address goes in, whatever stood there (the fault: a loaded page under an empty bar).
    CHECK(bar::bar_takes("https://example.com/", "", false, true), "m14: a loaded page fills the empty bar");
    CHECK(bar::bar_takes("https://b.test/", "https://a.test/", false, true), "m14: a link to another site");
    CHECK(bar::bar_takes("about:blank", "https://a.test/", false, true), "m14: an empty page is not shown as the site before it");
    // Typed text stays.
    CHECK(!bar::bar_takes("https://b.test/", "https://a.te", true, true) &&
              !bar::bar_takes("https://a.test/x", "https://a.test/", true, false),
          "m14: typed text is not overwritten");
    CHECK(!bar::bar_takes("", "https://a.test/", false, true) && !bar::bar_takes("https://a.test/", "https://a.test/", false, true),
          "m14: nothing new, nothing written");
    // Still loading, or the page changing its own address: the same site only.
    CHECK(bar::bar_takes("https://a.test/two#x", "https://a.test/one", false, false), "m14: pushState and fragments follow");
    CHECK(!bar::bar_takes("https://bank.test/", "https://a.test/", false, false) &&
              !bar::bar_takes("https://a.test:8443/", "https://a.test/", false, false) &&
              !bar::bar_takes("http://a.test/", "https://a.test/", false, false) &&
              !bar::bar_takes("https://a.test.evil.test/", "https://a.test/", false, false) &&
              !bar::bar_takes("about:blank", "about:config", false, false),
          "m14: a page that is not shown yet never names the bar for another site");
    return 0;
}
