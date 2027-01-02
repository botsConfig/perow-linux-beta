// What the second Mac click test left. Included by tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it
// runs. What needs a window is looked up in the source.
#include "../src/mac_address_rules.hpp"

static int run_m17_tests() {
    namespace bar = horeyeus::mac_address;
    using bar::ListKey;

    // The keys of the open list of suggestions.
    CHECK(bar::list_key(125, true, false, false) == ListKey::Next && bar::list_key(126, true, false, false) == ListKey::Previous &&
              bar::list_key(53, true, false, false) == ListKey::Close,
          "m17: Down, Up and Escape work the open list");
    CHECK(bar::list_key(125, false, false, false) == ListKey::None && bar::list_key(53, false, false, false) == ListKey::None,
          "m17: without a list the field keeps its keys");
    CHECK(bar::list_key(125, true, true, false) == ListKey::None && bar::list_key(125, true, false, true) == ListKey::None &&
              bar::list_key(36, true, false, false) == ListKey::None && bar::list_key(0, true, false, false) == ListKey::None,
          "m17: an input method, a modifier, Return and letters are not the list's");

    // Which row is chosen, what the field reads and what Return opens.
    bar::SuggestChoice choice;
    CHECK(!choice.open() && choice.opens("typed") == "typed" && choice.move(1).empty() && choice.row == -1,
          "m17: no list, nothing to choose");
    choice.show({"http://a.test/one", "http://a.test/two"}, "a.te");
    CHECK(choice.open() && choice.row == -1 && choice.opens("a.te") == "a.te", "m17: without a chosen row the typed text opens");
    CHECK(choice.move(1) == "http://a.test/one" && choice.opens("a.te") == "http://a.test/one", "m17: Down chooses the first row");
    CHECK(choice.move(1) == "http://a.test/two" && choice.opens("a.te") == "http://a.test/two", "m17: Down again the second");
    CHECK(choice.move(1) == "http://a.test/one", "m17: Down past the last starts again");
    CHECK(choice.move(-1) == "a.te" && choice.row == -1 && choice.opens("a.te") == "a.te", "m17: Up from the first is the typed text");
    CHECK(choice.move(-1) == "http://a.test/two" && choice.move(-1) == "http://a.test/one", "m17: and from there the last row");
    CHECK(choice.at(1) == "http://a.test/two" && choice.at(2).empty() && choice.at(-1).empty(), "m17: a click opens its row");
    choice.show({"words"}, "wor");
    CHECK(choice.row == -1 && choice.typed == "wor" && choice.opens("wor") == "wor", "m17: new rows, none chosen");
    choice.move(1);
    choice.close();
    CHECK(!choice.open() && choice.row == -1 && choice.typed.empty() && choice.opens("wo") == "wo", "m17: a closed list chooses nothing");

    // ---- the window's side: what cannot run without a window is looked up in its source ----
    const auto source = [](const char* name) {
        std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const std::string mac = source("browser_ui_macos.mm"), keys = source("port_mac_part2.inc");
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    CHECK(has(mac, "@interface HoreyeusUrlField : NSTextField") && !has(mac, "NSComboBox") &&
              has(keys, "mac_address::list_key(event.keyCode, impl->suggest.open(), composing, modified)") &&
              has(mac, "suggest.opens("),
          "m17: the address field has the browser's own list");
    CHECK(has(mac, "[split_pane removeFromSuperview];") && has(mac, "[split addArrangedSubview:split_pane];") &&
              !has(mac, "[pages addArrangedSubview:pane];"),
          "m17: no right half and no divider outside split screen");
    return 0;
}
