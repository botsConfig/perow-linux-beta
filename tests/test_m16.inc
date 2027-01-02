// The faults of the first Mac click test. Included by tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when
// it runs. What needs a window is looked up in the source.
#include "../src/mac_address_rules.hpp"
#include "../src/mac_texts_logic.hpp"
#include "../src/mac_view_rules.hpp"
#include "../src/port_common.hpp"
#include "../src/side_panel.hpp"
#include "../src/video_tools.hpp"

static int run_m16_tests() {
    namespace view = horeyeus::mac_view;
    namespace port = horeyeus::port;
    namespace bar = horeyeus::mac_address;

    // Split screen: equal halves, and a minimum for each.
    CHECK(view::split_left_width(1025, 1, 0.5) == 512, "m16: the halves start equal");
    CHECK(view::split_left_width(1025, 1, 0.04) == 240 && view::split_left_width(1025, 1, 0.97) == 1024 - 240,
          "m16: neither half gets narrower than the minimum");
    CHECK(view::split_left_width(301, 1, 0.9) == 150 && view::split_left_width(0, 1, 0.5) == 0, "m16: a narrow window is halved");
    CHECK(view::split_left_width(1025, 1, 0.0) == 512 && view::split_left_width(1025, 1, 2.0) == 512, "m16: no share is half");
    CHECK(view::split_share(256, 1025, 1) == 0.25 && view::split_share(5, 0, 1) == 0.5, "m16: the share of a divider");

    // Full screen by Control+Command+F: told apart before Command counts as Ctrl (which made it Find).
    CHECK(port::mac_fullscreen_key(true, true, false, false, "f"), "m16: Control+Command+F is full screen");
    CHECK(!port::mac_fullscreen_key(true, false, false, false, "f") && !port::mac_fullscreen_key(true, true, true, false, "f") &&
              !port::mac_fullscreen_key(true, true, false, false, "g"),
          "m16: Command+F stays Find");
    CHECK(port::mac_key_is_reserved(true, true, false, "f") && port::mac_key_is_reserved(true, true, false, "q"),
          "m16: Control+Command is never a Ctrl shortcut");

    // Menu keys.
    CHECK(port::mac_menu_key("plus") == "+" && port::mac_menu_key("equal") == "=" && port::mac_menu_key("minus") == "-" &&
              port::mac_menu_key("backslash") == "\\" && port::mac_menu_key("0") == "0" && port::mac_menu_key("page_up").empty(),
          "m16: the menu shows the keys of zoom");

    // The address field.
    CHECK(bar::enter_opens(true, false, false) && !bar::enter_opens(true, true, false) && !bar::enter_opens(true, false, true) &&
              !bar::enter_opens(false, false, false),
          "m16: Return opens what the field reads");
    const std::vector<std::string> rows = {"http://a.test/two", "words"};
    CHECK(bar::list_opens("words", rows, true) && !bar::list_opens("wor", rows, true) && !bar::list_opens("words", rows, false) &&
              !bar::list_opens("", rows, true),
          "m16: a chosen row of the list opens");

    // Reader mode: "closed" is not "no article".
    CHECK(view::reader_answer("closed") == view::Reader::Closed && view::reader_answer("true") == view::Reader::Opened &&
              view::reader_answer("false") == view::Reader::NoArticle && view::reader_answer("") == view::Reader::NoArticle,
          "m16: the reader's three answers");

    // The corner box hides the page's scroll bars and puts them back.
    const std::string hide = horeyeus::video_tools::hide_bars_script(), show = horeyeus::video_tools::show_bars_script();
    CHECK(hide.find("'overflow', 'hidden', 'important'") != std::string::npos && hide.find("__perowBars = saved") != std::string::npos &&
              show.find("removeProperty('overflow')") != std::string::npos && show.find("__perowBars = null") != std::string::npos,
          "m16: scroll bars go and come back");

    // Key names on the Mac; Linux and Windows keep their sentences.
    const std::string press = "No bookmarks yet. Press Ctrl+D on a page to keep it.";
    CHECK(horeyeus::mac_sentence("en", press, "Ctrl+D", false) == press, "m16: Linux and Windows keep Ctrl");
    CHECK(horeyeus::mac_sentence("en", press, "Ctrl+D", true) == "No bookmarks yet. Press \xE2\x8C\x98" "D on a page to keep it.",
          "m16: the Mac names Command+D");
    const std::string german = horeyeus::mac_sentence("de", press, "Ctrl+D", true);
    CHECK(german.find("\xE2\x8C\x98" "D") != std::string::npos && german.find("Strg") == std::string::npos && german != press,
          "m16: and in German");
    CHECK(horeyeus::mac_sentence("de", "Open as tab (Ctrl+Enter)", "Ctrl+Enter", true).find("\xE2\x8C\x98") != std::string::npos,
          "m16: the link preview's keys");
    const std::string refused = "Not saved: A would get in the way of typing. Add Ctrl, Alt or Super, or use an F-key.";
    CHECK(horeyeus::mac_texts::modifier_words(refused) ==
              "Not saved: A would get in the way of typing. Add \xE2\x8C\x98, \xE2\x8C\xA5 or Control, or use an F-key.",
          "m16: a refused shortcut names the Mac's keys");
    CHECK(horeyeus::mac_texts::modifier_words("Shortcut saved: x") == "Shortcut saved: x", "m16: other notes stay");

    horeyeus::UserConfig cfg;
    CHECK(horeyeus::side_panel::page_html(cfg, false).find("NONE.bookmarks=") == std::string::npos &&
              horeyeus::side_panel::page_html(cfg, true).find("NONE.bookmarks=") != std::string::npos,
          "m16: only the Mac side panel rewords the empty list");
    const std::string mac_notes = horeyeus::build_notes_page_html(cfg, "", true), pc_notes = horeyeus::build_notes_page_html(cfg, "", false);
    CHECK(mac_notes.find("Undo (\xE2\x8C\x98Z)") != std::string::npos && mac_notes.find("image with \xE2\x8C\x98V") != std::string::npos &&
              mac_notes.find("Undo (Ctrl+Z)") == std::string::npos && pc_notes.find("Undo (Ctrl+Z)") != std::string::npos,
          "m16: the notes page names the Mac's keys on the Mac");

    // ---- the window's side: what cannot run without a window is looked up in its source ----
    const auto source = [](const char* name) {
        std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const std::string mac = source("browser_ui_macos.mm"), keys = source("port_mac_part2.inc");
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    CHECK(has(mac, "reader_look::from_config(config), allow_fallback)") && has(mac, "mac_view::reader_answer(answer)"),
          "m16: the reader command closes an open reader");
    CHECK(has(mac, "tv.translatesAutoresizingMaskIntoConstraints = YES") && has(mac, "pages.delegate = (id)ctrl") &&
              has(mac, "split_share = 0.5;"),
          "m16: the split view is placed by its delegate");
    CHECK(has(mac, "mac_fullscreen_key(cmd, ctl, opt, shift, key)") && has(mac, "@selector(onFullScreen:)") &&
              has(mac, "NSFullScreenMenuItemEverywhere") && !has(mac, "@selector(toggleFullScreen:)"),
          "m16: one full screen item, in the window's language");
    CHECK(has(keys, "enter_opens(true, composing, modified)") && has(mac, "comboBoxWillDismiss:"),
          "m16: a chosen suggestion is opened");
    CHECK(has(mac, "[impl->window makeFirstResponder:field];\n    [field selectText:nil];"), "m16: a new tab starts in the address bar");
    CHECK(has(source("mac_media.hpp"), "video_tools::hide_bars_script()") && has(source("mac_media.hpp"), "video_tools::show_bars_script()"),
          "m16: the corner box uses it");
    return 0;
}
