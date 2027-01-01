// Tests of fix 12 of 2.9.0: a server without TLS is no offline computer, the save-password bar and the toast's button
// can be reached by keyboard, no reload note for the cookie switch. Included by tests/test_suite.cpp after CHECK.
#include "../src/capture_state.hpp"
#include "../src/retry_page.hpp"
#include "test_shared.hpp"

static std::string fix_12_say_de(const std::string& text) { return horeyeus::ui_i18n::plain("de", text); }

static int run_fix_12_tests() {
    namespace hy = horeyeus;
    namespace rp = horeyeus::retry_page;
    namespace cs = horeyeus::capture_state;
    using Net = hy::NetState;
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    hy::UserConfig cfg;

    // ---- causes by GError domain and code ----
    const std::string plain_http = "Error performing TLS handshake: An unexpected TLS packet was received.";
    const std::string german = "Fehler beim TLS-Handshake: Ein unerwartetes TLS-Paket wurde empfangen.";
    const auto cause = [](int code, const std::string& message) {
        return hy::classify_load_error(hy::load_error_reason("g-tls-error-quark", code, message)).cause;
    };
    CHECK(cause(1, plain_http) == "handshake" && cause(1, german) == "handshake", "fix 12: what a plain http server gives (code 1)");
    CHECK(cause(3, "Peer failed to perform TLS handshake: The TLS connection was non-properly terminated.") == "handshake" &&
              cause(4, "x") == "handshake" && cause(6, "TLS connection closed unexpectedly") == "handshake" && cause(7, "x") == "handshake",
          "fix 12: not a TLS server, handshake, closed early");
    CHECK(cause(1, "Peer sent fatal TLS alert: Handshake failed") == "handshake", "fix 12: an alert about something else");
    // A certificate alert in each language of the browser, next to a handshake that fails without the word.
    for (const auto& [lang, message] : {std::pair<const char*, const char*>{"en", "Peer sent fatal TLS alert: Certificate is required"},
                                        {"de", "Fehler: Zertifikat abgelaufen"},
                                        {"fr", "Erreur : le certificat a expir\xC3\xA9"},
                                        {"es", "Error: el certificado ha caducado"},
                                        {"ru", "\xD0\xA1\xD0\xB5\xD1\x80\xD1\x82\xD0\xB8\xD1\x84\xD0\xB8\xD0\xBA\xD0\xB0\xD1\x82 \xD0\xBE\xD1\x82\xD0\xBE\xD0\xB7\xD0\xB2\xD0\xB0\xD0\xBD"},
                                        {"ru", "\xD0\x9D\xD0\xB5\xD0\xB2\xD0\xB5\xD1\x80\xD0\xBD\xD1\x8B\xD0\xB9 \xD1\x81\xD0\xB5\xD1\x80\xD1\x82\xD0\xB8\xD1\x84\xD0\xB8\xD0\xBA\xD0\xB0\xD1\x82"},
                                        {"zh", "\xE8\xAF\x81\xE4\xB9\xA6\xE6\x97\xA0\xE6\x95\x88"}})
        CHECK(cause(1, message) == "certificate" && cause(3, message) == "handshake",
              std::string("fix 12: a TLS alert about a certificate stays a certificate problem, ") + lang);
    CHECK(cause(3, "x") == "handshake" && cause(2, "Unacceptable TLS certificate") == "certificate" &&
              cause(2, "Nicht akzeptables TLS-Zertifikat") == "certificate" && cause(5, "Unannehmbar") == "certificate" &&
              cause(0, "Unannehmbar") == "certificate" && cause(8, "Unannehmbar") == "certificate",
          "fix 12: a real certificate problem stays one");
    const std::string handshake = hy::load_error_reason("G-TLS-Error-Quark", 1, plain_http);
    CHECK(has(handshake, "(" + plain_http + ")") && handshake.rfind(hy::kHandshakeReason, 0) == 0, "fix 12: the engine's message stays");
    CHECK(hy::classify_load_error(handshake).cause == "handshake" &&
              hy::classify_load_error("Something else: Secure connection failed").cause == "other",
          "fix 12: only the words in front count");

    // ---- hosts that are this computer ----
    for (const char* u : {"http://localhost/", "https://LocalHost:8443/x", "http://localhost./", "http://app.localhost:3000/",
                          "http://127.0.0.1:8765/ok.html", "https://127.8.9.10/", "http://[::1]/", "http://[::1]:80/x", "http://me:pw@127.0.0.1/"})
        CHECK(rp::this_computer(u), std::string("fix 12: this computer: ") + u);
    CHECK(rp::this_computer("http://127.0.0.1/") && !rp::this_computer("http://127.0.0.1.example.com/") &&
              !rp::this_computer("http://localhost.example.com/") && !rp::this_computer("http://mylocalhost/") &&
              !rp::this_computer("http://localhost.localdomain/") && !rp::this_computer("http://128.0.0.1/") &&
              !rp::this_computer("http://127.0.0.256/") && !rp::this_computer("http://127.0.0/") &&
              !rp::this_computer("http://[::2]/") && !rp::this_computer("http://127.0.0.1@example.com/") &&
              !rp::this_computer("http://example.com/localhost") && !rp::this_computer("file:///localhost"),
          "fix 12: look-alikes are not this computer");
    CHECK(rp::network_matters("refused", "http://a.example/") && !rp::network_matters("refused", "http://localhost:1/") &&
              !rp::network_matters("certificate", "http://a.example/") && !rp::network_matters("handshake", "http://a.example/"),
          "fix 12: when being offline can be the story");

    // ---- the page ----
    const std::string local = "https://127.0.0.1:8765/ok.html";
    for (const std::string& url : {std::string("https://a.example/"), local}) {
        const std::string page = hy::build_load_error_page_html(cfg, url, handshake);
        CHECK(has(page, "data-cause=\"handshake\">") && has(page, "<h1>The secure connection failed</h1>") &&
                  has(page, "<p>The site answered, but not over a secure connection.</p>") &&
                  has(page, "The site may not offer https. Check the address, or try again later."),
              "fix 12: the handshake page says what happened: " + url);
        CHECK(has(page, "class=\"btn btn-primary\" id=\"err-back\"") && page.find("id=\"err-back\"") < page.find("id=\"err-retry\"") &&
                  has(page, "<a class=\"btn\" id=\"err-retry\""),
              "fix 12: Go back comes first and is highlighted: " + url);
        CHECK(!has(page, "href=\"http://") && !has(page, "id=\"err-offline\"") && has(page, "var net=false;") && has(page, ",timed=false,"),
              "fix 12: no offline face, no link to http: " + url);
        CHECK(has(page, "<summary>Technical details</summary><p translate=\"no\">" + handshake + "</p>"), "fix 12: the raw message is in the details: " + url);
    }
    const std::string certificate = hy::load_error_reason("g-tls-error-quark", 2, "Unacceptable TLS certificate");
    const std::string cert_page = hy::build_load_error_page_html(cfg, "https://a.example/", certificate);
    CHECK(!has(cert_page, "id=\"err-offline\"") && has(cert_page, "var net=false;") && has(cert_page, "data-cause=\"certificate\""),
          "fix 12: a certificate proves that the site answered");
    const std::string far_page = hy::build_load_error_page_html(cfg, "http://127.0.0.1.example.com/", "Connection refused");
    CHECK(has(far_page, "id=\"err-offline\"") && has(far_page, "var net=true;"), "fix 12: elsewhere a lost network is still noticed");
    const std::string near_page = hy::build_load_error_page_html(cfg, "http://127.0.0.1:1/", "Connection refused");
    CHECK(has(near_page, "data-cause=\"refused\">") && !has(near_page, "id=\"err-offline\"") && has(near_page, ",timed=true,") && has(near_page, "var net=false;"),
          "fix 12: a refused port on this computer keeps its page and its timed tries");
    const std::string script = rp::script("refused", "http://localhost/");
    CHECK(has(script, "function up(){return !net||navigator.onLine;}") && has(script, "if(net)window.addEventListener('offline',lost);") &&
              has(script, "if(!up())lost();else if(timed&&own)wait();") && script.find("navigator.onLine") == script.rfind("navigator.onLine"),
          "fix 12: the script asks for the network in one place");
    const std::string lookup = "Error resolving 'x.localhost': Temporary failure in name resolution";
    CHECK(hy::classify_load_error_at("http://x.localhost/", lookup, Net::Offline).cause == "other" &&
              hy::classify_load_error_at("http://127.0.0.1/", "Network is unreachable", Net::Unknown).heading == "This page did not load" &&
              hy::classify_load_error_at("http://a.example/", lookup, Net::Offline).cause == "offline",
          "fix 12: this computer is never offline");

    // ---- the toast ----
    CHECK(hy::load_failed_toast(handshake, plain_http, Net::Unknown, local) == "Page did not load: The secure connection failed",
          "fix 12: toast, handshake");
    CHECK(hy::load_failed_toast(certificate, "raw", Net::Offline) == "Page did not load: This connection is not secure", "fix 12: toast, certificate");
    for (const auto& [reason, heading] : {std::pair<const char*, const char*>{"Connection refused", "The site refused the connection"},
                                          {"Operation timed out", "The site took too long to answer"},
                                          {"Network is unreachable", "You appear to be offline"},
                                          {"Name or service not known", "This site could not be found"},
                                          {"no such perow page", "There is no such page"}})
        CHECK(hy::load_failed_toast(reason, "raw", Net::Online, "http://a.example/") == std::string("Page did not load: ") + heading,
              std::string("fix 12: toast, ") + heading);
    CHECK(hy::load_failed_toast("weird", "Etwas ging schief", Net::Unknown, "", fix_12_say_de) == "Page did not load: Etwas ging schief" &&
              hy::load_failed_toast("Connection refused", "raw", Net::Unknown, "", fix_12_say_de) ==
                  "Page did not load: Die Website hat die Verbindung abgelehnt",
          "fix 12: an unknown cause keeps the engine's words, a known one is named in the user's language");
    CHECK(hy::ui_i18n::plain("de", hy::load_failed_toast("Connection refused", "raw", Net::Unknown, "", fix_12_say_de)) ==
              "Seite konnte nicht geladen werden: Die Website hat die Verbindung abgelehnt",
          "fix 12: the whole German toast");
    CHECK(hy::load_failed_toast(lookup, "raw", Net::Offline, "http://x.localhost/") == "Page did not load: raw" &&
              hy::load_failed_toast(lookup, "raw", Net::Offline, "http://a.example/") == "You appear to be offline.",
          "fix 12: no offline toast for this computer");
    CHECK(fix_01_source("browser_ui.cpp").find("load_failed_toast(reason, msg, net, uri, &ui_i18n::say)") != std::string::npos,
          "fix 12: the browser gives the address and the language");

    // ---- the keyboard: order of the bars ----
    CHECK(cs::first_stop(true, true, true, true) == cs::KeyStop::Permission && cs::first_stop(false, true, true, true) == cs::KeyStop::SaveLogin &&
              cs::first_stop(false, false, true, true) == cs::KeyStop::Capture && cs::first_stop(false, false, false, true) == cs::KeyStop::Toast &&
              cs::first_stop(false, false, false, false) == cs::KeyStop::None,
          "fix 12: permission, save password, camera, toast");
    // GTK code: the wiring is read from the source, the behaviour is seen in the browser.
    const std::string bar = fix_01_source("gtk_capture_bar.hpp"), browser = fix_01_source("browser_ui.cpp");
    CHECK(bar.find("{g_perm_bar, save_login_ui::prompt().bar, g_capture_bar,") != std::string::npos, "fix 12: the action reaches the four");
    CHECK(bar.find("g_capture_save_question != save_login_ui::prompt().questions.asked.number") != std::string::npos,
          "fix 12: a key press does not answer a password question that took the place of another");
    CHECK(bar.find("if (capture_focus_in(toast)) return 1;") != std::string::npos &&
              browser.find("capture_toast_timer(toast_bar_, &toast_source_id_, duration_ms);") != std::string::npos &&
              browser.find("\"focus-out-event\", reinterpret_cast<GCallback>(capture_toast_left)") != std::string::npos,
          "fix 12: a toast stays while its button has the keyboard, then has its time again");
    CHECK(browser.find("capture_leave(toast_bar_);") != std::string::npos && bar.find("\"unmap\"") != std::string::npos,
          "fix 12: the keyboard goes to the page when its bar or button goes");

    // ---- the reload note ----
    hy::ExtensionsManager extensions;
    const std::string settings = hy::build_settings_page_html(cfg, extensions, "privacy");
#if defined(__linux__)
    const bool cookie_row = has(settings, "data-post=\"cfg_cookie_banners\"");
#else  // the switch is drawn by the Linux port only
    const bool cookie_row = true;
#endif
    CHECK(cookie_row && has(settings, "const RH_NEEDS=['cfg_https_only',") &&
              has(settings, "if(t&&t.closest&&t.closest('.row')&&RH_NEEDS.includes(t.dataset.post||t.dataset.msg))reloadHint(true);"),
          "fix 12: the cookie switch shows no reload note");
    return 0;
}
