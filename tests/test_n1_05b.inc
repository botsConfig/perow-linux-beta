// Tests of item n1_05b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/filter_list.hpp"
#include "../src/gtk_highlights.hpp"

static int run_n1_05b_tests() {
    namespace gh = horeyeus::gtk_highlights;
    gh::Selection s;

    CHECK(gh::check_answer(R"({"text":"the second sentence","before":"First one. ","after":". Third."})", s).empty(),
          "n1-05b: a normal answer is taken");
    CHECK(s.text == "the second sentence" && s.before == "First one. " && s.after == ". Third.",
          "n1-05b: the selection and its surroundings are kept");

    CHECK(gh::check_answer("{\"text\":\"two\\n\\n  lines\\there\\u00a0too\",\"before\":\"a\\r\\n\",\"after\":\"  b\"}", s).empty() &&
              s.text == "two lines here too" && s.before == "a " && s.after == " b",
          "n1-05b: line breaks and runs of spaces become one space");
    CHECK(gh::check_answer(R"({"text":" word ","before":"a","after":"b"})", s).empty() && s.text == "word" && s.before == "a " &&
              s.after == " b",
          "n1-05b: spaces at the ends of the selection move to the surroundings");
    CHECK(gh::check_answer("{\"text\":\"a\\u0001b\\u007f c\"}", s).empty() && s.text == "a b c",
          "n1-05b: control characters count as spaces, as in the page's scripts");

    CHECK(gh::check_answer("", s) == gh::kSelectFirst && gh::check_answer("null", s) == gh::kSelectFirst &&
              gh::check_answer("[\"text\"]", s) == gh::kSelectFirst && gh::check_answer("{\"text\":5}", s) == gh::kSelectFirst &&
              gh::check_answer(R"({"text":""})", s) == gh::kSelectFirst && gh::check_answer(R"({"text":" \n "})", s) == gh::kSelectFirst,
          "n1-05b: no selection and broken answers ask for a selection");

    const std::string z = "\xC5\xBE";  // one character of two bytes
    std::string longest, over;
    for (int i = 0; i < 2000; ++i) longest += z;
    over = longest + z;
    CHECK(gh::check_answer("{\"text\":\"" + longest + "\"}", s).empty() && s.text == longest,
          "n1-05b: 2000 characters are allowed, counted as characters and not bytes");
    CHECK(gh::check_answer("{\"text\":\"" + over + "\"}", s) == gh::kTooLong, "n1-05b: 2001 characters are too long");
    CHECK(gh::check_answer("{\"text\":\"" + std::string(gh::kMaxAnswer, 'x') + "\"}", s) == gh::kTooLong,
          "n1-05b: a huge answer is refused unread");

    const std::string wide = std::string(40, 'a') + z + "|" + z + std::string(40, 'b');
    CHECK(gh::check_answer("{\"text\":\"t\",\"before\":\"" + wide + "\",\"after\":\"" + wide + "\"}", s).empty() &&
              gh::characters(s.before) == 32 && gh::characters(s.after) == 32 && s.before == std::string(32, 'b') &&
              s.after == std::string(32, 'a'),
          "n1-05b: the surroundings are cut to 32 characters next to the selection");
    CHECK(gh::first_characters(z + z + z, 2) == z + z && gh::last_characters(z + z + z, 2) == z + z,
          "n1-05b: cutting never splits a character");

    CHECK(gh::check_answer("{\"text\":\"a\xff b\",\"before\":\"\\udc00 x\",\"after\":\"y \\ud800\"}", s).empty() &&
              horeyeus::filter_list_detail::valid_utf8(s.text) && s.before == " x" && s.after == "y ",
          "n1-05b: only valid UTF-8 reaches the store, and a cut half character is dropped from the surroundings");

    const std::string id = gh::new_id();
    CHECK(id.size() == 16 && id.find_first_not_of("0123456789abcdef") == std::string::npos && id != gh::new_id(),
          "n1-05b: a new highlight gets an id of its own before it is stored");

    std::set<std::string> gone;
    CHECK(gh::missing_ids(R"(["a1","b2",7])", gone) && gone.size() == 2 && gone.count("a1") && gone.count("b2"),
          "n1-05b: the list of highlights not on the page is read");
    CHECK(!gh::missing_ids("undefined", gone) && !gh::missing_ids(R"({"a":1})", gone), "n1-05b: anything else is no list");

    CHECK(gh::refusal(false, true).empty(), "n1-05b: a website in a normal tab may be highlighted");
    CHECK(gh::refusal(true, true) == "Highlights are not kept in isolated or Tor tabs." &&
              gh::refusal(true, false) == gh::kPrivateTab,
          "n1-05b: an isolated or Tor tab is refused with its own words");
    CHECK(!gh::refusal(false, false).empty() && gh::refusal(false, false) != gh::kPrivateTab,
          "n1-05b: built-in pages and files are not offered highlights");
    return 0;
}
