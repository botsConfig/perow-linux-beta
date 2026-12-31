// Tests of item n1_02a. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/save_login_api.hpp"
#include "../src/changed_settings.hpp"
#include "../src/shortcut_groups.hpp"

static int run_n1_02a_tests() {
    namespace sl = horeyeus::save_login;
    using horeyeus::UserConfig;
    using horeyeus::VaultEntry;
    const auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };

    // ---- which field is the password ----
    const std::string at = "https://Example.com/login?next=/a";
    sl::Login got;
    CHECK(sl::pick(at, {{"user", "alice"}, {"pass", "pw-one"}}, "[{\"u\":\"user\",\"p\":[\"pass\"]}]", got) &&
              got.host == "example.com" && got.user == "alice" && got.password == "pw-one",
          "n1-02a: a login form gives host, user and password");
    CHECK(sl::pick("https://example.com/?q=" + std::string(5000, 'x'), {{"pass", "pw-one"}}, "[{\"p\":[\"pass\"]}]", got) &&
              got.host == "example.com" && got.user.empty(),
          "n1-02a: a very long address and a form without a user name");
    const std::string two_forms = "[{\"u\":\"user\",\"p\":[\"pass\"]},{\"u\":\"mail\",\"p\":[\"pass\",\"again\"]}]";
    CHECK(sl::pick(at, {{"name", "A"}, {"mail", "a@x.org"}, {"pass", "pw-new"}, {"again", "pw-new"}}, two_forms, got) &&
              got.user == "a@x.org" && got.password == "pw-new",
          "n1-02a: sign-up form among two forms of the page");
    const std::string change = "[{\"u\":\"user\",\"p\":[\"old\",\"new\",\"rep\"]}]";
    CHECK(sl::pick(at, {{"user", "bob"}, {"old", "pw-old"}, {"new", "pw-new"}, {"rep", "pw-new"}}, change, got) &&
              got.user == "bob" && got.password == "pw-new",
          "n1-02a: change of password takes the value that occurs twice");
    CHECK(!sl::pick(at, {{"user", "bob"}, {"old", "a1"}, {"new", "b2"}, {"rep", "c3"}}, change, got),
          "n1-02a: three different values are not offered");
    CHECK(!sl::pick(at, {{"a", "x1"}, {"b", "x1"}, {"c", "x1"}, {"d", "x1"}}, "[{\"p\":[\"a\",\"b\",\"c\",\"d\"]}]", got),
          "n1-02a: four password fields are not offered");
    CHECK(sl::pick(at, {{"", "carol"}, {"", "pw-bare"}}, "[{\"u\":\"\",\"p\":[\"\"]}]", got) && got.user == "carol" &&
              got.password == "pw-bare",
          "n1-02a: fields without names are told apart by their order");
    CHECK(!sl::pick(at, {{"q", "shoes"}}, "[{\"u\":\"user\",\"p\":[\"pass\"]}]", got), "n1-02a: another form of the page is not a sign-in");
    CHECK(!sl::pick(at, {{"otp", "123456"}}, "[]", got), "n1-02a: a one-time code only is not offered");
    const sl::Fields login = {{"user", "alice"}, {"pass", "pw-one"}};
    for (const char* bad : {"", "nonsense", "{\"p\":[\"pass\"]}", "[{\"p\":\"pass\"}]", "[{\"p\":[1]}]", "[{\"p\":[]}]", "[1,null]"})
        CHECK(!sl::pick(at, login, bad, got), std::string("n1-02a: wrong scan answer: ") + bad);
    const std::string one = "[{\"u\":\"user\",\"p\":[\"pass\"]}]";
    CHECK(!sl::pick(at, {{"user", "alice"}, {"pass", ""}}, one, got), "n1-02a: an empty password is not offered");
    CHECK(sl::pick(at, {{"user", std::string(256, 'u')}, {"pass", std::string(1024, 'p')}}, one, got),
          "n1-02a: the longest user name and password");
    CHECK(!sl::pick(at, {{"user", std::string(257, 'u')}, {"pass", "p"}}, one, got) &&
              !sl::pick(at, {{"user", "u"}, {"pass", std::string(1025, 'p')}}, one, got),
          "n1-02a: longer ones are not offered");
    const std::string script = sl::scan_script();
    CHECK(has(script, "password") && has(script, "one-time-code") && !has(script, ".value"),
          "n1-02a: the scan reads names, never a value");

    // ---- what to ask ----
    const sl::Login l{"example.com", "alice", "pw-one"};
    auto offer = sl::offer_for(l, {});
    CHECK(offer.kind == sl::Offer::Save && offer.text == "Save the password for alice on example.com?", "n1-02a: save");
    offer = sl::offer_for(l, {VaultEntry{"id1", "example.com", "alice", "pw-old"}});
    CHECK(offer.kind == sl::Offer::Update && offer.entry_id == "id1" &&
              offer.text == "Update the password for alice on example.com?",
          "n1-02a: update");
    CHECK(sl::offer_for(l, {VaultEntry{"id1", "example.com", "alice", "pw-one"}}).kind == sl::Offer::None, "n1-02a: already saved");
    CHECK(sl::offer_for(l, {VaultEntry{"id1", "example.com", "bob", "pw-one"}}).kind == sl::Offer::Save, "n1-02a: another user");
    const sl::Login bare{"example.com", "", "pw-one"};
    CHECK(sl::offer_for(bare, {}).text == "Save the password on example.com?", "n1-02a: no user name in the question");
    CHECK(sl::offer_for(bare, {VaultEntry{"id1", "example.com", "bob", "pw-one"}}).kind == sl::Offer::None,
          "n1-02a: a stored password without a user name is not asked about");
    CHECK(!has(sl::offer_for({"example.com", "a\nb", "pw-one"}, {}).text, "\n"), "n1-02a: a user name cannot add a line");

    // ---- where it is asked ----
    UserConfig cfg;
    const auto may = [&](const std::string& uri) { return sl::may_ask(cfg, uri, false, false, false); };
    CHECK(may(at) && may("http://127.0.0.1:8000/login.html") && may("http://localhost/x"), "n1-02a: https and this computer");
    CHECK(!may("http://example.com/") && !may("perow://passwords/") && !may("goudp://room") && !may("file:///a.html") &&
              !may("http://localhost.example.com/") && !may(""),
          "n1-02a: nowhere else");
    CHECK(!sl::may_ask(cfg, at, true, false, false) && !sl::may_ask(cfg, at, false, true, false) &&
              !sl::may_ask(cfg, at, false, false, true),
          "n1-02a: never in isolated, Tor or goudp tabs");
    cfg.password_manager_enabled = false;
    CHECK(!may(at), "n1-02a: not with the password manager off");
    cfg.password_manager_enabled = true;

    // ---- never for this site ----
    CHECK(sl::never_ask(cfg, "example.com") && !sl::never_ask(cfg, "Example.com") && !may(at) && may("https://other.org/"),
          "n1-02a: a never site is not asked about");
    CHECK(!sl::never_ask(cfg, "") && !sl::never_ask(cfg, "a,b") && !sl::never_ask(cfg, "<x>"), "n1-02a: only a host is stored");
    CHECK(sl::never_ask(cfg, "127.0.0.1") && cfg.password_never_sites == "example.com,127.0.0.1", "n1-02a: the stored list");
    CHECK(sl::ask_again(cfg, "example.com") && !sl::ask_again(cfg, "example.com") && may(at) &&
              cfg.password_never_sites == "127.0.0.1",
          "n1-02a: ask again");
    for (int i = 0; i < 499; ++i) sl::never_ask(cfg, "h" + std::to_string(i) + ".org");
    CHECK(!sl::never_ask(cfg, "one-more.org"), "n1-02a: at most 500 never sites");
    UserConfig loaded;
    loaded.import_config_text("password_never_sites=A.com,<b>,a.com,localhost\n");
    CHECK(loaded.password_never_sites == "a.com,localhost" && has(loaded.export_config_text(), "password_never_sites=a.com,localhost\n"),
          "n1-02a: the list is read and written");

    // ---- passwords page ----
    UserConfig page_cfg;
    CHECK(!has(horeyeus::build_passwords_page_html(true, false, {}, page_cfg, ""), "does not ask about"),
          "n1-02a: no card while the list is empty");
    page_cfg.password_never_sites = "a.com,\"><img>";
    const std::string page = horeyeus::build_passwords_page_html(true, false, {}, page_cfg, "");
    CHECK(has(page, "Sites PEROW does not ask about") && has(page, "data-host=\"a.com\"") && has(page, "password-ask-again:") &&
              has(page, "Ask again") && !has(page, "<img>"),
          "n1-02a: the never sites, only hosts, on the page");
    CHECK(has(page, "never send a form"), "n1-02a: the known limit is stated");
    CHECK(horeyeus::changed_settings::not_listed().count("password_never_sites") == 1, "n1-02a: not a row among changed settings");
    const horeyeus::keybinds::Action* save = nullptr;
    for (const auto& a : horeyeus::keybinds::actions())
        if (std::string(a.id) == "save_password") save = &a;
    CHECK(save && save->defaults.empty() && std::string(horeyeus::shortcut_groups::group_of("save_password")) == "On the page",
          "n1-02a: the action is listed without keys");
    CHECK(horeyeus::page_messages::find("password-ask-again:") != nullptr, "n1-02a: the message is on the list");
    return 0;
}
