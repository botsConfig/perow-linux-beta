#pragma once
// Saved passwords in web pages: the browser window's side (by roman a. s. arco). Included inside BrowserApp::Impl, after
// the vault members, so that it is destroyed before them. Website, logins and rules are the browser's own, asked anew at
// every call (mac_sign_in.hpp).

    std::unique_ptr<mac_sign_in::Passwords> pw_ui;

    mac_sign_in::Passwords& passwords() {
        if (pw_ui) return *pw_ui;
        if (!ui_i18n::ui_language_source()) ui_i18n::ui_language_source() = &config.ui_language;
        mac_sign_in::Host h;
        h.config = &config;
        h.alive = alive;
        h.vault = [this]() -> Vault* { return vault_available() ? vault.get() : nullptr; };
        h.tab_of = [this](WKWebView* wv, bool& isolated, bool& tor_tab, bool& goudp) {
            const size_t i = index_of(wv);
            if (!wv || i >= tabs.size()) return false;
            isolated = i < tab_isolated.size() && tab_isolated[i];
            tor_tab = i < tab_tor.size() && tab_tor[i];
            goudp = i < tab_goudp.size() && tab_goudp[i] != nil;
            return true;
        };
        h.active = [this]() -> WKWebView* { return active_view(); };
        h.in_front = [this] {
            std::vector<WKWebView*> out;
            if (WKWebView* wv = active_view()) out.push_back(wv);
            if (split_view) out.push_back(split_view);
            return out;
        };
        h.full_screen = [this] { return in_media_fs || (window && (window.styleMask & NSWindowStyleMaskFullScreen) != 0); };
        h.window = [this]() -> NSWindow* { return window; };
        h.page_area = [this]() -> NSView* { return pages_view; };
        h.toast = [this](const std::string& message) { show_toast(message); };
        h.fill = [this](const std::string& id) { fill_password(id); };  // it checks page, vault and website itself
        h.open_passwords = [this] { if (create_tab) create_tab("perow://passwords/", false, false); };
        h.lock = [this] { handle_vault_message("vault_lock:"); };
        h.reload_password_pages = [this] { reload_passwords_tabs(); };
        h.key_changed = [this] { update_toolbar_state(); };
        pw_ui = std::make_unique<mac_sign_in::Passwords>(std::move(h));
        return *pw_ui;
    }

    // For the toolbar's key button: a click on it, and what it shows now (update_toolbar_state runs when that changes).
    void mac_key_clicked() { passwords().key_clicked(); }
    mac_sign_in::KeyState mac_key_state() { return passwords().key_state(); }
