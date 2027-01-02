// Tests of item r211_06b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// The browser side of the one-click sign-in is read from the source; the behaviour is seen in the browser.
#include "../src/help_page.hpp"
#include "test_shared.hpp"

// The text from `from` up to the next `to`; "" when either is missing, so every check on it fails.
static std::string r211_06b_part(const std::string& text, const std::string& from, const std::string& to) {
    const size_t a = text.find(from);
    if (a == std::string::npos) return std::string();
    const size_t b = text.find(to, a + from.size());
    return b == std::string::npos ? std::string() : text.substr(a, b - a);
}

static size_t r211_06b_count(const std::string& text, const std::string& what) {
    size_t n = 0;
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size())) ++n;
    return n;
}

static int run_r211_06b_tests() {
    const std::string browser = fix_01_source("browser_ui.cpp");
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };

    // ---- the script goes in beside the save listener, under the same condition ----
    // Elsewhere only the warning on copycat websites may listen: no list and no dot (watch_for_hook).
    CHECK(has(browser, "        })) {\n        save_login_ui::watch(manager);\n        gtk_sign_in::watch(manager);\n"
                       "    } else if (config_.copycat_warning) {\n        gtk_sign_in::watch_for_hook(manager);") &&
              has(fix_01_source("gtk_sign_in.hpp"), "if (g_object_get_data(manager, kHookOnly)) return;"),
          "r211-06b: watched only where passwords may be saved (no private, Tor or goudp tab)");

    // ---- what the list is given ----
    const std::string host = r211_06b_part(browser, "const auto sign_in_logins", "// A page that was allowed to notify");
    CHECK(has(r211_06b_part(browser, "save_login_ui::attach(tab->web_view", "const auto sign_in_logins"), "return nullptr;") &&
              has(host, "gtk_sign_in::attach(tab->web_view, passwords_btn_, {"),
          "r211-06b: every tab view gets the list, after the save question");
    const size_t read = host.find("vault_->for_host("), wiped = host.find("Vault::wipe(matches);");
    CHECK(r211_06b_count(host, "for_host(") == 1 && read != std::string::npos && wiped != std::string::npos && read < wiped &&
              !has(host.substr(read, wiped - read), "return"),
          "r211-06b: the saved entries are wiped right after the names are taken");
    CHECK(has(host, "out.emplace_back(e.id, e.username);") && !has(host, "e.password") && !has(host, "e.totp"),
          "r211-06b: the list gets the id and the user name, never a password");
    CHECK(has(host, "committed_uri(view)") && !has(host, "current_tab_->uri") && !has(host, "webkit_web_view_get_uri"),
          "r211-06b: the website is the committed one");
    CHECK(has(host, "uri.rfind(\"https://\", 0) != 0) return out;"), "r211-06b: logins only for an https page");
    CHECK(has(host, "save_login::may_ask(config_, uri, current_tab_->isolated,") &&
              has(host, "current_tab_->tor_enabled || config_.tor_whole_browser, !!current_tab_->udp)") &&
              has(host, "state.full_screen = is_window_fullscreen_ || is_html_fullscreen_;"),
          "r211-06b: the rules for opening by itself are the browser's own");
    CHECK(!has(host, "state.word") && !has(host, "state.shown_here =") && !has(host, "state.unlock_offered ="),
          "r211-06b: what the list remembers is left to the list");

    // ---- the master password ----
    const std::string unlock = r211_06b_part(host, "[this](std::string& master)", "[this](const std::string& id)");
    const size_t tried = unlock.find("vault_->unlock(master)"), gone = unlock.find("Vault::wipe(master);");
    CHECK(tried != std::string::npos && gone != std::string::npos && tried < gone && !has(unlock.substr(0, gone), "return"),
          "r211-06b: the master password is wiped after its one use, on every way through");
    CHECK(!unlock.empty() && !has(unlock, "move(master)") && !has(unlock, "toast") && !has(unlock, "g_print") &&
              !has(unlock, "std::cerr") && !has(unlock, "std::cout"),
          "r211-06b: it is not moved, logged or shown");
    CHECK(has(unlock, "save_login_ui::vault_opened();") && has(unlock, "load_uri_in_tab(t.get(), \"perow://passwords/\");"),
          "r211-06b: after unlocking, what waits for it goes on");

    // ---- one way to a page ----
    CHECK(has(host, "fill_password(id);") && !has(host, "evaluate_javascript") && !has(host, "fill_script"),
          "r211-06b: a click fills through fill_password");
    CHECK(r211_06b_count(browser, "build_vault_fill_script(") == 1 &&
              has(r211_06b_part(browser, "void BrowserApp::fill_password(", "void BrowserApp::open_file_dialog"),
                  "build_vault_fill_script("),
          "r211-06b: nothing else puts a password on a page");
    CHECK(r211_06b_count(host, "app_alive_flag()->load()") >= 6, "r211-06b: every later call asks whether the window is there");

    // ---- the key button, the key, the dot ----
    const std::string menu = r211_06b_part(browser, "void BrowserApp::open_password_menu() {", "void BrowserApp::toggle_password_manager");
    CHECK(has(menu, "gtk_sign_in::open(current_tab_->web_view);") && !has(menu, "gtk_menu_new") && !has(menu, "for_host"),
          "r211-06b: the key button opens the list, not the old menu");
    CHECK(has(browser, "\"There is no password to save.\", 4000);\n    }\n    else if (id == \"sign_in\") open_password_menu();\n"),
          "r211-06b: the shortcut opens the same list");
    CHECK(has(r211_06b_part(browser, "void BrowserApp::update_privacy_control_buttons() {", "// ==================== UI STARTUP"),
              "gtk_sign_in::page_changed(current_tab_->web_view);\n    gtk_copycat::front_changed();\n}"),
          "r211-06b: the dot follows the tab in front");
    const std::string load = r211_06b_part(browser, "void BrowserApp::on_load_changed(", "gtk_sign_in::page_changed(view);");
    CHECK(load.size() < 4000 && has(load, "// The page the view committed to:") && has(load, "video_tools::forget(view);"),
          "r211-06b: a new page closes the list of the old one");

    // ---- taking the list down ----
    const std::string widget = fix_01_source("gtk_sign_in.hpp");
    const std::string closing = r211_06b_part(widget, "inline void close(List* list, bool to_page) {", "inline void close_open(");
    CHECK(r211_06b_count(widget, "gtk_popover_popdown(") == 1 &&
              has(closing, "if (gtk_widget_get_mapped(pop)) gtk_popover_popdown("),
          "r211-06b: a list that is off the screen already (the window goes away) is not popped down");
    const size_t later = closing.find("g_idle_add("), destroyed = closing.find("gtk_widget_destroy(");
    CHECK(later != std::string::npos && destroyed != std::string::npos && later < destroyed,
          "r211-06b: destroyed after the signal that closed it, not inside it");
    CHECK(has(closing, "if (!list || list->closed) return;") && has(widget, "!l->closed && run) run("),
          "r211-06b: a closed list takes no second press");

    // ---- Tab from the name field ----
    const std::string by_itself = r211_06b_part(widget, "inline void close_by_itself(", "inline void connect_view(");
    CHECK(has(by_itself, "Tab* tab = by_tab ? tab_of(view) : nullptr;") &&
              has(by_itself, "tab->tabbed_until = std::chrono::steady_clock::now() + kTabReaches;"),
          "r211-06b: only Tab lets the list come again");
    CHECK(has(widget, "close_by_itself(reinterpret_cast<WebKitWebView*>(w), by_tab)") &&
              has(widget, "close_by_itself(reinterpret_cast<WebKitWebView*>(w), false)") &&
              has(widget, "(keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) &&\n") &&
              has(widget, "!(state & (GDK_CONTROL_MASK | GDK_MOD1_MASK));"),
          "r211-06b: a click, Escape, typing and Ctrl+Tab are no Tab");
    const std::string message = r211_06b_part(widget, "inline void on_message(", "inline void close_by_itself(");
    CHECK(has(message, "if (word == \"field\" && std::chrono::steady_clock::now() < tab->tabbed_until) {") &&
              has(message, "state.shown_here = state.unlock_offered = false;") &&
              message.find("state.shown_here = state.unlock_offered = false;") < message.find("sign_in::decide(state)"),
          "r211-06b: the field Tab reaches opens the list");
    CHECK(has(widget, "tab->has_field = tab->shown_here = false;\n            tab->tabbed_until = {};"),
          "r211-06b: a new page forgets the Tab");

    // ---- what is said after filling ----
    const std::string fill = r211_06b_part(browser, "void BrowserApp::fill_password(", "void BrowserApp::open_file_dialog");
    const std::string said = "Filled. Press the sign-in button of the page.";
    CHECK(has(fill, "result == \"ok\" ? \"" + said + "\"") && !has(browser, "\"PASSWORD FILLED\""),
          "r211-06b: after filling, the message says what is left to do");
    for (const char* lang : {"de", "es", "fr", "ru", "zh"})
        CHECK(horeyeus::ui_i18n::plain(lang, said) != said, std::string("r211-06b: that message is translated: ") + lang);

#if defined(__linux__)
    bool row = false;
    for (const auto& e : horeyeus::help_page::entries())
        row = row || (std::string(e.ours) == "Sign in with a saved password" && std::string(e.group) == horeyeus::help_page::kPrivacy);
    CHECK(row, "r211-06b: Where is it? names the one-click sign-in");
#endif
    return 0;
}
