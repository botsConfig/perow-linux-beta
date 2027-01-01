// Saved logins after their review (item w08): an offer needs the user's action, logins of tabs behind wait, ports are
// part of a site, the scanned page has to be the tab's, secrets are quoted in one buffer, names are shown as plain text.
#include "../src/gtk_save_login.hpp"
#include "../src/sign_in_port.hpp"
#include "test_crypto.hpp"
#include "test_shared.hpp"

static int run_w08_tests() {
    namespace hy = horeyeus;
    namespace sl = horeyeus::save_login;
    namespace ui = horeyeus::save_login_ui;
    namespace pk = horeyeus::passkeys;
    namespace fs = std::filesystem;
    const auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };

    // ---- 1. no answer without a real click or Enter, for a submit event too, and one per action ----
    const std::string scan = sl::scan_script();
    const size_t gate = scan.find("if(!recent(s.acted))return '';"), read = scan.find("querySelectorAll('input')");
    CHECK(gate != std::string::npos && read != std::string::npos && gate < read && !has(scan, "!sent&&"),
          "w08-1: nothing is read without a recent action of the user");
    CHECK(has(scan, "s.form=null;s.sent=0;s.acted=0;return JSON.stringify(one);"), "w08-1: one action, one answer");
    CHECK(has(sl::listen_script(), "if(e.isTrusted)s.acted=performance.now();"), "w08-1: only the user's own events count");

    // ---- 2. the login that waits for the unlock stays; a tab behind waits for its turn ----
    const auto login = [](const char* user) { return sl::Login{"shop.example", user, "pw-of-" + std::string(user)}; };
    const auto again = [](const sl::Login& l) { return sl::offer_for(l, {}); };
    const auto offer = [&](const char* user) { return again(login(user)); };
    {
        ui::Questions q;
        CHECK(q.sign_in(1, login("anna"), offer("anna"), true, 0) && q.asked.login.user == "anna" && q.asked_tab == 1,
              "w08-2: the tab in front is asked at once");
        CHECK(!q.sign_in(2, login("bert"), offer("bert"), false, 10) && q.asked.login.user == "anna",
              "w08-2: a tab behind does not replace the question");
        q.wait_for_unlock(20);
        CHECK(q.asked.for_unlock && q.asked_tab == 0, "w08-2: chosen for saving");
        CHECK(!q.sign_in(2, login("carl"), offer("carl"), false, 30) && !q.sign_in(1, login("dora"), offer("dora"), true, 40) &&
                  q.asked.login.user == "anna" && q.asked.login.password == "pw-of-anna" && q.asked.for_unlock,
              "w08-2: nothing replaces it, from behind or from the front");
        CHECK(!q.next(2, 50, again) && q.asked.login.user == "anna", "w08-2: coming to the front does not replace it either");
        CHECK(q.aside.size() == 2 && q.aside.at(2).login.user == "carl", "w08-2: one login per tab, the newest");
        q.tab_closed(0);
        CHECK(q.asked.login.user == "anna", "w08-2: it outlives its tab");
        q.end();
        CHECK(q.next(2, 60, again) && q.asked.login.user == "carl" && q.asked_tab == 2, "w08-2: then the tab in front gets its turn");
        const uint64_t before = q.asked.number;
        CHECK(q.next(1, 70, again) && q.asked.login.user == "dora" && q.asked_tab == 1 && q.aside.at(2).login.user == "carl" &&
                  q.asked.number > before,
              "w08-2: another tab in front: its question; the shown one waits for its tab");
        CHECK(q.next(2, 80, again) && q.asked.login.user == "carl", "w08-2: and comes back");
        q.tab_closed(2);
        CHECK(q.asked.empty() && q.asked.login.password.empty(), "w08-2: a closed tab takes its question along");
        CHECK(q.due_in(80) == 40 + ui::kLifeMs - 80, "w08-2: the parked one keeps the five minutes of its sign-in");
        q.expire(40 + ui::kLifeMs);
        CHECK(q.aside.empty() && q.due_in(40 + ui::kLifeMs) == -1, "w08-2: and is dropped after them");
        CHECK(!q.sign_in(3, login("emil"), offer("emil"), false, 0) && !q.next(3, ui::kLifeMs, again) && q.asked.empty(),
              "w08-2: too late is not asked");
        CHECK(!q.sign_in(3, login("emil"), offer("emil"), false, 0) &&
                  !q.next(3, 1, [](const sl::Login&) { return sl::Offer{}; }) && q.aside.empty(),
              "w08-2: nothing to ask any more is dropped");
        q.sign_in(1, login("anna"), offer("anna"), true, 0);
        q.sign_in(2, login("bert"), offer("bert"), false, 0);
        q.clear();
        CHECK(q.asked.empty() && q.aside.empty(), "w08-2: all gone with the window");
    }

    // ---- 3. ports ----
    CHECK(hy::Vault::normalize_host("https://shop.example:443/a") == "shop.example" &&
              hy::Vault::normalize_host("http://localhost:80/") == "localhost" && hy::Vault::normalize_host("shop.example:443") == "shop.example" &&
              hy::Vault::normalize_host("HTTPS://Shop.Example:8443/a?b") == "shop.example:8443" &&
              hy::Vault::normalize_host("shop.example:08443") == "shop.example:8443" &&
              hy::Vault::normalize_host("shop.example:80") == "shop.example:80" &&
              hy::Vault::normalize_host("https://[::1]:8443/") == "[::1]:8443",
          "w08-3: the standard port is left out, another one kept");
    CHECK(hy::Vault::bare_host("shop.example:8443") == "shop.example" && hy::Vault::bare_host("shop.example") == "shop.example" &&
              hy::Vault::bare_host("[::1]:8443") == "[::1]" && hy::Vault::bare_host("[::1]") == "[::1]",
          "w08-3: the host of a site");
    const std::string page = "https://shop.example:8443/login";
    const auto answer = [](const std::string& at) {
        return "{\"at\":" + pk::json_quote(at) + ",\"u\":\"anna\",\"p\":[\"pw-one\"]}";
    };
    sl::Login got;
    CHECK(sl::pick(page, answer("https://shop.example:8443"), got) && got.host == "shop.example:8443",
          "w08-3: a login read on another port is stored with it");
    CHECK(sl::offer_for(got, {hy::VaultEntry{"1", "shop.example", "anna", "pw-one"}}).kind == sl::Offer::Save,
          "w08-3: one saved without the port is neither known nor updated here");
    CHECK(sl::offer_for(got, {hy::VaultEntry{"1", "shop.example:8443", "anna", "pw-old"}}).kind == sl::Offer::Update,
          "w08-3: the one of this port is updated");
    CHECK(sl::offer_for(got, {}).text == "Save the password for anna on shop.example:8443?", "w08-3: the question names the port");

    // ---- 4. the scanned page has the scheme, host and port of the tab's address ----
    got = sl::Login{};
    CHECK(!sl::pick(page, answer("https://shop.example"), got) && !sl::pick(page, answer("https://shop.example:9000"), got) &&
              !sl::pick(page, answer("http://shop.example:8443"), got) && !sl::pick("http://127.0.0.1:8000/", answer("http://127.0.0.1:8001"), got) &&
              !sl::pick("http://localhost/", answer("https://localhost"), got) && !sl::pick("", answer("https://shop.example"), got) &&
              got.password.empty(),
          "w08-4: another port or scheme is another website");
    CHECK(sl::pick("https://shop.example:443/x", answer("https://shop.example"), got) && got.host == "shop.example",
          "w08-4: the standard port written out is the same website");
    const std::string fill = hy::build_vault_fill_script("shop.example:8443", "anna", "pw-one");
    CHECK(has(fill, "location.protocol!=='https:'||location.host!==h") && has(fill, ")(\"shop.example:8443\",\"anna\",\"pw-one\")"),
          "w08-4: filling compares scheme, host and port in the page");

    // ---- never for this site ----
    hy::UserConfig cfg;
    CHECK(sl::never_ask(cfg, "shop.example:8443") && !sl::may_ask(cfg, page, false, false, false) &&
              sl::may_ask(cfg, "https://shop.example/", false, false, false),
          "w08-3: never for one port leaves the others");
    CHECK(ui::offer_now(cfg, nullptr, sl::Login{"shop.example:8443", "a", "b"}).kind == sl::Offer::None,
          "w08-3: a waiting login of a site never to ask about is dropped");
    CHECK(sl::ask_again(cfg, "shop.example:8443") && sl::never_ask(cfg, "shop.example") &&
              !sl::may_ask(cfg, page, false, false, false),
          "w08-3: a listed host counts for every port");

    // ---- the vault with ports; an old one reads as before ----
    {
        const fs::path dir = hy::platform::temp_root_dir() / ("horeyeus_w08_" + std::to_string(hy::platform::current_pid()));
        std::error_code ec;
        fs::remove_all(dir, ec);
        test_crypto::PlatformCryptoBackend crypto;
        hy::Vault vault(crypto, dir / "vault.bin");
        CHECK(vault.create("a long enough master").empty() && vault.add("shop.example", "old", "pw \"q\" <\\>\n").empty() &&
                  vault.add("shop.example:8443", "new", "pw-two").empty(),
              "w08-3: entries with and without a port");
        CHECK(vault.for_host("shop.example").size() == 1 && vault.for_host("shop.example")[0].username == "old" &&
                  vault.for_host("shop.example")[0].password == "pw \"q\" <\\>\n" &&
                  vault.for_host("shop.example", true).size() == 1,
              "w08-3: the standard port gets only entries without a port");
        CHECK(vault.for_host("shop.example:8443").size() == 1 && vault.for_host("shop.example:8443")[0].username == "new",
              "w08-3: another port gets only its own by itself");
        const auto listed = vault.for_host("shop.example:8443", true);
        CHECK(listed.size() == 2 && listed[0].username == "new" && listed[1].username == "old",
              "w08-3: the list a person opens has those of the bare host too, after its own");
        CHECK(vault.for_host("shop.example:9000").empty() && vault.for_host("shop.example:9000", true).size() == 1 &&
                  vault.for_host("", true).empty(),
              "w08-3: a port with nothing of its own");
        const std::string csv = hy::export_vault_csv(vault.list());
        const auto back = hy::data_import::parse_passwords_csv(csv);
        CHECK(has(csv, "https://shop.example:8443") && back.size() == 2 && hy::Vault::normalize_host(back[1].host) == "shop.example:8443" &&
                  hy::Vault::normalize_host(back[0].host) == "shop.example",
              "w08-3: export and import keep the port");
        const std::string html = hy::build_passwords_page_html(true, true, vault.list(), hy::UserConfig(), "");
        CHECK(has(html, "shop.example:8443"), "w08-3: the passwords page shows the port");
        vault.lock();
        fs::remove_all(dir, ec);
    }

    // ---- 5. secrets are quoted into one buffer that is large enough at once ----
    const std::string worst("\x01\x02\x7f<>&\"\\\n\xE2\x80\xA8\xC3\xA9\xff\xC0", 17);
    {
        std::string out;
        out.reserve(pk::json_quoted_bound(worst.size()));
        const char* where = out.data();
        const size_t room = out.capacity();
        pk::append_json_quoted(out, worst);
        CHECK(out.data() == where && out.capacity() == room && out == pk::json_quote(worst), "w08-5: quoted without moving");
        CHECK(pk::json_quote(worst) == "\"\\u0001\\u0002\\u007f\\u003c\\u003e\\u0026\\\"\\\\\\n\\u2028\xC3\xA9\xEF\xBF\xBD\xEF\xBF\xBD\"",
              "w08-5: as it was quoted before");
    }
    const std::string secret(300, '\x01');
    const std::string joined = pk::join_secret({{"f("}, {secret, true}, {","}, {worst, true}, {")"}});
    CHECK(joined == "f(" + pk::json_quote(secret) + "," + pk::json_quote(worst) + ")", "w08-5: the joined script");
    CHECK(joined.capacity() >= pk::json_quoted_bound(secret.size()) + pk::json_quoted_bound(worst.size()),
          "w08-5: its room was taken for the longest form");
    const std::string win = fix_01_source("win_sign_in.hpp");
    CHECK(has(win, "passkeys::join_secret(") && !has(win, "json_quote(held") && has(win, "held->text.swap(script);"),
          "w08-5: the Windows fill makes no other copy");
    const std::string vault_source = fix_01_source("vault.hpp");
    CHECK(has(vault_source, "return passkeys::join_secret({") && !has(vault_source, "json_quote(password)"),
          "w08-5: nor does the fill script");

    // ---- 6. a user name in the question is plain text, as in the list ----
    const sl::Login tricky{"shop.example", "an\xE2\x80\xAEna\xE2\x80\x8B\n\tx", "pw"};
    CHECK(sl::offer_for(tricky, {}).text == "Save the password for anna x on shop.example?", "w08-6: no hidden or direction characters");
    CHECK(sl::offer_for(tricky, {}).text.find(hy::sign_in::rows({{"1", tricky.user}})[0].name) != std::string::npos,
          "w08-6: the same name as the row of the list");
    return 0;
}
