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
    // The answer of the scan for one form: password fields and, unless `user` is null, the user field before them.
    const auto form = [](const sl::Fields& passwords, const std::pair<std::string, std::string>* user = nullptr) {
        std::string p, pv;
        for (const auto& f : passwords) {
            p += (p.empty() ? "" : ",") + horeyeus::passkeys::json_quote(f.first);
            pv += (pv.empty() ? "" : ",") + horeyeus::passkeys::json_quote(f.second);
        }
        std::string out = "{\"p\":[" + p + "],\"pv\":[" + pv + "]";
        if (user)
            out += ",\"u\":" + horeyeus::passkeys::json_quote(user->first) + ",\"uv\":" + horeyeus::passkeys::json_quote(user->second);
        return out + "}";
    };
    const std::pair<std::string, std::string> alice{"user", "alice"};
    const sl::Fields login = {alice, {"pass", "pw-one"}};
    const std::string one = "[" + form({{"pass", "pw-one"}}, &alice) + "]";
    sl::Login got;
    CHECK(sl::pick(at, login, one, got) && got.host == "example.com" && got.user == "alice" && got.password == "pw-one",
          "n1-02a: a login form gives host, user and password");
    CHECK(sl::pick("https://example.com/?q=" + std::string(5000, 'x'), {{"pass", "pw-one"}}, "[" + form({{"pass", "pw-one"}}) + "]",
                   got) && got.host == "example.com" && got.user.empty(),
          "n1-02a: a very long address and a form without a user name");
    const std::pair<std::string, std::string> mail{"mail", "a@x.org"}, empty_user{"user", ""};
    const std::string two_forms = "[" + form({{"pass", ""}}, &empty_user) + "," +
                                  form({{"pass", "pw-new"}, {"again", "pw-new"}}, &mail) + "]";
    CHECK(sl::pick(at, {{"name", "A"}, mail, {"pass", "pw-new"}, {"again", "pw-new"}}, two_forms, got) && got.user == "a@x.org" &&
              got.password == "pw-new",
          "n1-02a: sign-up form among two forms of the page");
    const std::pair<std::string, std::string> bob{"user", "bob"};
    const auto change = [&](const std::string& a, const std::string& b, const std::string& c) {
        sl::Login out;
        const bool ok = sl::pick(at, {bob, {"old", a}, {"new", b}, {"rep", c}}, "[" + form({{"old", a}, {"new", b}, {"rep", c}}, &bob) + "]",
                                 out);
        return ok && out.user == "bob" ? out.password : std::string();
    };
    CHECK(change("pw-old", "pw-new", "pw-new") == "pw-new", "n1-02a: change of password takes the value that occurs twice");
    CHECK(change("a1", "b2", "c3").empty(), "n1-02a: three different values are not offered");
    const sl::Fields four = {{"a", "x1"}, {"b", "x1"}, {"c", "x1"}, {"d", "x1"}};
    CHECK(!sl::pick(at, four, "[" + form(four) + "]", got), "n1-02a: four password fields are not offered");
    const std::pair<std::string, std::string> carol{"", "carol"};
    CHECK(sl::pick(at, {carol, {"", "pw-bare"}}, "[" + form({{"", "pw-bare"}}, &carol) + "]", got) && got.user == "carol" &&
              got.password == "pw-bare",
          "n1-02a: fields without names are told apart by their order");
    CHECK(!sl::pick(at, {{"q", "shoes"}}, one, got), "n1-02a: another form of the page is not a sign-in");
    CHECK(!sl::pick(at, {{"otp", "123456"}}, "[]", got), "n1-02a: a one-time code only is not offered");

    // ---- only what is really in the main frame ----
    got = sl::Login{};
    CHECK(!sl::pick(at, {alice, {"pass", "pw-frame"}}, one, got), "n1-02a: same names with another password give no offer");
    CHECK(!sl::pick(at, {{"user", "mallory"}, {"pass", "pw-one"}}, one, got), "n1-02a: nor with another user name");
    CHECK(!sl::pick(at, login, "[" + form({{"pass", ""}}, &alice) + "]", got) &&
              !sl::pick(at, login, "[" + form({{"pass", "pw-one "}}, &alice) + "]", got),
          "n1-02a: a field the page changed after the send gives no offer");
    CHECK(!sl::pick(at, login, "", got) && !sl::pick(at, login, "[]", got) &&
              !sl::pick(at, login, "[{\"u\":\"user\",\"p\":[\"pass\"]}]", got) &&
              !sl::pick(at, login, "[{\"u\":\"user\",\"p\":[\"pass\"],\"pv\":[\"pw-one\"]}]", got),
          "n1-02a: no scan, an empty one or one without values gives no offer");
    CHECK(got.password.empty() && got.host.empty(), "n1-02a: nothing is filled in without an offer");
    for (const char* bad : {"nonsense", "{\"p\":[\"pass\"]}", "[{\"p\":\"pass\",\"pv\":\"pw-one\"}]", "[{\"p\":[1],\"pv\":[1]}]",
                            "[{\"p\":[],\"pv\":[]}]", "[{\"p\":[\"pass\"],\"pv\":[]}]", "[1,null]"})
        CHECK(!sl::pick(at, login, bad, got), std::string("n1-02a: wrong scan answer: ") + bad);

    // ---- limits ----
    const auto sized = [&](size_t user_bytes, size_t password_bytes, size_t scanned_bytes) {
        const std::pair<std::string, std::string> u{"user", std::string(user_bytes, 'u')};
        sl::Login out;
        return sl::pick(at, {u, {"pass", std::string(password_bytes, 'p')}},
                        "[" + form({{"pass", std::string(scanned_bytes, 'p')}}, &u) + "]", out);
    };
    CHECK(!sized(1, 0, 0), "n1-02a: an empty password is not offered");
    CHECK(sized(256, 1024, 1024), "n1-02a: the longest user name and password");
    CHECK(!sized(257, 1, 1) && !sized(1, 1025, 1025) && !sized(1, 2000, 1025), "n1-02a: longer or cut ones are not offered");
    const std::string script = sl::scan_script();
    CHECK(has(script, "password") && has(script, "one-time-code") && has(script, "pv") && has(script, "uv") &&
              has(script, "slice(0,1025)"),
          "n1-02a: the scan gives cut values to compare with");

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
