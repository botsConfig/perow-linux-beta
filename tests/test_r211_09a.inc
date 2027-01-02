// Tests of item r211_09a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// App windows: PEROW's own pages open in private apps, no entry leads to an empty or refused page, the address line names
// PEROW's pages, and the privacy panel is not cut off. body, count and source come from test_shared.hpp.
#include "../src/menu_pages.hpp"
#include "../src/app_window.hpp"
#include "test_shared.hpp"

static int run_r211_09a_tests() {
    using test_fix2_13_detail::body;
    using test_fix2_13_detail::count;
    using test_fix2_13_detail::source;
    namespace aw = horeyeus::app_window;
    const auto has = [](const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; };

    // ---- D1: which addresses say nothing about the app's website
    for (const char* url : {"perow://history/", "perow://downloads", "perow://home/", "perow://clear-data/", "perow://privacy-report",
                            "perow://settings/?tab=privacy#site-asks", "perow://settings?tab=reading-aids", "perow://settings/"})
        CHECK(aw::shared_page(url), std::string("r211-09a: a page of PEROW by its name: ") + url);
    for (const char* url : {"perow://feeds/?add=x", "perow://apps/?add=x", "perow://history/?q=x", "perow://history/x",
                            "perow://history#x", "perow://settings/?tab=a&x=https", "perow://settings/?tab=", "perow://settings/?tab=a#",
                            "perow://settings/#a", "perow://act/?t=1", "perow://source/", "perow://tabs/", "perow://history.evil/",
                            "perow://", "https://a.example/", "https://history/", ""})
        CHECK(!aw::shared_page(url), std::string("r211-09a: not a shared page: ") + url);
    CHECK(std::string(aw::kLinkStays) == "Not opened in a normal window: it would be less private than this app.",
          "r211-09a: the sentence for a link that stays");

    // ---- D2: pages that show what only this process holds
    for (const char* url : {"perow://source/", "perow://page-info", "perow://qr/", "perow://tabs/"})
        CHECK(aw::only_here(url), std::string("r211-09a: only this window can show it: ") + url);
    CHECK(!aw::only_here("perow://history/") && !aw::only_here("https://source/") && !aw::only_here("perow://sources/") &&
              !aw::only_here(""),
          "r211-09a: other addresses open elsewhere");

    const std::string ui = source("browser_ui.cpp");
    const std::string open = body(ui, "BrowserTab* BrowserApp::open_tab(");
    CHECK(has(open, "if (app_window::only_here(target)) { show_status_toast(app_window::kNoSwitch); return nullptr; }") &&
              open.find("only_here(target)") < open.find("stored.load();"),
          "r211-09a: open_tab refuses those pages first");
    CHECK(has(open, "if (app_window::shared_page(target) && !force_tor && !force_isolated && !config_.tor_whole_browser) lost = false;"),
          "r211-09a: a page of PEROW opens unless a private tab was asked for");
    CHECK(has(open, "if (lost && app_window::web(target).ok) { show_status_toast(app_window::kLinkStays); return nullptr; }"),
          "r211-09a: a web link that would lose privacy stays, with its own sentence");

    // ---- D1 to D3: what an app window leaves out
    const std::string menu = body(ui, "void BrowserApp::life_extend_context_menu(");
    CHECK(has(menu, "const bool stays = app_links_stay(app->config_, src);"), "r211-09a: the link menu asks about its tab");
    CHECK(has(menu, "if (!stays) life_menu_add(\"Open Link in New Tab\", 0, link_uri);") &&
              has(menu, "if (stays && is_web_uri(perow_access::linked_address(to))) { webkit_context_menu_remove_all(menu); return; }"),
          "r211-09a: no Open Link in New Tab where web links are refused");
    CHECK(has(menu, "if (search && !stays) {"), "r211-09a: no search for the selection where web links are refused");
    CHECK(has(menu, "if (!app_window::active()) {  // both are pages another window would show empty\n            life_menu_add(\"View Page Source\""),
          "r211-09a: the link menu of an app window has no source and no page info");
    const std::string dots = body(ui, "void BrowserApp::rebuild_three_dots_menu(");
    CHECK(has(dots, "flag(menu_pages::kAppLinksStay, app_links_stay(config_, current_tab_));"), "r211-09a: the menu asks about its tab");
    CHECK(has(dots, "flag(menu_pages::kAppWindow, app_window::active());"), "r211-09a: and about its window");
    const auto shows = [](const char* id, uint32_t flags) { return horeyeus::menu_pages::find(id)->cond.holds(flags); };
    for (const char* id : {"duplicate_tab", "documentation", "contact"})
        CHECK(!shows(id, horeyeus::menu_pages::kAppLinksStay) && shows(id, 0),
              std::string("r211-09a: no duplicate and no web pages of the project where web links are refused: ") + id);
    for (const char* id : {"reopen_tab", "reopen_window", "view_source", "page_info", "all_tabs"})
        CHECK(!shows(id, horeyeus::menu_pages::kAppWindow) && shows(id, 0), std::string("r211-09a: not in an app window: ") + id);
    CHECK(has(dots, "flag(menu_pages::kPreviousSession, !app_window::active() && last_autosave(sessions_dir()));"),
          "r211-09a: an app window restores no session");
    CHECK(has(ui, "if (app_window::active() && (id == \"reopen_tab\" || id == \"reopen_window\" || id == \"view_source\" || id == \"page_info\" ||\n"
                  "                                         id == \"tabs_page\")) return;") &&
              has(ui, "if (stays && id == \"duplicate_tab\") return;") &&
              count(ui, "const bool stays = app_links_stay(config_, current_tab_);") == 2,
          "r211-09a: quick find leaves out the same");
    const std::string share = body(ui, "void BrowserApp::share_current_url(");
    CHECK(has(share, "const int entries = app_window::active() ? 2 : 3;") && has(share, "k < entries"),
          "r211-09a: an app window has no QR code");

    // ---- D3: the address line over a page of PEROW
    const std::string app = "http://localhost.localdomain:8765/app.html";
    const aw::Facts blocked = aw::facts(app, "perow://tor-blocked/", false, false);
    CHECK(blocked.show && blocked.host == "PEROW" && !blocked.not_secure && blocked.words.empty() &&
              blocked.address == "perow://tor-blocked/",
          "r211-09a: the line over a page of PEROW names PEROW");
    CHECK(aw::title(app, "Mail", "perow://tor-blocked/", "Tor blocked", "Unknown address").rfind("PEROW: ", 0) == 0,
          "r211-09a: so does the window title");
    CHECK(aw::facts(app, "about:blank", false, false).host.empty() && aw::facts(app, "about:blank", false, false).show &&
              aw::title(app, "Mail", "about:blank", "", "Unknown address") == "Unknown address: Mail",
          "r211-09a: other addresses without a host stay unknown");
    CHECK(aw::facts(app, "https://perow/", false, false).host == "perow" &&
              aw::facts(app, "https://perow/", false, false).words == "Another website",
          "r211-09a: a website cannot pass for PEROW");

    // ---- D4: the privacy panel gets its full width
    const std::string panel = body(ui, "void BrowserApp::open_privacy_panel(");
    const std::size_t drawn = panel.find("render_privacy_panel();");
    const std::size_t set = panel.find("gtk_paned_set_position(reinterpret_cast<GtkPaned*>(paned_), -1);");
    CHECK(drawn != std::string::npos && set != std::string::npos && drawn < set &&
              set < panel.find("gtk_widget_show_all(privacy_panel_);") && !has(panel, "pw - 390"),
          "r211-09a: the divider is left unset before the panel is shown");
    const std::string buttons = body(ui, "void BrowserApp::render_privacy_panel(");
    CHECK(has(buttons, "GtkWidget* text = make_wrapped_lbl(ui_i18n::say(lbl), \"\", 44);") &&
              has(buttons, "gtk_container_add(reinterpret_cast<GtkContainer*>(b), text);") &&
              !has(buttons, "gtk_button_new_with_label(ui_i18n::say(lbl)"),
          "r211-09a: the buttons of the panel wrap");
    return 0;
}
