// Faults of the second Windows test round: what has a rule of its own. Included by tests/test_unit_6.cpp (after
// test_w14.inc, whose JavaScript engine it uses); kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/builtin_pages.hpp"
#include "../src/port_common.hpp"
#include "../src/site_modes.hpp"

static int run_w16_tests() {
    // ---- Ctrl+F: a page view gets the real key press ----
    {
        namespace port = horeyeus::port;
        CHECK(port::webview2_own_key("find", true, false, false, false, "f"), "w16: Ctrl+F for find is left to the page engine");
        CHECK(!port::webview2_own_key("find", true, false, true, false, "f") &&
                  !port::webview2_own_key("find", false, true, false, false, "f") &&
                  !port::webview2_own_key("find", true, false, false, false, "j"),
              "w16: a shortcut of the user's own for find is run by the browser");
        CHECK(!port::webview2_own_key("print", true, false, false, false, "f") &&
                  !port::webview2_own_key("new_tab", true, false, false, false, "t"),
              "w16: and so is every other action");
    }
    // ---- "Forget this site" takes the site out of site_modes.ini ----
    {
        std::error_code ec;
        const fs::path base = test_tmp_path("horeyeus_test_w16_modes");
        fs::remove_all(base, ec);
        fs::create_directories(base, ec);
        horeyeus::site_modes::Rules rules;
        rules.ask = false;
        rules.set("example.com", "iso");
        rules.set("sub.example.com", "tor");
        rules.set("notexample.com", "std");
        CHECK(rules.save(base.string()), "w16: the rules are written");
        horeyeus::site_modes::Rules other;  // another window, reading before the site is forgotten
        other.load(base.string());
        horeyeus::site_modes::Rules third;  // and one that adds a rule the forgetting window has not read
        third.load(base.string());
        third.set("www.example.com", "std");
        CHECK(third.save(base.string()), "w16: another window adds a rule");
        rules.forget_stored("Example.com", base.string());
        horeyeus::site_modes::Rules read;
        read.load(base.string());
        CHECK(read.sites.size() == 1 && read.sites.count("notexample.com") == 1,
              "w16: the rules of the site and its subdomains are gone, a name that only ends alike stays");
        CHECK(!read.ask, "w16: whether the browser asks is not about one site and stays");
        other.set("later.test", "iso");
        CHECK(other.save(base.string()), "w16: the other window writes again");
        read.load(base.string());
        CHECK(read.sites.count("example.com") == 0 && read.sites.count("sub.example.com") == 0 &&
                  read.sites.count("later.test") == 1,
              "w16: which does not bring the forgotten site back");
        CHECK(!rules.forget("") && !rules.forget("unknown.test"), "w16: nothing to forget changes nothing");
        fs::remove_all(base, ec);
    }
    // ---- perow://profiles follows a window that closed ----
    {
        namespace page = horeyeus::profiles_page;
        const std::vector<horeyeus::profiles::Profile> list = {
            {horeyeus::profiles::kMainId, "Main", false, true}, {"pa", "Here", true, true},
            {"pb", "Open", false, true}, {"pc", "Idle", false, false}};
        CHECK(page::held_ids(list) == "pb", "w16: only a row another window keeps from being deleted counts");
        CHECK(page::row_html(list[2]).find("data-held=\"1\"") != std::string::npos &&
                  page::row_html(list[0]).find("data-held") == std::string::npos &&
                  page::row_html(list[1]).find("data-held") == std::string::npos &&
                  page::row_html(list[3]).find("data-held") == std::string::npos,
              "w16: and only that row says so");
        const std::string window =
            "var window=this,heard={},loads=0,now=0,later=[];Date.now=function(){return now;};"
            "window.addEventListener=function(n,f){heard[n]=f;};var post=function(){};"
            "var location={search:'',reload:function(){loads++;}};"
            "window.setTimeout=function(f){later.push(f);return 0;};"
            "var question=false,typed='';var row={dataset:{id:'pb',held:'1'},classList:{contains:function(){return question;}},"
            "querySelector:function(){return {hidden:true};}};"
            "var document={hidden:false,addEventListener:function(n,f){heard[n]=f;},"
            "querySelectorAll:function(){return [row];},getElementById:function(){return {value:typed};}};"
            "function run(){later.splice(0).forEach(function(f){f();});}";
        const auto loads = [&](const std::string& steps) {
            return test_w14_detail::js({window, page::script(), steps}, "String(loads)");
        };
        const std::string got = loads("now=5000;heard.focus();run();");
        if (got != "(no engine)") {
            CHECK(got == "1", "w16: the focus draws the page again while a row is held");
            CHECK(loads("now=500;heard.focus();run();") == "0", "w16: but not right after it was loaded");
            CHECK(loads("now=5000;question=true;heard.focus();run();window.__profilesHeld('');") == "0" &&
                      loads("now=5000;typed='Wo';heard.focus();run();") == "0",
                  "w16: nor while something is asked or typed");
            CHECK(loads("window.__profilesHeld('pb');") == "0" && loads("window.__profilesHeld('');") == "1",
                  "w16: the browser's word draws it again only when the held profiles changed");
        }
    }
    return 0;
}
