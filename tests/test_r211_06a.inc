// Tests of item r211_06a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/keybinds.hpp"
#include "../src/shortcut_groups.hpp"
#include "../src/sign_in_api.hpp"
#ifdef __linux__
#include "../src/gtk_sign_in_api.hpp"
#endif

static int run_r211_06a_tests() {
    namespace si = horeyeus::sign_in;
    namespace kb = horeyeus::keybinds;

    // A page where everything allows the list to come by itself.
    const auto state = [](const char* word) {
        si::State s;
        s.word = word;
        s.may_ask = s.https = s.vault = s.unlocked = true;
        s.logins = 2;
        return s;
    };
    const auto is = [](const si::State& s, si::Show want) { return si::decide(s) == want; };

    CHECK(is(state("field"), si::Show::List), "r211-06a: a field with saved logins opens the list");
    CHECK(is(state("seen"), si::Show::Dot), "r211-06a: a visible field only sets the dot");
    CHECK(is(state(""), si::Show::List), "r211-06a: button and key open the list");

    si::State s = state("field");
    s.unlocked = false, s.logins = 0;
    CHECK(is(s, si::Show::Unlock), "r211-06a: locked, the list asks for the password");
    s.unlock_offered = true;
    CHECK(is(s, si::Show::Dot), "r211-06a: locked, by itself once per start");
    s.word = "";
    CHECK(is(s, si::Show::Unlock), "r211-06a: the button still asks for the password");
    s = state("field");
    s.unlock_offered = true;
    CHECK(is(s, si::Show::List), "r211-06a: the once per start counts for the locked list only");

    s = state("field");
    s.logins = 0;
    CHECK(is(s, si::Show::Nothing), "r211-06a: unlocked without a login, no list and no dot");
    s.word = "seen";
    CHECK(is(s, si::Show::Nothing), "r211-06a: unlocked without a login, no dot after loading");
    s.word = "";
    CHECK(is(s, si::Show::List), "r211-06a: the button says that there is no login");

    s = state("field");
    s.shown_here = true;
    CHECK(is(s, si::Show::Dot), "r211-06a: shown once on this page, only the dot");
    s.word = "";
    CHECK(is(s, si::Show::List), "r211-06a: the button opens it again");

    s = state("field");
    s.may_ask = false;  // isolated and Tor tabs, sites never to ask about
    CHECK(is(s, si::Show::Dot), "r211-06a: an isolated or Tor tab opens nothing by itself");
    s.word = "";
    CHECK(is(s, si::Show::List), "r211-06a: the button works in an isolated or Tor tab");

    s = state("field");
    s.https = false;
    CHECK(is(s, si::Show::Nothing), "r211-06a: http opens nothing and has no dot");
    s.word = "";
    CHECK(is(s, si::Show::List), "r211-06a: the button works on http");

    s = state("field");
    s.full_screen = true;
    CHECK(is(s, si::Show::Dot), "r211-06a: full screen opens nothing by itself");

    s = state("field");
    s.vault = s.unlocked = false, s.logins = 0;
    CHECK(is(s, si::Show::Nothing), "r211-06a: no passwords set up, nothing by itself");
    s.word = "";
    CHECK(is(s, si::Show::SetUp), "r211-06a: no passwords set up, the button offers to set up");

    for (const char* word : {"fill", "Field", "field ", "seen:1", "unlock"}) {
        CHECK(!si::page_word(word), std::string("r211-06a: unknown word refused: ") + word);
        CHECK(is(state(word), si::Show::Nothing), std::string("r211-06a: unknown word shows nothing: ") + word);
    }
    CHECK(si::page_word("field") && si::page_word("seen") && !si::page_word(""), "r211-06a: the two words of the page");

    const auto logins = [](int n) {
        std::vector<std::pair<std::string, std::string>> out;
        for (int i = 0; i < n; ++i) out.emplace_back("id" + std::to_string(i), "user" + std::to_string(i));
        return out;
    };
    CHECK(si::rows(logins(0)).empty(), "r211-06a: no logins, no rows");
    CHECK(si::rows(logins(1)).size() == 1 && si::rows(logins(1))[0].id == "id0" && si::rows(logins(1))[0].name == "user0",
          "r211-06a: one login, one row");
    const auto seven = si::rows(logins(7));
    CHECK(seven.size() == 7 && seven[6].id == "id6" && seven[6].name == "user6", "r211-06a: seven logins keep their order");
    CHECK(seven.size() > si::kRowsShown, "r211-06a: seven logins scroll");
    const auto odd = si::rows({{"a", "<b>x</b> & y"}, {"b", std::string(300, 'n')}, {"c", ""}, {"d", "one\ntwo\xe2\x80\xae"}});
    CHECK(odd.size() == 4 && odd[0].name == "<b>x</b> & y", "r211-06a: markup in a name stays text");
    CHECK(odd.size() == 4 && odd[1].name == std::string(300, 'n'), "r211-06a: a long name is whole for the tooltip");
    CHECK(odd.size() == 4 && odd[2].name.empty(), "r211-06a: a login without a name");
    CHECK(odd.size() == 4 && odd[3].name == "one two", "r211-06a: a name is one line without direction characters");
    CHECK(si::rows({{"a", std::string(5000, 'n')}})[0].name.size() < 600, "r211-06a: a huge name is cut");
    CHECK(si::title_for("shop.example") == "Sign in on shop.example", "r211-06a: the title names the host");
    CHECK(si::nothing_for("shop.example") == "No saved password for shop.example.", "r211-06a: the sentence without a login");
    CHECK(si::title_for("") == "Sign in on this site", "r211-06a: a page without a host");

    const std::string script = si::watch_script();
    CHECK(script.find("messageHandlers.perowSignIn.postMessage(w)") != std::string::npos, "r211-06a: the one handler");
    CHECK(script.find("post('field')") != std::string::npos && script.find("post('seen')") != std::string::npos,
          "r211-06a: the two words are sent");
    size_t posts = 0;
    for (size_t at = script.find("post("); at != std::string::npos; at = script.find("post(", at + 1)) ++posts;
    CHECK(posts == 2 && script.find(".value") == std::string::npos, "r211-06a: nothing else is sent and no value is read");
    CHECK(script.find("e.isTrusted&&") != std::string::npos, "r211-06a: made up events are not believed");

    // Ctrl+Alt+K: the action, its group, and no other action holds the key in any preset.
#if defined(__linux__)
    const kb::Action* action = kb::find_action("sign_in");
    CHECK(action && action->defaults == std::vector<std::string>{"ctrl+alt+k"}, "r211-06a: sign_in has Ctrl+Alt+K");
    for (const std::string& preset : kb::preset_names()) {
        kb::Keymap keys;
        kb::apply_preset(keys, preset);
        std::vector<std::string> holders;
        for (const kb::Action& a : kb::actions()) {
            const auto combos = keys.combos(a.id);
            if (std::find(combos.begin(), combos.end(), "ctrl+alt+k") != combos.end()) holders.push_back(a.id);
        }
        CHECK(holders == std::vector<std::string>{"sign_in"}, "r211-06a: Ctrl+Alt+K is free in the preset " + preset);
    }
    CHECK(std::string(horeyeus::shortcut_groups::group_of("sign_in")) == "On the page", "r211-06a: sign_in stands in a group");
#endif
    return 0;
}
