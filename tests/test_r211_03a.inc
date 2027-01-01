// Tests of item r211_03a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/peek.hpp"

static int run_r211_03a_tests() {
    namespace peek = horeyeus::peek;
    constexpr unsigned kShift = 1, kLock = 2, kCtrl = 4, kAlt = 8, kNum = 16;

    // ---- which clicks ask for a preview ----
    CHECK(peek::wants(true, true, 1, kAlt), "03a: Alt+click or Alt+Enter on a link asks for the preview");
    CHECK(peek::wants(true, true, 1, kAlt | kLock | kNum), "03a: lock keys do not count");
    CHECK(!peek::wants(true, true, 1, 0), "03a: a plain click does not");
    CHECK(!peek::wants(true, true, 2, kAlt), "03a: the middle button does not");
    CHECK(!peek::wants(true, true, 3, kAlt), "03a: the right button does not");
    CHECK(!peek::wants(true, true, 1, kCtrl | kAlt), "03a: Ctrl+Alt does not");
    CHECK(!peek::wants(true, true, 1, kShift | kAlt), "03a: Shift+Alt does not");
    CHECK(!peek::wants(true, false, 1, kAlt), "03a: no user gesture, no preview");
    CHECK(!peek::wants(false, true, 1, kAlt), "03a: a navigation by script is not a link click");

    // ---- where it is offered ----
    const peek::Place room{false, false, false, 900, 600};
    CHECK(peek::offered("https://example.com/a", room), "03a: an https link is offered");
    CHECK(peek::offered("HTTP://Example.com", room), "03a: an http link is offered, whatever the letters");
    for (const char* other : {"goudp://chat", "go://page", "perow://home/", "file:///etc/passwd", "javascript:alert(1)", "data:text/html,x",
                              "mailto:a@b.example", "ftp://files.example/", "https://", ""})
        CHECK(!peek::offered(other, room), std::string("03a: not offered: ") + other);
    CHECK(!peek::offered("https://example.com/", {true, false, false, 900, 600}), "03a: not in a goudp tab");
    CHECK(!peek::offered("https://example.com/", {false, true, false, 900, 600}), "03a: not in an app window");
    CHECK(!peek::offered("https://example.com/", {false, false, true, 900, 600}), "03a: not while split screen is open");
    CHECK(!peek::offered("https://example.com/", {false, false, false, 499, 600}), "03a: not in a narrow page area");
    CHECK(!peek::offered("https://example.com/", {false, false, false, 900, 349}), "03a: not in a low page area");
    CHECK(peek::offered("https://example.com/", {false, false, false, 500, 350}), "03a: 500 x 350 is enough");

    // ---- shortcuts ----
    CHECK(peek::for_action("close_tab") == peek::Next::Close, "03a: Ctrl+W closes the card");
    for (const char* action : {"find", "bookmark", "new_tab", "reload", "close_tabs_right"})
        CHECK(peek::for_action(action) == peek::Next::AsTab, std::string("03a: the card becomes a tab first: ") + action);
    CHECK(peek::line_key(0xff0d, kCtrl) && peek::line_key(0xff8d, kCtrl | kNum), "03a: Ctrl+Enter on the line");
    CHECK(!peek::line_key(0xff0d, 0) && !peek::line_key(0xff0d, kCtrl | kShift) && !peek::line_key('a', kCtrl),
          "03a: Enter alone, Ctrl+Shift+Enter and Ctrl+A stay what they are");

    // ---- the address ----
    const peek::Address plain = peek::address_of("https://Example.com/one.html?q=1");
    CHECK(plain.host == "example.com" && plain.full == "example.com/one.html?q=1" && !plain.not_secure, "03a: host first, no scheme");
    CHECK(peek::address_of("https://example.com/").full == "example.com", "03a: the lone slash is not shown");
    CHECK(peek::address_of("http://127.0.0.1:8000/x").not_secure, "03a: http is marked Not secure");
    CHECK(peek::address_of("http://127.0.0.1:8000/x").host == "127.0.0.1:8000", "03a: the port stays with the host");
    const peek::Address trick = peek::address_of("https://bank.example@evil.example/login");
    CHECK(trick.host == "evil.example" && trick.full == "evil.example/login", "03a: a user name never stands as the host");
    const peek::Address wide = peek::address_of("https://" + std::string(400, 'a') + ".end.example/p");
    CHECK(wide.host.size() < 270 && wide.host.find(".end.example") != std::string::npos, "03a: the end of a long host is kept");
    CHECK(peek::address_of("https://example.com/" + std::string(5000, 'a')).full.size() < 1100, "03a: a long address is cut");
    CHECK(peek::address_of("about:blank").host.empty() && peek::address_of("about:blank").full == "about:blank", "03a: no host");

    // ---- the card's line ----
    const peek::Line marked = peek::line_of("<b>Bank</b> &amp;\nmore", "https://example.com/a", false);
    CHECK(marked.title == "<b>Bank</b> &amp; more", "03a: a title with markup is kept as plain words, on one line");
    CHECK(peek::line_of("\xE2\x80\xAEgnp.exe", "https://example.com/", false).title == "gnp.exe", "03a: no direction characters");
    CHECK(peek::line_of(std::string(2000, 't'), "https://example.com/", false).title.size() < 310, "03a: a long title is cut");
    const peek::Line waiting = peek::line_of("", "https://example.com/a", true);
    CHECK(waiting.waiting && waiting.title.empty() && waiting.address == "example.com/a", "03a: loading until there is a title");
    const peek::Line bare = peek::line_of("  ", "http://example.com/a", false);
    CHECK(!bare.waiting && bare.host_as_title && bare.title == "example.com" && bare.address.empty() && bare.not_secure,
          "03a: without a title the host takes its place and the second line is empty");

    // ---- the keyboard's way round ----
    CHECK(peek::tab_key(0xff09, 0) && peek::tab_key(0xfe20, 1u << 0), "03a: Tab and Shift+Tab move on to the next control");
    CHECK(!peek::tab_key(0xff09, 1u << 2) && !peek::tab_key(0xff09, 1u << 3) && !peek::tab_key(0xff0d, 0),
          "03a: Ctrl+Tab, Alt+Tab and Enter are not that key");

    // ---- size ----
    CHECK(peek::side_margin(600) == 16 && peek::side_margin(699) == 16, "03a: narrow areas get 16");
    CHECK(peek::side_margin(700) == 32 && peek::side_margin(1184) == 32, "03a: usual areas get 32");
    CHECK(1600 - 2 * peek::side_margin(1600) == 1120, "03a: the card stops growing at 1120");
    return 0;
}
