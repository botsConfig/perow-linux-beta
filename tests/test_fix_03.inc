// Tests of fix 03 of 2.9.0. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/find_list.hpp"
#include "../src/https_only.hpp"
#include "../src/passkey_texts.hpp"
#include "../src/ui_i18n.hpp"
#include "../src/ui_life.hpp"

static int run_fix_03_tests() {
    // The name of a page without a title: the file name of the address, else the host.
    using horeyeus::ui_life::shown_title;
    CHECK(shown_title("Real title", "https://example.com/a.png") == "Real title", "fix 03 a title stays");
    CHECK(shown_title("", "https://example.com/docs/My%20caf%C3%A9.pdf?page=/2#/3") == "My caf\xC3\xA9.pdf", "fix 03 file name");
    CHECK(shown_title("New Tab", "file:///home/u/notes.txt") == "notes.txt", "fix 03 the stored \"New Tab\" is no title");
    CHECK(shown_title("", "https://www.example.com/") == "example.com", "fix 03 host");
    CHECK(shown_title("", "https://user:secret@example.com") == "example.com", "fix 03 host without the password");
    CHECK(shown_title("", "https://example.com/dir/") == "example.com", "fix 03 a folder gives the host");
    CHECK(shown_title("", "perow://home/", "Neu") == "Neu", "fix 03 start page");
    CHECK(shown_title("", "about:blank", "Neu") == "Neu", "fix 03 empty tab");
    CHECK(shown_title("New Tab", "", "Neu") == "Neu", "fix 03 no address");
    CHECK(shown_title("", "https://e.org/a%0Ab%1Bc%E2%80%AEd%D8%9Ce") == "abcde", "fix 03 no control or direction characters");
    std::string long_path = "https://e.org/", sixty;
    for (int i = 0; i < 100; ++i) long_path += "%C3%A9";
    for (int i = 0; i < 59; ++i) sixty += "\xC3\xA9";
    CHECK(shown_title("", long_path) == sixty + "\xE2\x80\xA6", "fix 03 at most 60 characters, cut at a character");

    // The notice after "Continue" without HTTPS.
    CHECK(horeyeus::https_only::unprotected_notice("a.example", false) == "a.example opens without protection until you close PEROW",
          "fix 03 announce, normal tab");
    CHECK(horeyeus::https_only::unprotected_notice("a.example", true) == "a.example opens without protection until you close this tab",
          "fix 03 announce, isolated or Tor tab");

    // Find: one text for a pattern that is not complete, never the engine's own message.
    const std::string bad = horeyeus::find_list::parse("{\"error\":\"Invalid regular expression: missing )\"}").error;
    CHECK(bad == "This pattern is not complete. Check brackets and the sign \\.", "fix 03 find list error");
    CHECK(horeyeus::find_list::parse("{\"error\":\"SyntaxError: something else\"}").error == bad, "fix 03 find list, any engine message");

    // The passkey prompt: whole sentences are looked up (as plain() does), the site's data is only ever a value.
    namespace pk = horeyeus::passkeys;
    horeyeus::ui_i18n::detail::Table table;
    horeyeus::ui_i18n::detail::add_pairs(table,
        "\"Site (passkey is bound to): <1/>\":\"Seite: <1/>\",\"Requested by: <1/>\":\"Angefragt von: <1/>\","
        "\"Account (named by the page): <1/>\":\"Konto: <1/>\",\"(unnamed account)\":\"(ohne Namen)\","
        "\"<1/> opens without protection until you close PEROW\":\"<1/> ohne Schutz\","
        "\"Wrong PIN. <1/> attempt(s) left.\":\"Falsche PIN. Noch <1/>.\",\"SIGN IN\":\"ANMELDEN\","
        "\"Set a passkey PIN (at least 6 characters). It protects every PEROW passkey and is asked each time a passkey is used. "
        "A long PIN matters: anyone who copies your passkey file can try to guess it.\":\"PIN festlegen\"", 0, true);
    const pk::SayFn say = [&table](const std::string& text) { return horeyeus::ui_i18n::detail::line_in(table, text); };
    pk::PromptRequest create;
    create.kind = pk::CeremonyKind::Create;
    create.rp_id = "example.com";
    create.origin = "https://example.com";
    create.user_name = "x opens without protection until you close PEROW";
    create.setup_pin = true;
    pk::PromptTexts t = pk::prompt_texts(create, say);
    CHECK(t.site == "Seite: example.com" && t.requested_by == "Angefragt von: https://example.com", "fix 03 passkey trusted lines");
    CHECK(t.account_claim == "Konto: x opens without protection until you close PEROW", "fix 03 passkey site data stays a value");
    CHECK(t.pin_intro == "PIN festlegen", "fix 03 passkey PIN sentence");
    create.user_name.clear();
    CHECK(pk::prompt_texts(create, say).account_claim == "Konto: (ohne Namen)", "fix 03 passkey account without a name");
    pk::PromptRequest sign_in;
    sign_in.kind = pk::CeremonyKind::Get;
    sign_in.accounts = {"anna", "(unnamed account)"};
    sign_in.error = "Wrong PIN. 3 attempt(s) left.";
    t = pk::prompt_texts(sign_in, say);
    CHECK(t.error == "Falsche PIN. Noch 3." && t.ok == "ANMELDEN", "fix 03 passkey error and button");
    CHECK(t.choices.size() == 2 && t.choices[0] == "anna" && t.choices[1] == "(ohne Namen)", "fix 03 passkey chooser");
    return 0;
}
