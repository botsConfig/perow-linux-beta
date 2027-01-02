// Step 3 of the new look, the address field: what the site button says and what gives way when the field is narrow.
// Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/url_field.hpp"

static int run_r12_13u_tests() {
    namespace uf = horeyeus::url_field;
    using S = horeyeus::addrbar::Security;
    CHECK(uf::site_of(S::Secure, "https://a.example/", false) == uf::Site::Secure &&
              uf::site_of(S::Secure, "https://a.example/", true) == uf::Site::Tor,
          "13u: https, and https over Tor");
    CHECK(uf::site_of(S::NotSecure, "http://a.example/", true) == uf::Site::NotSecure &&
              uf::site_of(S::NotSecure, "https://bad.example/", false) == uf::Site::NotSecure,
          "13u: a warning stays a warning, also over Tor and for a failed https load");
    CHECK(uf::site_of(S::Local, "perow://home/", true) == uf::Site::OwnPage &&
              uf::site_of(S::Local, "file:///tmp/a.html", false) == uf::Site::File,
          "13u: own pages and files");
    CHECK(std::string(uf::icon_of(uf::Site::Secure)) == "lock" && std::string(uf::icon_of(uf::Site::NotSecure)) == "warning" &&
              std::string(uf::icon_of(uf::Site::Tor)) == "globe" && std::string(uf::icon_of(uf::Site::File)) == "sliders",
          "13u: the icons of the table");
    CHECK(std::string(uf::name_of(uf::Site::Secure)) == "Secure connection. About this website" &&
              std::string(uf::name_of(uf::Site::OwnPage)) == "A page of PEROW",
          "13u: the names of the table");
    CHECK(!uf::has_website(uf::Site::OwnPage) && !uf::has_website(uf::Site::File) && uf::has_website(uf::Site::NotSecure),
          "13u: only a website has switches");
    CHECK(uf::extras_shown(320, 1.0) && !uf::extras_shown(319, 1.0) && !uf::extras_shown(479, 1.5) && uf::extras_shown(480, 1.5),
          "13u: zoom and key go below 320, by the interface size");
    CHECK(uf::word_shown(uf::Site::NotSecure, 300, 1.0) && !uf::word_shown(uf::Site::NotSecure, 299, 1.0) &&
              !uf::word_shown(uf::Site::Secure, 900, 1.0),
          "13u: only Not secure has a word, from 300 on");
    return 0;
}
