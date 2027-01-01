// The decisions of the macOS port behind the settings that act in pages (src/mac_page_rules.hpp). Included by
// tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/mac_page_rules.hpp"

static int run_m01_tests() {
    namespace mr = horeyeus::mac_page_rules;

    const std::string script = mr::managed_script("gpc", "window.x=1;");
    CHECK(mr::is_managed(script) && script.find("\nwindow.x=1;") != std::string::npos, "m01: a switched script keeps its text behind the mark");
    CHECK(!mr::is_managed("window.x=1;") && !mr::is_managed(" " + script), "m01: other scripts are left alone");

    CHECK(mr::is_redirect(true, false), "m01: a second address while loading is a redirect");
    CHECK(!mr::is_redirect(true, true) && !mr::is_redirect(false, false), "m01: a click or a new load is not");

    for (long code : {-1001L, -1004L, -1005L, -1007L, -1010L, -1011L, -1017L})
        CHECK(mr::failure_of(code) == mr::Failure::NoSecureVersion, "m01: no server over https: " + std::to_string(code));
    for (long code : {-1003L, -1006L, -1009L, -1018L, -1019L, -1020L})
        CHECK(mr::failure_of(code) == mr::Failure::NoName, "m01: no name or offline: " + std::to_string(code));
    for (long code : {-999L, -1200L, -1201L, -1202L, -1203L, -1204L, -1205L, -1206L, 0L, 102L})
        CHECK(mr::failure_of(code) == mr::Failure::Ignore, "m01: nothing is asked after a stop or a certificate error: " + std::to_string(code));

    const std::string page = "https://example.com/a", other = "https://example.com/b";
    CHECK(mr::reload_with_gpc(true, true, "GET", false, other, page), "m01: a clicked link is loaded again with the header");
    CHECK(!mr::reload_with_gpc(false, true, "GET", false, other, page), "m01: not with the setting off");
    CHECK(!mr::reload_with_gpc(true, false, "GET", false, other, page), "m01: only a click");
    CHECK(!mr::reload_with_gpc(true, true, "POST", false, other, page), "m01: never a form");
    CHECK(!mr::reload_with_gpc(true, true, "GET", true, other, page), "m01: once");
    CHECK(!mr::reload_with_gpc(true, true, "GET", false, other, ""), "m01: a new window keeps its first load");
    CHECK(!mr::reload_with_gpc(true, true, "GET", false, page + "#part", page), "m01: a jump inside the page loads nothing");
    CHECK(!mr::reload_with_gpc(true, true, "GET", false, "perow://settings/", page), "m01: web addresses only");
    return 0;
}
