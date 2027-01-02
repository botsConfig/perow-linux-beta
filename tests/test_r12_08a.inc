// The offer of http after a failed load (never after a TLS error), "Forget this site" and the chosen lists, and the
// counting of tabs. Included by tests/test_unit_1.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/bookmarks_bulk.hpp"
#include "../src/forget_lists.hpp"
#include "../src/https_only.hpp"

static int run_r12_08a_tests() {
    // ---- http is offered only when no connection was made at all ----
    {
        struct Row { const char* domain; int code; const char* message; bool offer; };
        const Row rows[] = {
            {"g-io-error-quark", 39, "Could not connect: Connection refused", true},
            {"g-io-error-quark", 24, "Socket I/O timed out", true},
            {"g-io-error-quark", 37, "No route to host", true},
            {"g-io-error-quark", 44, "Error receiving data: Connection reset by peer", true},
            {"WebKitNetworkError", 399, "Could not connect to host: Connection refused", true},
            {"WebKitNetworkError", 399, "Connection reset by peer", true},
            {"", 0, "Connection refused", true},
            {"g-tls-error-quark", 2, "Unacceptable TLS certificate", false},
            {"g-tls-error-quark", 1, "Error performing TLS handshake: An unexpected TLS packet was received.", false},
            {"g-tls-error-quark", 6, "Socket I/O timed out", false},
            {"g-tls-error-quark", 0, "Verbindung abgelehnt", false},
            {"g-io-error-quark", 44, "Error performing TLS handshake: Connection reset by peer", false},
            {"WebKitNetworkError", 399, "The certificate is not trusted", false},
            {"WebKitNetworkError", 399, "SSL connection timed out", false},
            {"", 0, "The TLS certificate is not valid", false},
            {"g-resolver-error-quark", 1, "Timeout was reached", false},
            {"g-io-error-quark", 28, "Name or service not known", false},
            {"g-io-error-quark", 19, "Operation was cancelled", false},
            {"g-io-error-quark", 0, "Something went wrong", false},
            {"WebKitNetworkError", 399, "Something went wrong", false},
        };
        for (const Row& r : rows) {
            const std::string what = std::string(r.domain) + " " + std::to_string(r.code) + " " + r.message;
            CHECK(horeyeus::https_only::no_secure_version(r.domain, r.code, r.message) == r.offer, "r12-08a: HTTPS-only: " + what);
            CHECK(horeyeus::http_fallback_for("https://example.org/", r.domain, r.code, false, r.message).has_value() == r.offer,
                  "r12-08a: typed address: " + what);
        }
    }

    // ---- the four lists without a site ----
    namespace fl = horeyeus::forget_lists;
    {
        const fl::Lists in{"example.com,b.test,myexample.com,sub.example.com",
                           "WWW.Example.COM:8443,a.b.example.com,example.com.au,b.test",
                           "example.com:80,Shop.Example.com.,notexample.com", "[::1],example.com"};
        for (const char* site : {"example.com", "Example.COM", "shop.example.com", "example.com:8080"}) {
            const fl::Lists out = fl::without(in, site);
            CHECK(out.cookie_keep_sites == "b.test,myexample.com", std::string("r12-08a: cookie list without ") + site);
            CHECK(out.https_only_sites == "example.com.au,b.test", std::string("r12-08a: http list without ") + site);
            CHECK(out.password_never_sites == "notexample.com", std::string("r12-08a: password list without ") + site);
            CHECK(out.selection_bar_never_sites == "[::1]", std::string("r12-08a: selection bar list without ") + site);
        }
        const fl::Lists same = fl::without(in, "");
        CHECK(same.cookie_keep_sites == in.cookie_keep_sites && same.https_only_sites == in.https_only_sites,
              "r12-08a: no site, nothing goes");
        CHECK(fl::without({"10.0.0.1,110.0.0.1", "", "", ""}, "10.0.0.1").cookie_keep_sites == "110.0.0.1",
              "r12-08a: an address is not a part of another");
    }

    // ---- in config.ini and saved_sites.txt ----
    {
        const fs::path dir = test_tmp_path("r12-08a-forget");
        fs::remove_all(dir);
        fs::create_directories(dir);
        const std::string path = (dir / "config.ini").string();
        {
            horeyeus::UserConfig first;
            first.cookie_keep_sites = "a.test,b.test";
            first.https_only_sites = "a.test,b.test";
            first.password_never_sites = "a.test,b.test";
            first.selection_bar_never_sites = "a.test,b.test";
            first.save(path);
        }
        horeyeus::UserConfig mine, other;
        mine.load(path);
        other.load(path);
        other.https_only_sites += ",www.a.test";  // added by another window after this one read the file
        other.save(path);
        horeyeus::PrivacyManager pm;
        pm.init_directories((dir / "privacy").string());
        pm.save_site_data("https://a.test/");
        pm.save_site_data("https://b.test/");
        pm.save_site_domain("a.test");
        fl::forget(mine, pm, path, "a.test");
        horeyeus::UserConfig after;
        after.load(path);
        CHECK(after.cookie_keep_sites == "b.test" && after.https_only_sites == "b.test" && after.password_never_sites == "b.test" &&
                  after.selection_bar_never_sites == "b.test",
              "r12-08a: config.ini holds the site on no list");
        CHECK(mine.cookie_keep_sites == "b.test" && mine.https_only_sites == "b.test", "r12-08a: nor does this window");
        CHECK(pm.saved_sites() == std::vector<std::string>{"b.test"}, "r12-08a: nor does saved_sites.txt");
        fs::remove_all(dir);
    }

    // ---- "1 tab" and "2 tabs" ----
    {
        using horeyeus::bookmarks_bulk::tabs_text;
        using horeyeus::ui_i18n::plain;
        CHECK(tabs_text(0) == "0 tabs" && tabs_text(1) == "1 tab" && tabs_text(2) == "2 tabs" && tabs_text(5) == "5 tabs",
              "r12-08a: one tab, many tabs");
        struct Row { const char* before; const char* after; size_t n; const char* de; const char* ru; };
        const Row rows[] = {
            {"Restored previous session (", ")", 0, "Vorherige Sitzung wiederhergestellt (0 Tabs)", "Предыдущий сеанс восстановлен (вкладок: 0)"},
            {"Restored previous session (", ")", 1, "Vorherige Sitzung wiederhergestellt (1 Tab)", "Предыдущий сеанс восстановлен (1 вкладка)"},
            {"Restored previous session (", ")", 2, "Vorherige Sitzung wiederhergestellt (2 Tabs)", "Предыдущий сеанс восстановлен (вкладок: 2)"},
            {"Restored previous session (", ")", 5, "Vorherige Sitzung wiederhergestellt (5 Tabs)", "Предыдущий сеанс восстановлен (вкладок: 5)"},
            {"Restored ", " from your session.", 1, "1 Tab aus Ihrer Sitzung wiederhergestellt.", "Из вашего сеанса восстановлена 1 вкладка."},
            {"Restored ", " from your session.", 5, "5 Tabs aus Ihrer Sitzung wiederhergestellt.", "Восстановлено вкладок из вашего сеанса: 5."},
            {"Reopened window with ", "", 1, "Fenster mit 1 Tab wieder geöffnet", "Окно открыто снова: 1 вкладка"},
            {"Reopened window with ", "", 2, "Fenster mit 2 Tabs wieder geöffnet", "Окно открыто снова, вкладок: 2"},
            {"Saved session \"Work\" (", ")", 1, "Sitzung „Work“ gespeichert (1 Tab)", "Сеанс «Work» сохранён (1 вкладка)"},
            {"Saved session \"Work\" (", ")", 5, "Sitzung „Work“ gespeichert (5 Tabs)", "Сеанс «Work» сохранён (вкладок: 5)"},
            {"Opened session \"Work\" (", ")", 1, "Sitzung „Work“ geöffnet (1 Tab)", "Сеанс «Work» открыт (1 вкладка)"},
            {"Opened session \"Work\" (", ")", 2, "Sitzung „Work“ geöffnet (2 Tabs)", "Сеанс «Work» открыт (вкладок: 2)"},
        };
        for (const Row& r : rows) {
            const std::string text = r.before + tabs_text(r.n) + r.after;
            CHECK(plain("en", text) == text, "r12-08a: English: " + text);
            CHECK(plain("de", text) == r.de, "r12-08a: German: " + text);
            CHECK(plain("ru", text) == r.ru, "r12-08a: Russian: " + text);
            for (const char* lang : {"es", "fr", "zh"}) CHECK(plain(lang, text) != text, std::string("r12-08a: ") + lang + ": " + text);
        }
    }
    return 0;
}
