// Tests of item n1_01b. Included by tests/test_suite.cpp after the CHECK macro.
// The feature switch and the view state (gtk_https_only.hpp) need a window and are not tested here.
#if defined(__linux__)
#include "../src/gtk_https_only.hpp"
#endif

static int run_n1_01b_tests() {
#if defined(__linux__)
    using horeyeus::gtk_https_only::offer_accepted;
    const std::string offered = "http://plain.example/page?a=1";
    // Every combination of mark, gesture and address: only one of them opens the page without protection.
    for (const int mark : {0, 1, 2}) {
        for (const bool gesture : {false, true}) {
            CHECK(offer_accepted(mark, gesture, offered, offered) == (mark == 2 && gesture),
                  "n1-01b: the offered address needs the mode's page and a click");
            CHECK(!offer_accepted(mark, gesture, "http://plain.example/other", offered),
                  "n1-01b: another address is never accepted");
            CHECK(!offer_accepted(mark, gesture, "https://plain.example/page?a=1", offered),
                  "n1-01b: the https address is not the offered one");
            CHECK(!offer_accepted(mark, gesture, offered, ""), "n1-01b: without an offer nothing is accepted");
            CHECK(!offer_accepted(mark, gesture, "", ""), "n1-01b: an empty address is never accepted");
        }
    }
    CHECK(offer_accepted(2, true, offered, offered), "n1-01b: a click on Continue is accepted");
    CHECK(!offer_accepted(2, true, offered + "/", offered), "n1-01b: exactly the address that was asked for");

    using horeyeus::gtk_https_only::host_key;
    CHECK(host_key("http://localhost.localdomain:8765/ok.html") == "localhost.localdomain", "n1-01b: the host without port");
    CHECK(host_key("http://user:pw@WWW.Plain.Example./a@b:1") == "www.plain.example",
          "n1-01b: no user, lower case, no dot at the end, www kept");
    CHECK(host_key("http://plain.example?next=a/b") == "plain.example", "n1-01b: a query ends the host");
    CHECK(host_key("http://[2001:db8::1]:8080/") == "[2001:db8::1]" && host_key("http://[::1]/") == "[::1]",
          "n1-01b: an IPv6 address keeps its brackets");
#endif
    return 0;
}
