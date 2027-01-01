// Tests of fix fix2_09. Included by tests/test_suite.cpp after the CHECK macro.
// Web content never reaches perow://; names cannot turn the text around.
#include "../src/app_window.hpp"
#include "../src/builtin_extra_pages.hpp"
#include "../src/builtin_pages.hpp"
#include "../src/feed_parse.hpp"
#include "../src/feeds_store.hpp"
#include "../src/https_only.hpp"
#include "../src/page_actions.hpp"
#include "../src/perow_access.hpp"
#include "../src/profiles.hpp"
#include "../src/site_apps.hpp"
#include "../src/user_scripts.hpp"

static int run_fix2_09_tests() {
    namespace pa = horeyeus::perow_access;
    auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };
    auto source = [](const char* name) {
        std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    auto count = [](const std::string& s, const std::string& part) {
        size_t n = 0;
        for (size_t at = s.find(part); at != std::string::npos; at = s.find(part, at + part.size())) ++n;
        return n;
    };
    const std::string web = "http://127.0.0.1:8765/web.html";

    // ---- the rule: web content ----
    CHECK(!pa::may_answer({web, false, false, false}) && !pa::may_answer({web, false, true, false}) &&
              !pa::may_answer({web, false, false, true}) && !pa::may_answer({"", false, true, false}) &&
              !pa::may_answer({"goudp://app/", false, true, false}) && !pa::may_answer({"about:blank", false, false, false}),
          "fix2-09: a web page gets no part, frame or navigation of perow://");
    CHECK(pa::may_answer({web, false, true, true}) && pa::may_answer({"", false, true, true}) &&
              pa::may_answer({"perow://home/", false, false, false}) && pa::may_answer({web, true, true, false}),
          "fix2-09: the browser's own loads, perow:// pages and our pages under a web address stay");
    CHECK(pa::is_internal("perow://apps/?add=x") && pa::is_internal("PEROW://apps/") && pa::is_internal("horeyeus://apps/") &&
              pa::is_internal("prowseir://settings/") && !pa::is_internal("perow-go://runtime/x") && !pa::is_internal("perow-nav://home/") &&
              !pa::is_internal("https://a.example/?u=perow://home") && pa::host_of("horeyeus://Settings?lang=fr") == "settings",
          "fix2-09: the older names of the scheme count as perow://");
    CHECK(pa::may_be_part("perow://favicon/?host=a.example") && pa::may_be_part("perow://market/__api/list?t=1") &&
              !pa::may_be_part("perow://settings/?lang=fr") && !pa::may_be_part("perow://apps/?add=x") &&
              !pa::may_be_part("perow://home/?q=/__api/"),
          "fix2-09: a built-in page is never a frame or a part of another page");
    CHECK(pa::committed_address("perow://apps/?add=x", 0).empty() && pa::committed_address("perow://apps/", 200) == "perow://apps/" &&
              pa::committed_address(web, 0) == web,
          "fix2-09: an error text of the engine under a perow:// address is no perow:// page");
    CHECK(pa::own_page(web, true, 0) && !pa::own_page(web, true, 200) && !pa::own_page(web, false, 0) &&
              !pa::own_page("data:text/html,x", true, 0) && !pa::own_page("about:blank", true, 0),
          "fix2-09: a page from a server never counts as one of our own");

    CHECK(pa::is_the_page("perow://home/", "perow://settings/", "perow://settings/#x") && pa::is_the_page("perow://home/#a", "", "perow://home/") &&
              !pa::is_the_page("perow://home/", "", "perow://settings/?lang=fr") && !pa::is_the_page("perow://home/", "perow://home/x", "perow://help/"),
          "fix2-09: a link on a built-in page loads the page itself, a frame does not");
    CHECK(has(source("gtk_perow_access.hpp"), "if (event == WEBKIT_LOAD_STARTED) {") &&
              has(source("gtk_perow_access.hpp"), "a.main_frame = perow_access::is_the_page("),
          "fix2-09: the load that has started tells the handler which request is the page");

    // ---- our own pages under a web address ----
    const horeyeus::UserConfig cfg;
    // The error page links its start page, the HTTPS-only page goes there from its "Go back" button.
    const std::pair<std::string, const char*> ours[] = {
        {horeyeus::build_load_error_page_html(cfg, "https://gone.example/", "not found"), "href=\"perow://home/\""},
        {horeyeus::https_only::page_html(cfg, "http://gone.example/"), "location.href='perow://home/'"}};
    for (const auto& [page, link] : ours) {
        const std::string out = pa::for_web_address(page);
        std::string written = link;
        written.replace(written.find("perow://"), 8, "perow-nav://");
        CHECK(has(page, link) && !has(out, "href=\"perow://") && !has(out, "href='perow://") && has(out, written),
              "fix2-09: the links of our own pages under a web address are written so that they still work");
    }
    CHECK(pa::linked_address("perow-nav://settings/?tab=general#downloads") == "perow://settings/?tab=general#downloads" &&
              pa::linked_address(web) == web,
          "fix2-09: such a link stands for the perow:// address");
    CHECK(has(pa::for_web_address("<p>href=&quot;perow://x</p><a href=\"https://a.example/?u=perow://y\">"), "u=perow://y"),
          "fix2-09: an address of a website inside such a page is not rewritten");

    // ---- the act request ----
    const auto moved = horeyeus::page_actions::parse_act(
        "perow://act/?t=tok&m=cfg_reset_defaults&back=perow%3A%2F%2Fsettings%2F", "tok", "perow://apps/");
    const auto kept = horeyeus::page_actions::parse_act(
        "perow://act/?t=tok&m=x&back=perow%3A%2F%2Fsettings%2F%3Ftab%3Dprivacy", "tok", "perow://settings/");
    CHECK(moved.ok && moved.back == "perow://apps/" && kept.back == "perow://settings/?tab=privacy",
          "fix2-09: back= returns only to the built-in page that sent the request");

    // ---- the wiring ----
    const std::string browser = source("browser_ui.cpp"), https = source("gtk_https_only.hpp");
    CHECK(count(browser, "register_uri_scheme(web_ctx_, \"perow\"") + count(browser, "register_uri_scheme(tab->own_ctx, \"perow\"") == 2 &&
              count(browser, "register_uri_scheme_as_display_isolated(") == 2,
          "fix2-09: the engine keeps perow:// to perow:// pages in every context");
    CHECK(has(browser, "gtk_perow_access::asked(webkit_uri_scheme_request_get_web_view(request), uri)") &&
              has(browser, "if (host == \"settings\" && asked.main_frame)"),
          "fix2-09: the handler asks first, and only the settings page itself changes language or corners");
    CHECK(has(browser, "gtk_perow_access::navigation(view, action, uri, new_window)") &&
              has(browser, "gtk_perow_access::new_window(view, want)") && has(browser, "if (perow_access::is_internal(uri)) return 1;"),
          "fix2-09: navigations, new windows and failed loads are held to the same rule");
    CHECK(!has(browser, "webkit_web_view_load_html(") && !has(https, "webkit_web_view_load_html(") &&
              count(browser, "gtk_perow_access::load_html(") == 2,
          "fix2-09: every page of our own under a web address is marked and rewritten");
    CHECK(has(browser, "parse_act(uri, app->config_.bridge_token, source)") && !has(browser, "handle_page_message(app, sender, act.back"),
          "fix2-09: the handlers get the page the view shows, not back=");

    // ---- pages filled from their address ----
    const std::string apps = horeyeus::site_apps_page::page_html(cfg, "perow://apps/?add=https%3A%2F%2Fa.example%2F&name=Bank", {});
    CHECK(has(apps, "e.key==='Enter'&&e.target.tagName==='INPUT'&&name.value===name.dataset.value"),
          "fix2-09: Enter creates no app from a form filled by the address");
    const fs::path root = test_tmp_path("fix2-09");
    fs::create_directories(root);
    const std::string choose = horeyeus::feeds::page_html(
        cfg, "perow://feeds/?add=https%3A%2F%2Fa.example%2F&choose=https%3A%2F%2Fa.example%2Ff.xml&name=Continue", root.string());
    CHECK(has(choose, "<p id=\"fd-choose-t\" tabindex=\"-1\">") && !has(choose, "pick.focus()") &&
              has(choose, "e.key==='Enter'&&q.value===given"),
          "fix2-09: Enter adds no feed on a page filled by the address");
    CHECK(has(horeyeus::build_home_page_html(horeyeus::BookmarkManager(), cfg), "e.key==='Enter'&&input.value===asked"),
          "fix2-09: Enter on the start page does not use a text put there by the address");
#if defined(__linux__)  // only the Linux port has profiles and their page
    CHECK(has(horeyeus::profiles_page::script(), "if(!own){made=null;at=null;}"),
          "fix2-09: the profiles page takes a focus only from its own note");
#endif

    // ---- names ----
    const std::string rlo = "\xE2\x80\xAE", rlm = "\xE2\x80\x8F", alm = "\xD8\x9C", iso = "\xE2\x81\xA7";
    CHECK(horeyeus::without_turning("a" + rlo + rlm + alm + iso + "\xE2\x80\x8E\x01\x7f\xC2\x85z") == "az" &&
              horeyeus::without_turning("\xC5\x99 \xE2\x80\x93 \xF0\x9F\x99\x82") == "\xC5\x99 \xE2\x80\x93 \xF0\x9F\x99\x82" &&
              horeyeus::without_turning("\xE2\x80\x01\xAEx") == "x",
          "fix2-09: direction marks and control characters are taken out, other text stays");
    CHECK(horeyeus::site_apps::clean_name("Bank" + rlo + " " + rlm + "fdp.exe" + alm) == "Bank fdp.exe",
          "fix2-09: an app name cannot turn the text around");
    CHECK(horeyeus::app_window::printable("a" + alm + "b\xC2\x85" "c\td") == "abc d", "fix2-09: nor the line of an app window");
    horeyeus::user_scripts::Info header, mark;
    CHECK(horeyeus::user_scripts::read_info("// ==UserScript==\n// @name Nice" + rlo + "gpj\n// ==/UserScript==\nrun();", header) &&
              header.script.name == "Nicegpj" &&
              horeyeus::user_scripts::read_info("// @name " + rlm + "Small\njavascript:run()", mark) && mark.script.name == "Small" &&
              has(header.text, rlo),
          "fix2-09: a script name is cleaned, its code is not touched");
    const auto parsed = horeyeus::feeds::parse(
        "<rss><channel><title>Ne" + rlo + "ws</title><item><title>One" + iso + " two</title><link>https://a.example/1</link></item>"
        "</channel></rss>", "https://a.example/feed");
    CHECK(parsed.title == "News" && parsed.entries.size() == 1 && parsed.entries[0].title == "One two",
          "fix2-09: feed and entry titles cannot turn the text around");
    fs::create_directories(horeyeus::feeds::store_detail::folder(root.string()));
    std::ofstream(horeyeus::feeds::store_detail::list_file(root.string()), std::ios::binary)
        << "https://a.example/feed\t1\tOld" << rlo << " title\t\n";
    std::vector<horeyeus::feeds::store_detail::Listed> listed;
    CHECK(horeyeus::feeds::store_detail::load_list(root.string(), listed) && listed.size() == 1 && listed[0].feed &&
              listed[0].feed->title == "Old title",
          "fix2-09: a title stored before is shown without the mark");

    namespace pf = horeyeus::profiles;
    const std::string refused = "A name cannot contain control characters.";
    CHECK(pf::name_error("Work" + rlm) == refused && pf::name_error("Work\xE2\x80\x8E") == refused && pf::name_error("Work" + alm) == refused,
          "fix2-09: a profile name with a direction mark is refused");
#if defined(__linux__)
    const std::string base = (root / "base").string();
    fs::create_directories(base);
    std::string id;
    CHECK(pf::create(base, "Work", id).empty() && pf::rename(base, id, "Work" + rlm) == refused, "fix2-09: the same for rename");
    std::ofstream(pf::names_file(base), std::ios::binary) << id << "\tOld" << rlm << "name\n";
    bool shown = false;
    for (const auto& p : pf::list(base)) shown = shown || (p.id == id && p.name == "Oldname");
    CHECK(shown, "fix2-09: a name stored before with a mark is kept, without it");
    CHECK(has(horeyeus::profiles_page::script(), "\\u061c\\u200e\\u200f"), "fix2-09: the profiles page says so before it posts");
#endif

    // ---- what was left over: the menu of a link on our own page, and the focus after Remove ----
    CHECK(has(browser, "webkit_context_menu_remove_all(menu);\n        life_menu_add(\"Open Link in New Tab\", 0, perow_access::linked_address(to));"),
          "fix2-09: the menu of a link on an error page never copies the stand-in address");
    CHECK(has(source("page_pictures.hpp"), "if(k==='Tab'||e.keyCode===9){"), "fix2-09: Shift+Tab stays in the panel of the pictures");
    CHECK(has(horeyeus::question_keys_js(), ".focus({focusVisible:true})") && has(source("page_pictures.hpp"), "stops[i].focus({focusVisible:true})"),
          "fix2-09: the button that Tab reaches there shows its ring, also after a click");
    CHECK(has(apps, horeyeus::question_keys_js()), "fix2-09: Tab stays in the question of the apps page");
    CHECK(has(apps, "(all[Math.min(+t[1]||0,all.length-1)]||$('ap-list')).focus()"), "fix2-09: after Remove the app in its place has the focus");
    CHECK(has(choose, "if(next)fdAsk(next,false);else fdSet('fd-gone',fdNow());post('feed-remove:'+row.dataset.url);") &&
              has(choose, "given||(!n&&fdNow()-(fdGet('fd-gone')||0)<60)"),
          "fix2-09: after Remove the next feed has the focus, or the address field");
#if defined(__linux__)
    CHECK(has(horeyeus::profiles_page::script(), "if(!r&&what==='del')r=rows()[Math.min(+q.get('row')||0,rows().length-1)];"),
          "fix2-09: after Delete the profile in its place has the focus");
#endif
    return 0;
}
