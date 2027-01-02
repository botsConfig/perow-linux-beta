// The pages of the three-dot menu (menu_pages.hpp): every entry of the former one-list menu is there exactly once, the
// conditions, and the keyboard rules. Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when
// it runs.
#include "../src/menu_pages.hpp"

#include <set>

static int run_r12_13m_tests() {
    namespace mp = horeyeus::menu_pages;

    // ---- the entries of the former menu, written down by hand: former label -> id ----
    const std::pair<const char*, const char*> former[] = {
        {"New tab", "new_tab"}, {"New Window", "new_window"}, {"Profiles", "profiles"},
        {"New isolated tab", "isolated_tab"}, {"New Tor tab", "tor_tab"}, {"Reopen closed tab", "reopen_tab"},
        {"Reopen closed window", "reopen_window"}, {"Recently closed", "recently_closed"},
        {"Tab switcher", "tab_switcher"}, {"All open tabs", "all_tabs"}, {"Duplicate tab", "duplicate_tab"},
        {"New workspace", "new_workspace"}, {"Make this website an app", "make_app"}, {"Split screen", "split"},
        {"Mute tab", "mute"}, {"What is playing", "playing"}, {"Close tab", "close_tab"},
        {"Forward", "forward"}, {"Home", "home"}, {"Command bar", "command_bar"},
        {"Bookmark this page", "bookmark_page"}, {"Stay signed in", "stay_signed_in"},
        {"View page source", "view_source"}, {"Page info", "page_info"}, {"Reader mode", "reader"},
        {"Save to reading list", "save_reading_list"}, {"Find in page", "find"}, {"Quick find", "quick_find"},
        {"Full screen", "fullscreen"}, {"Zoom in", "zoom_in"}, {"Zoom out", "zoom_out"},
        {"Reset zoom", "zoom_reset"}, {"Zoom text only", "zoom_text_only"}, {"Print or save as PDF", "print"},
        {"Save page as", "save_page"}, {"Save as PDF", "save_pdf"}, {"PDF tool rows", "pdf_tools"},
        {"Allow or block autoplay", "autoplay"}, {"Screenshot of the whole page", "screenshot_full"},
        {"Screenshot of a part", "screenshot_part"}, {"Share page", "share_page"},
        {"Fill password", "fill_password"}, {"Fill address form", "fill_address"},
        {"Save page for offline reading", "save_offline"}, {"Hide an element on this page", "hide_element"},
        {"Copy link to selected text", "copy_text_link"}, {"Print selection", "print_selection"},
        {"Copy page as Markdown", "copy_markdown"},
        {"Add search keyword from the focused search box", "add_search_keyword"},
        {"Bookmarks", "bookmarks"}, {"Reading list", "reading_list"}, {"Feeds", "feeds"}, {"History", "history"},
        {"Downloads", "downloads"}, {"Notes", "notes"}, {"Extensions", "extensions"},
        {"Extensions and themes market", "market"}, {"Forum", "forum"}, {"PEROW AI", "ai"},
        {"Passkeys", "passkeys"}, {"Passwords", "passwords"}, {"Open file", "open_file"}, {"Account", "account"},
        {"Tor for the whole browser", "tor_whole"}, {"Isolate every new tab", "isolate_tabs"},
        {"JavaScript blocker", "js_blocker"}, {"Privacy panel", "privacy_panel"}, {"Side panel", "side_panel"},
        {"Site modes", "site_modes"}, {"Site settings", "site_settings"}, {"Cookie manager", "cookies"},
        {"Privacy report", "privacy_report"}, {"Forget this site", "forget_site"},
        {"Delete browsing data", "clear_data"}, {"Themes and corners", "themes"}, {"Reskin rows", "reskin"},
        {"Choose reskins", "choose_reskins"}, {"Interface size", "interface_size"}, {"Language", "language"},
        {"Developer beta layouts", "dev_beta"}, {"All settings", "settings"}, {"Set up PEROW", "onboarding"},
        {"View or edit config", "config"}, {"Extensions (.pext)", "pext"}, {"Check for updates", "updates"},
        {"Saved sessions", "saved_sessions"}, {"Restore previous session", "restore_session"},
        {"Keyboard shortcuts", "shortcuts"}, {"Documentation", "documentation"},
        {"Contact and support", "contact"}, {"Developer tools", "devtools"}, {"About PEROW", "about"},
    };

    std::set<std::string> table;
    for (const mp::Entry& e : mp::entries()) CHECK(table.insert(e.id).second, std::string("r12-13m: twice ") + e.id);
    for (const auto& z : mp::kZoomParts) CHECK(table.insert(z.id).second, std::string("r12-13m: twice ") + z.id);
    std::set<std::string> seen;
    for (const auto& f : former) {
        CHECK(seen.insert(f.second).second, std::string("r12-13m: listed twice ") + f.first);
        CHECK(table.count(f.second) == 1, std::string("r12-13m: missing ") + f.first);
    }
    // What is new: the zoom row, the submenu rows, "Toolbar buttons" and "Your devices".
    const std::set<std::string> added = {"zoom", "sub_tabs", "sub_tools", "sub_library", "sub_privacy",
                                         "sub_appearance", "sub_help", "toolbar_buttons", "your_devices"};
    for (const auto& id : table) CHECK(seen.count(id) + added.count(id) == 1, "r12-13m: unexpected " + id);

    // ---- pages and conditions ----
    const mp::Page pages[] = {mp::Page::First, mp::Page::Tabs, mp::Page::Tools, mp::Page::Library,
                              mp::Page::Privacy, mp::Page::Appearance, mp::Page::Help};
    for (uint32_t flags : {0u, uint32_t(mp::kPasswordManager), ~0u, ~uint32_t(mp::kPasswordManager)}) {
        std::set<std::string> shown;
        for (mp::Page p : pages) {
            bool rows_begun = false;
            for (const mp::Entry* e : mp::layout(p, flags)) {
                CHECK(shown.insert(e->id).second, std::string("r12-13m: shown twice ") + e->id);
                if (!mp::is_tile(*e, flags)) rows_begun = true;
                else CHECK(p == mp::Page::First && !rows_begun, "r12-13m: tiles stand first");
            }
        }
    }
    const auto with = mp::layout(mp::Page::First, mp::kPasswordManager);
    const auto without = mp::layout(mp::Page::First, 0);
    CHECK(std::string(with[3]->id) == "passwords", "r12-13m: passwords tile");
    CHECK(std::string(without[3]->id) == "extensions", "r12-13m: extensions takes the tile");
    CHECK(with.size() == 18 && without.size() == 18, "r12-13m: 6 tiles, 5 rows, 7 rows");
    CHECK(mp::find("home")->cond.holds(mp::kHomeButtonOff), "r12-13m: home when its button is off");
    CHECK(!mp::find("forward")->cond.holds(mp::kHomeButtonOff), "r12-13m: forward only when the toolbar hides it");
    CHECK(!mp::find("command_bar")->cond.holds(mp::kToolbarHidesNav), "r12-13m: command bar needs vim mode");
    CHECK(!mp::find("restore_session")->cond.holds(mp::kPreviousSession | mp::kAppWindow), "r12-13m: app window");
    CHECK(std::string(mp::page_title(mp::Page::Tools)) == "Page tools", "r12-13m: submenu title");
    CHECK(!mp::has_header(1) && mp::has_header(2), "r12-13m: header from two workspaces");

    // ---- keyboard: 6 tiles, 12 rows ----
    using K = mp::Key;
    CHECK(mp::next_focus(0, 6, 18, K::Right) == 1 && mp::next_focus(1, 6, 18, K::Right) == 1, "r12-13m: right");
    CHECK(mp::next_focus(1, 6, 18, K::Left) == 0 && mp::next_focus(2, 6, 18, K::Left) == 2, "r12-13m: left");
    CHECK(mp::next_focus(1, 6, 18, K::Down) == 3 && mp::next_focus(5, 6, 18, K::Down) == 6, "r12-13m: down");
    CHECK(mp::next_focus(6, 6, 18, K::Up) == 4 && mp::next_focus(3, 6, 18, K::Up) == 1, "r12-13m: up");
    CHECK(mp::next_focus(17, 6, 18, K::Down) == 0 && mp::next_focus(0, 6, 18, K::Up) == 17, "r12-13m: around");
    CHECK(mp::next_focus(3, 5, 9, K::Down) == 4, "r12-13m: a last row with one tile");
    CHECK(mp::on_key(K::Right, 11, 6, 18, false, true).act == mp::Act::Open, "r12-13m: right opens");
    CHECK(mp::on_key(K::Left, 2, 0, 5, true, false).act == mp::Act::Back, "r12-13m: left goes back");
    CHECK(mp::on_key(K::Enter, 0, 0, 5, true, false).act == mp::Act::Back, "r12-13m: the way back");
    CHECK(mp::on_key(K::Escape, 0, 6, 18, false, false).act == mp::Act::Close, "r12-13m: escape closes");
    CHECK(mp::back_focus(with, mp::Page::Tabs) == 11, "r12-13m: back to the row one came from");

    const std::vector<std::string> labels = {"", "Downloads", "History", "delete", "\xD0\x98\xD1\x81\xD1\x82"};
    CHECK(mp::jump_to_letter(labels, 0, 'd') == 1 && mp::jump_to_letter(labels, 1, 'D') == 3, "r12-13m: letters");
    CHECK(mp::jump_to_letter(labels, 3, 'd') == 1, "r12-13m: letters go around");
    CHECK(mp::jump_to_letter(labels, 0, 0x438) == 4, "r12-13m: Cyrillic");
    CHECK(mp::jump_to_letter(labels, 0, 'z') == -1, "r12-13m: no such letter");
    return 0;
}
