// Tests of fix fix2_17. Included by tests/test_suite.cpp after the CHECK macro.
// Rights and questions belong to the page a view shows, not to the address it is still loading.
#include "test_shared.hpp"
#if defined(__linux__)
#include "../src/go_native_linux.hpp"
#include "../src/gtk_save_login.hpp"

namespace test_fix2_17_detail {

// A stand-in for a view that shows `shown`: any GObject carries what watch_committed() keeps. It is no web view, so it
// has no address still loading; what is read from it can only be the shown page's.
inline std::string judged(const horeyeus::UserConfig& cfg, const char* shown) {
    static const char byte = 0;
    GInputStream* object = g_memory_input_stream_new_from_data(&byte, 1, nullptr);
    if (shown)
        g_object_set_data_full(object, horeyeus::committed_detail::kKey, new std::string(shown),
                               +[](gpointer p) { delete static_cast<std::string*>(p); });
    const std::string out = horeyeus::save_login_ui::sign_in_address(
        cfg, reinterpret_cast<WebKitWebView*>(object), false, false, false);
    g_object_unref(object);
    return out;
}

// The text of one function of a source file: from its first line up to what follows it. "" when either is not found.
inline std::string part(const std::string& source, const char* from, const char* to) {
    const size_t begin = source.find(from);
    if (begin == std::string::npos) return std::string();
    const size_t end = source.find(to, begin + std::string(from).size());
    return end == std::string::npos ? std::string() : source.substr(begin, end - begin);
}

inline size_t times(const std::string& text, const char* word) {
    size_t n = 0;
    for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) ++n;
    return n;
}

}  // namespace test_fix2_17_detail
#endif

static int run_fix2_17_tests() {
#if defined(__linux__)
    using test_fix2_17_detail::judged;
    using test_fix2_17_detail::part;
    using test_fix2_17_detail::times;

    // 2a: the offer to save a password is judged by the page that is shown.
    {
        horeyeus::UserConfig cfg;
        cfg.password_manager_enabled = true;
        // http shown while its https version loads: the loading address would pass, the shown one does not.
        CHECK(judged(cfg, "http://shop.example/login").empty(), "fix2_17: no offer for an http page while https loads");
        CHECK(judged(cfg, "https://bank.example/login") == "https://bank.example/login",
              "fix2_17: the shown https page is the one judged, whatever loads meanwhile");
        CHECK(judged(cfg, nullptr).empty(), "fix2_17: no page shown, no offer");

        const std::string submit = part(fix_01_source("gtk_save_login.hpp"), "inline void on_submit_form(", "// The listener of");
        const std::string scanned = part(fix_01_source("gtk_save_login.hpp"), "inline void on_scanned(", "inline void on_submit_form(");
        CHECK(submit.find("sign_in_address(*p.host.config, view,") != std::string::npos &&
                  scanned.find("save_login::pick(sign_in_address(*p.host.config, view,") != std::string::npos &&
                  (submit + scanned).find("webkit_web_view_get_uri") == std::string::npos,
              "fix2_17: the held form is judged and read by the shown page's address");
    }

    // 2d: who the goudp helper session of a tab hears.
    {
        using horeyeus::go_udp_hears;
        const std::string chat = "goudp://chat.example", other = "goudp://other.example", web = "https://evil.example/";
        CHECK(!go_udp_hears("ready", web, chat, ""), "fix2_17: a website cannot start the helper while a chat loads");
        CHECK(!go_udp_hears("send eA==", web, chat, chat), "fix2_17: nor send while the chat is the address asked for");
        CHECK(go_udp_hears("ready", chat, chat, "") && !go_udp_hears("ready", other, chat, ""),
              "fix2_17: the chat that arrived starts its helper, an older one still shown starts none for the next");
        CHECK(go_udp_hears("save eA==", chat, chat, chat) && !go_udp_hears("save eA==", "", chat, chat),
              "fix2_17: the started chat saves; with no page shown nothing is heard");
        CHECK(go_udp_hears("send eA==", chat, web, chat) && !go_udp_hears("send eA==", other, chat, chat),
              "fix2_17: a helper hears its own page while another address loads, and no other page");

        const std::string go = fix_01_source("go_native_linux.hpp"), browser = fix_01_source("browser_ui.cpp");
        const std::string media = part(go, "inline gboolean on_goudp_permission_request(", "// ==================== GOUDP HELPER");
        CHECK(media.find("committed_uri(view)") != std::string::npos && media.find("webkit_web_view_get_uri") == std::string::npos,
              "fix2_17: camera and microphone are asked for the shown page");
        const std::string wasm = part(go, "inline void on_go_runtime_request(", "inline void register_go_runtime_scheme(");
        CHECK(wasm.find("committed_uri(view)") != std::string::npos && wasm.find("webkit_web_view_get_uri") == std::string::npos,
              "fix2_17: the go:// runtime answers the shown page");
        const std::string said = part(browser, "\"script-message-received::horeyeusgoudp\"", "rebuild_user_scripts();");
        CHECK(said.find("go_udp_hears(message, committed_uri(t->web_view)") != std::string::npos,
              "fix2_17: the message handler hears the page that sent");
    }

    // 2b, 2c, 2e: questions, notices, pop-ups and forced dark mode.
    {
        const std::string browser = fix_01_source("browser_ui.cpp");
        const std::string rebuild = part(browser, "void BrowserApp::rebuild_tab_webview(", "// ==================== TAB ORDER");
        const std::string asks = part(rebuild, "// Web pages: camera, microphone, location and notifications", "using GType");
        CHECK(asks.find("const std::string uri = committed_uri(view);") != std::string::npos &&
                  asks.find("webkit_web_view_get_uri") == std::string::npos,
              "fix2_17: the permission bar names the page that asked");
        const std::string notice = part(rebuild, "\"show-notification\"", "const std::string ntitle");
        CHECK(notice.find("SitePrefs::host_of(committed_uri(view))") != std::string::npos &&
                  notice.find("webkit_web_view_get_uri") == std::string::npos,
              "fix2_17: a notification is judged by the site of the shown page");
        const std::string gone = part(rebuild, "page_question_gtk::drop(tab->web_view);", "tab->web_view = nullptr;");
        CHECK(gone.find("perm_drop_view(tab->web_view);") != std::string::npos,
              "fix2_17: a rebuilt tab's permission question goes with its view");
        const std::string crashed =
            part(browser, "void BrowserApp::on_web_process_terminated(", "bool BrowserApp::may_stop_downloads()");
        CHECK(crashed.find("perm_drop_view(view);") != std::string::npos, "fix2_17: and with a page that crashed");

        const std::string popup =
            part(browser, "GtkWidget* BrowserApp::on_create_popup(", "// ==================== ADDRESS BAR, SUGGESTIONS");
        CHECK(popup.find("is_bookmarks_page_uri(committed_uri(view))") != std::string::npos, "fix2_17: bookmarks opener");
        CHECK(popup.find("feeds::is_request(committed_uri(view))") != std::string::npos, "fix2_17: feeds opener");
        CHECK(popup.find("host_of(committed_uri(view))") != std::string::npos &&
                  popup.find("blocking_off(SitePrefs::host_of(committed_uri(view)))") != std::string::npos &&
                  times(popup, "committed_uri(view)") == 4,
              "fix2_17: pop-up rule and blocking rule are the opener's");
        CHECK(popup.find("webkit_web_view_get_uri(view)") == std::string::npos, "fix2_17: no opener by a loading address");
        CHECK(popup.find("committed_uri(p->wv)") != std::string::npos, "fix2_17: OPEN IN TAB takes the page shown");

        const std::string dark = part(browser, "void force_dark_apply_to_view(", "// The badge sits in");
        CHECK(times(dark, "is_web_uri(committed_uri(") == 2 && dark.find("webkit_web_view_get_uri") == std::string::npos,
              "fix2_17: forced dark mode looks at the page it styles");

        const std::string bar = fix_01_source("gtk_capture_bar.hpp");
        CHECK(times(bar, "SitePrefs::host_of(committed_uri(t.view))") == 2 && bar.find("webkit_web_view_get_uri") == std::string::npos,
              "fix2_17: the camera and microphone bar names, and Block ends, the use of the page shown");
        const std::string icons = part(browser, "if (host == \"favicon\") {", "std::string want;");
        CHECK(icons.find("committed_uri(from).rfind(\"perow://\", 0) != 0") != std::string::npos,
              "fix2_17: a site icon is given to a built-in page that is shown");
    }
#endif
    return 0;
}
