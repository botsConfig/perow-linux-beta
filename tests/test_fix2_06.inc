// Tests of fix fix2_06 (the questions of pages: page_question.hpp). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/page_question.hpp"

static int run_fix2_06_tests() {
    namespace pq = horeyeus::page_question;
    using pq::Focus;
    using pq::Key;
    using pq::Kind;

    // Who asks: PEROW for its own pages, else the host of the committed address, never a user name.
    CHECK(pq::title("perow://ai/") == "PEROW asks", "fix2-06: the title names who asks");
    CHECK(pq::title("https://www.Example.org/a?b#c") == "www.example.org says", "fix2-06: the title names who asks");
    CHECK(pq::title("https://bank.example:443@evil.test:8443/login") == "evil.test says", "fix2-06: the title names who asks");
    CHECK(pq::title("https://[::1]:8000/") == "[::1] says", "fix2-06: the title names who asks");
    CHECK(pq::title("about:blank") == "This page says", "fix2-06: the title names who asks");
    CHECK(pq::title("file:///home/x/page.html") == "This page says", "fix2-06: the title names who asks");
    CHECK(pq::title("data:text/html,https://bank.example/") == "This page says", "fix2-06: the title names who asks");
    CHECK(pq::title("blob:https://bank.example/1-2") == "This page says", "fix2-06: the title names who asks");
    CHECK(pq::title("") == "This page says", "fix2-06: the title names who asks");
    CHECK(pq::title("https://example.org/perow://") == "example.org says", "fix2-06: the title names who asks");
    const std::string long_host = pq::host_of("https://" + std::string(400, 'a') + ".bank.example/");
    CHECK(long_host.size() == pq::kMaxHost + 3 && long_host.compare(long_host.size() - 13, 13, ".bank.example") == 0, "fix2-06: the title names who asks");
    CHECK(pq::host_of("https://a\xE2\x80\xAE" "b.example/") == "ab.example", "fix2-06: the title names who asks");

    // The message: plain text without control and direction characters; line breaks stay; at most 2000 characters.
    CHECK(pq::message(Kind::Alert, "a\r\nb\rc\nd\te") == "a\nb\nc\nd e", "fix2-06: the message is cleaned and cut");
    CHECK(pq::message(Kind::Confirm, std::string("x\x01\x1b\x7fy\xC2\x85z\0w", 10)) == "xyzw", "fix2-06: the message is cleaned and cut");
    CHECK(pq::message(Kind::Alert, "1\xE2\x80\xAE" "2\xE2\x81\xA6" "3\xE2\x80\x8F" "4\xD8\x9C" "5") == "12345", "fix2-06: the message is cleaned and cut");
    CHECK(pq::message(Kind::Alert, "a\xff\xc3(b\xed\xa0\x80" "c") == "a(bc", "fix2-06: the message is cleaned and cut");
    CHECK(pq::message(Kind::Alert, "<b>&amp;</b>") == "<b>&amp;</b>", "fix2-06: the message is cleaned and cut");
    CHECK(pq::message(Kind::Alert, std::string(2000, 'a')) == std::string(2000, 'a'), "fix2-06: the message is cleaned and cut");
    CHECK(pq::message(Kind::Alert, std::string(2001, 'a')) == std::string(1999, 'a') + "\xE2\x80\xA6", "fix2-06: the message is cleaned and cut");
    std::string wide, cut;
    for (int i = 0; i < 2500; ++i) wide += "\xC3\xA9";
    for (int i = 0; i < 1999; ++i) cut += "\xC3\xA9";
    CHECK(pq::message(Kind::Prompt, wide) == cut + "\xE2\x80\xA6", "fix2-06: the message is cleaned and cut");
    // The prompt's own text stays on one line and is cut without a mark, which would become part of the answer.
    CHECK(pq::clean("a\nb", false, false) == "a b", "fix2-06: the default text of a prompt");
    CHECK(pq::clean(std::string(2500, 'q'), false, false) == std::string(2000, 'q'), "fix2-06: the default text of a prompt");
    // "Leave this page?" never shows the page's words.
    CHECK(pq::message(Kind::BeforeUnload, "You have won!") == "Leave this page? What you typed there may be lost.", "fix2-06: leaving a page shows fixed words");

    // Buttons and answers per kind.
    CHECK(pq::other_button(Kind::Alert) == nullptr && std::string(pq::main_button(Kind::Alert)) == "OK", "fix2-06: buttons and answers per kind");
    CHECK(std::string(pq::other_button(Kind::Confirm)) == "Cancel" && std::string(pq::main_button(Kind::Confirm)) == "OK", "fix2-06: buttons and answers per kind");
    CHECK(std::string(pq::other_button(Kind::Prompt)) == "Cancel" && std::string(pq::main_button(Kind::Prompt)) == "OK", "fix2-06: buttons and answers per kind");
    CHECK(std::string(pq::other_button(Kind::BeforeUnload)) == "Stay" && std::string(pq::main_button(Kind::BeforeUnload)) == "Leave", "fix2-06: buttons and answers per kind");
    CHECK(!pq::reply(Kind::Alert, true).set_confirmed && !pq::reply(Kind::Alert, true).set_text, "fix2-06: buttons and answers per kind");
    CHECK(pq::reply(Kind::Confirm, true).set_confirmed && pq::reply(Kind::Confirm, true).confirmed, "fix2-06: buttons and answers per kind");
    CHECK(pq::reply(Kind::Confirm, false).set_confirmed && !pq::reply(Kind::Confirm, false).confirmed, "fix2-06: buttons and answers per kind");
    CHECK(pq::reply(Kind::Prompt, true).set_text && !pq::reply(Kind::Prompt, false).set_text, "fix2-06: buttons and answers per kind");
    CHECK(pq::reply(Kind::BeforeUnload, true).confirmed && !pq::reply(Kind::BeforeUnload, false).confirmed, "fix2-06: buttons and answers per kind");
    CHECK(!pq::silenced(Kind::Confirm).confirmed && !pq::silenced(Kind::Prompt).set_text, "fix2-06: buttons and answers per kind");
    CHECK(pq::silenced(Kind::BeforeUnload).set_confirmed && pq::silenced(Kind::BeforeUnload).confirmed, "fix2-06: buttons and answers per kind");

    // From the second question of one page a website's box offers to stop them, until the next page load.
    pq::Repeat r;
    CHECK(!r.ask(true).offer, "fix2-06: the tick box that stops the questions");
    CHECK(r.ask(true).offer, "fix2-06: the tick box that stops the questions");
    CHECK(r.ask(true).offer && !r.ask(true).answer_now, "fix2-06: the tick box that stops the questions");
    r.silence();
    CHECK(r.ask(true).answer_now && r.ask(true).answer_now, "fix2-06: the tick box that stops the questions");
    r.new_load();
    CHECK(!r.ask(true).answer_now && r.asked == 1, "fix2-06: the tick box that stops the questions");
    pq::Repeat own;
    own.ask(false);
    CHECK(!own.ask(false).offer, "fix2-06: the tick box that stops the questions");

    // Keys: nothing is pressed within 300 ms; Enter = the main button, Escape = Cancel; the address bar is left alone.
    constexpr unsigned kEsc = 0xff1b, kReturn = 0xff0d, kPad = 0xff8d, kSpace = 0x20, kTab = 0xff09, kBackTab = 0xfe20, kF5 = 0xffc2;
    const long long early = pq::kKeyGraceUs - 1, late = pq::kKeyGraceUs;
    for (const unsigned k : {kEsc, kReturn, kPad}) CHECK(pq::key(k, false, false, Focus::Entry, early) == Key::Swallow, "fix2-06: keys of the box");
    CHECK(pq::key(kSpace, false, false, Focus::Button, early) == Key::Swallow, "fix2-06: keys of the box");
    CHECK(pq::key(kSpace, false, false, Focus::Tick, early) == Key::Swallow, "fix2-06: keys of the box");
    CHECK(pq::key(kEsc, false, false, Focus::Button, late) == Key::Cancel, "fix2-06: keys of the box");
    CHECK(pq::key(kEsc, false, false, Focus::Page, late) == Key::Cancel, "fix2-06: keys of the box");
    CHECK(pq::key(kReturn, false, false, Focus::Entry, late) == Key::Main, "fix2-06: keys of the box");
    CHECK(pq::key(kPad, false, false, Focus::Tick, late) == Key::Main, "fix2-06: keys of the box");
    CHECK(pq::key(kReturn, false, false, Focus::Button, late) == Key::Press, "fix2-06: keys of the box");
    CHECK(pq::key(kSpace, false, false, Focus::Tick, late) == Key::ToWidget, "fix2-06: keys of the box");
    CHECK(pq::key(kSpace, false, false, Focus::Entry, early) == Key::ToWidget, "fix2-06: keys of the box");
    CHECK(pq::key(kReturn, false, false, Focus::Elsewhere, late) == Key::NotMine, "fix2-06: keys of the box");
    CHECK(pq::key(kEsc, false, false, Focus::Elsewhere, late) == Key::NotMine, "fix2-06: keys of the box");
    CHECK(pq::key('a', false, false, Focus::Entry, late) == Key::ToWidget, "fix2-06: keys of the box");
    CHECK(pq::key('t', true, false, Focus::Entry, late) == Key::NotMine, "fix2-06: keys of the box");
    CHECK(pq::key(kF5, false, false, Focus::Button, late) == Key::NotMine, "fix2-06: keys of the box");
    CHECK(pq::key(kTab, false, false, Focus::Button, late) == Key::Next, "fix2-06: keys of the box");
    CHECK(pq::key(kTab, false, true, Focus::Button, late) == Key::Previous, "fix2-06: keys of the box");
    CHECK(pq::key(kBackTab, false, true, Focus::Entry, late) == Key::Previous, "fix2-06: keys of the box");
    CHECK(pq::key(kTab, false, false, Focus::Page, late) == Key::NotMine, "fix2-06: keys of the box");
    return 0;
}
