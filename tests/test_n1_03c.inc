// Tests of item n1_03c. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/gtk_site_blocking.hpp"

static int run_n1_03c_tests() {
    using horeyeus::SitePrefs;
    using horeyeus::gtk_blocking::wants_filter;

    // Storage: set, survive the text round trip, remove.
    SitePrefs a;
    CHECK(!a.blocking_off("example.com"), "Blocking is on for a site with no stored choice");
    a.set_blocking_off("Example.COM", true);
    a.set_blocking_off("bad host", true);
    CHECK(a.blocking_off("example.com") && a.blocking_off_hosts() == std::vector<std::string>{"example.com"},
          "Blocking off is stored for the host, an invalid host is ignored");
    CHECK(a.serialize().find("blocking=off\n") != std::string::npos && SitePrefs::parse(a.serialize()).blocking_off("example.com"),
          "Blocking off survives the text round trip");
    CHECK(SitePrefs::parse("[a.test]\nblocking=on\n").hosts().empty() && !SitePrefs::parse("[a.test]\nblocking=yes\n").blocking_off("a.test"),
          "Only blocking=off switches blocking off");
    const SitePrefs old = SitePrefs::parse("[a.test]\nzoom=1.5\nreader=1\n");
    CHECK(!old.blocking_off("a.test") && old.blocking_off_hosts().empty(), "A file of an older version leaves blocking on");
    CHECK(a != SitePrefs(), "A stored exception makes the preferences differ");
    a.set_blocking_off("example.com", false);
    CHECK(!a.blocking_off("example.com") && a.hosts().empty(), "Turning blocking on again leaves nothing stored");

    // JSON for the pages.
    SitePrefs j = SitePrefs::parse("[a.test]\nzoom=1.5\n[b.test]\nblocking=off\n");
    const std::string json = j.to_json();
    CHECK(json.find("\"blocking\":\"on\"") != std::string::npos && json.find("\"blocking\":\"off\"") != std::string::npos,
          "The JSON says for every site whether blocking is on");

    // Two windows over one file.
    const std::filesystem::path file = test_tmp_path("n1_03c_site_prefs.ini");
    std::error_code ec;
    std::filesystem::remove(file, ec);
    SitePrefs one, two;
    one.set_blocking_off("one.test", true);
    CHECK(one.save_file(file), "The first window stores its exception");
    two.set_blocking_off("two.test", true);
    CHECK(two.save_file(file) && two.blocking_off("one.test") && two.blocking_off("two.test"),
          "A second window keeps the exception of the first one");
    one.refresh(file);
    one.set_blocking_off("one.test", false);
    CHECK(one.save_file(file), "The first window turns blocking on again");
    two.set_zoom("two.test", 1.25);
    CHECK(two.save_file(file) && !two.blocking_off("one.test") && two.blocking_off("two.test"),
          "A window with an old copy does not bring back a removed exception");
    two.clear("two.test");
    CHECK(two.save_file(file) && two.blocking_off_hosts().empty(), "Reset this site removes the exception");
    std::filesystem::remove(file, ec);

    // Which views get the filter.
    CHECK(wants_filter(true, false, false), "A normal page is filtered");
    CHECK(!wants_filter(true, false, true), "A page of an excepted site is not filtered");
    CHECK(wants_filter(true, true, true), "Isolated and Tor tabs ignore stored exceptions");
    CHECK(!wants_filter(false, false, false) && !wants_filter(false, true, false), "Without a list there is no filter");

    // Pages.
    namespace sc = horeyeus::site_cards;
    const std::vector<sc::SiteView> views = sc::read_sites(json);
    CHECK(views.size() == 2 && !views[0].blocking_off && views[1].blocking_off, "Site settings reads the choice");
    CHECK(sc::summary(views[1], {}) == "Blocking off", "The closed card says that blocking is off");
    CHECK(sc::card_html(views[1], {}).find("data-kind=\"blocking\"") != std::string::npos &&
              sc::card_html(views[0], {}).find("data-kind=\"blocking\"") == std::string::npos,
          "Site settings offers to remove an exception, only where there is one");

    horeyeus::PageInfoData info;
    info.url = "https://a.test/";
    info.host = "a.test";
    info.kind = horeyeus::page_facts::PageKind::Https;
    CHECK(horeyeus::page_info_html(info).find("<option value=\"on\" selected>On</option>") != std::string::npos,
          "Page info shows blocking as on");
    info.blocking_off = true;
    CHECK(horeyeus::page_info_html(info).find("<option value=\"off\" selected>Off for this site</option>") != std::string::npos,
          "Page info shows that blocking is off for the site");
    info.is_private = true;
    CHECK(horeyeus::page_info_html(info).find("Off for this site") == std::string::npos,
          "Isolated tabs are not offered the choice");

    CHECK(horeyeus::page_facts::may_choose("a.test", "a.test", false, "blocking") &&
              !horeyeus::page_facts::may_choose("a.test", "a.test", true, "blocking") &&
              !horeyeus::page_facts::may_choose("a.test", "b.test", false, "blocking"),
          "Page info may choose blocking only for its own site in a normal tab");
    return 0;
}
