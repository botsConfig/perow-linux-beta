#pragma once
// Every message a built-in page may post to the browser (after the "@internal:<token>:" prefix).
// The tests compare this list with what the pages really post and with what each port handles, so a
// button can no longer be wired to a name that nobody listens to.

#include <string>
#include <vector>

namespace horeyeus::page_messages {

// ==================== MESSAGE LIST ====================
enum Ports : unsigned { kLinux = 1, kMac = 2, kWindows = 4, kAll = 7,
                        // Accepted from the page now, handler still to be wired in the port: no port is required to handle
                        // it yet. The wiring change flips an entry to kLinux in the same commit as its handler.
                        kPending = 0 };

// The messages of perow://highlights/ are handled where gtk_highlights.hpp is part of the build (Linux, Windows).
#if __has_include("gtk_highlights.hpp")
inline constexpr unsigned kHighlightPorts = kLinux | kWindows;
#else
inline constexpr unsigned kHighlightPorts = kPending;
#endif

// A name ending in ':' carries a payload. `ports` lists the ports that must handle it.
struct Message { const char* name; unsigned ports; };

inline const std::vector<Message>& all() {
    static const std::vector<Message> list = {
        // Search, startup, appearance
        {"cfg_engine:", kAll}, {"cfg_homepage:", kAll}, {"cfg_theme:", kAll}, {"cfg_zoom:", kAll}, {"priv_scale:", kAll},
        {"theme_import:", kAll}, {"cfg_auto_update:", kAll}, {"check_updates", kAll}, {"share_url", kAll},
        {"cfg_engage:", kAll}, {"cfg_beta:", kAll}, {"cfg_beta_preset:", kLinux | kWindows},
        {"cfg_release_seen:", kLinux | kWindows},
        {"script-add:", kLinux | kWindows}, {"script-on:", kLinux | kWindows}, {"script-off:", kLinux | kWindows}, {"script-remove:", kLinux | kWindows},
        {"cfg_home_show:", kAll}, {"cfg_home_bg:", kAll}, {"cfg_home_bg_image:", kAll}, {"cfg_home_art:", kAll}, {"cfg_brand_logo:", kAll}, {"cfg_page_font:", kAll},
        {"cfg_home_pin:", kLinux | kWindows},
        {"todo-add:", kLinux | kWindows}, {"todo-done:", kLinux | kWindows}, {"todo-remove:", kLinux | kWindows},
        {"todo-restore:", kLinux | kWindows},
        {"todo-clear-done", kLinux | kWindows}, {"todo-list", kLinux | kWindows}, {"home-article-read:", kLinux | kWindows},
        {"cfg_home_sites:", kLinux | kWindows}, {"cfg_home_sites_count:", kLinux | kWindows},
        {"cfg_text_size:", kAll}, {"cfg_motion:", kAll}, {"cfg_restore_tabs:", kAll}, {"cfg_newtab:", kAll},
        {"cfg_search_custom:", kAll}, {"cfg_download_dir:", kAll},
        {"cfg_suganim:", kAll}, {"cfg_websug:", kAll}, {"websug:", kAll}, {"cfg_winbtn:", kLinux}, {"cfg_bmbar:", kAll},
        {"cfg_tab_min:", kAll}, {"cfg_tab_close:", kAll}, {"cfg_tab_drag:", kAll},
        {"cfg_debuglogs:", kAll},  // the AI page's own ai_* messages go to ai::AiBridge (AiBridge::wants)
        {"reskins_install:", kAll}, {"reskin_switch:", kAll}, {"reskin_vote:", kAll}, {"reskins_done", kAll},
        // Privacy and saved data
        {"cfg_strict_trk:", kAll}, {"cfg_cleantrack:", kAll}, {"cfg_tor_port:", kAll},
        {"priv_isolate_toggle", kAll}, {"priv_tor_browser_toggle", kAll}, {"priv_js_toggle", kAll},
        {"tor_retry", kAll}, {"tor_direct", kAll},
        {"save_all_session", kAll}, {"remove_trackers", kAll}, {"clear_cookies", kAll}, {"purge_cache", kAll},
        {"site_save:", kAll}, {"site_remove:", kAll}, {"site_clear_all:", kAll}, {"history_clear:", kAll},
        {"site_ask:", kAll}, {"site_mode_set:", kAll}, {"site_mode_del:", kAll},
        // Tabs, media, tools
        {"cfg_popups:", kAll}, {"split_toggle", kAll}, {"cfg_smooth_media:", kAll}, {"cfg_autofs:", kAll},
        {"cfg_vim_mode:", kAll}, {"cfg_hardware:", kAll}, {"devtools", kAll},
        {"kb_record:", kAll}, {"kb_del:", kAll}, {"kb_reset:", kAll}, {"kb_reset_all", kAll}, {"kb_preset:", kAll},
        // Downloads, bookmarks, notes
        {"dl_clear_done:", kAll}, {"dl_cancel:", kAll}, {"bm_del_page:", kAll}, {"bm_export", kAll},
        {"notes_sync:", kAll}, {"notes_save:", kAll},
        // Account, extensions, config
        {"account_sync:", kAll}, {"account_signout:", kAll},
        {"ext_install:", kAll}, {"ext_save:", kAll}, {"ext_toggle:", kAll}, {"ext_delete:", kAll}, {"ext_action:", kAll},
        {"cfg_store_url:", kAll}, {"cfg_forum_url:", kAll}, {"cfg_export", kAll}, {"cfg_import:", kAll},
        {"api_call:", kWindows},  // market / forum data where the page itself cannot fetch it
        // Driftline server on this computer
        {"driftline_local_start", kAll}, {"driftline_local_stop", kAll},
        // Passkeys (no store on Windows yet) and the password vault (all ports)
        {"passkey_delete:", kLinux | kMac}, {"pwm_toggle", kAll},
        {"app-create:", kLinux | kWindows}, {"app-open:", kLinux | kWindows}, {"app-remove:", kLinux | kWindows},  // perow://apps/
        {"vault_create:", kAll}, {"vault_unlock:", kAll}, {"vault_lock:", kAll},
        {"vault_add:", kAll}, {"vault_update:", kAll}, {"vault_delete:", kAll},
        {"password-ask-again:", kLinux | kWindows},  // passwords page
        // Import data from other browsers (bookmarks/history and passwords CSV -> vault, all ports)
        {"import_run:", kAll}, {"import_csv:", kAll},
        // Beta pages (Linux): the page posts them, the handler is added by the wiring in browser_ui.cpp. Entries without a
        // payload are listed with and without ':' because a page may post either form.
        {"reopen-closed:", kAll}, {"reading-open-offline:", kAll},
        // [fix3] 7: reading page buttons (verb:url), handled by all three ports.
        {"reading_toggle:", kAll}, {"reading_remove:", kAll}, {"reading_open:", kAll},
        {"theme_install:", kAll},  // [fix3] 7: bridge installTheme from an https page; all three ports test the literal
        {"site-pref-set:", kAll}, {"site-pref-clear:", kAll},
        {"clear-data:", kAll}, {"clear-site-data:", kAll},
        {"scroll-pos:", kAll}, {"top-site-hide:", kAll},
        {"bookmark-edit:", kAll}, {"bookmark-keyword:", kAll}, {"bookmark-move:", kAll},
        {"bookmarks-bulk:", kLinux | kWindows},
        {"session-save:", kAll}, {"session-open:", kAll}, {"session-delete:", kAll},
        {"session-rename:", kLinux | kWindows}, {"session-drop-tab:", kLinux | kWindows},
        {"profile-create:", kLinux | kWindows}, {"profile-rename:", kLinux | kWindows}, {"profile-delete:", kLinux | kWindows},
        {"profile-open:", kLinux | kWindows},
        {"storage-delete:", kLinux | kWindows},
        {"feed-add:", kLinux | kWindows}, {"feed-remove:", kLinux | kWindows}, {"feed-read:", kLinux | kWindows},
        {"feed-read-all:", kLinux | kWindows},
        {"feeds-refresh:", kLinux | kWindows},
        {"side-list:", kLinux | kWindows}, {"side-open:", kLinux | kWindows}, {"side-read:", kLinux | kWindows}, {"side-remove:", kLinux | kWindows},
        {"side-save-page", kLinux | kWindows}, {"side-close", kLinux | kWindows},
        {"tabs-select:", kLinux | kWindows}, {"tabs-close:", kLinux | kWindows}, {"tabs-bookmark:", kLinux | kWindows},
        {"download-open:", kAll}, {"download-show:", kAll}, {"download-copy-link:", kAll},
        {"download-pause:", kLinux | kWindows}, {"download-resume:", kLinux | kWindows},
        {"cookie-delete:", kAll},
        {"password-generate:", kAll},
        {"history-remove:", kAll},
        {"autofill-save:", kAll}, {"autofill-delete", kAll},
        // Settings pages (cfg_* follow the usual pattern) and later beta pages.
        {"cfg_confirm_close:", kAll}, {"cfg_force_dark:", kAll}, {"cfg_gpc:", kLinux | kWindows}, {"cfg_search_keywords:", kAll}, {"cfg_reset_defaults", kAll},
        {"totp-refresh:", kAll}, {"totp-set:", kAll}, {"history-export:", kAll}, {"download-retry:", kAll},
        {"hide-element:", kAll}, {"gesture:", kPending},  // [fix] item 1: no page posts it and no port handles it; Linux recognises mouse gestures in the host
        {"blocked-hosts:", kLinux},  // the script of blocked_report.hpp: hosts of elements that failed to load
        {"highlight-note:", kHighlightPorts}, {"highlight-color:", kHighlightPorts}, {"highlight-delete:", kHighlightPorts},
        {"highlight-undo:", kHighlightPorts}, {"highlight-show:", kHighlightPorts}, {"highlight-export", kHighlightPorts},
        {"highlight-delete-all", kHighlightPorts},
        {"vault-export", kAll}, {"import-bookmarks-html", kAll},
        {"set-default-browser", kAll},  // all ports: the Windows and macOS handlers are added next to the Linux one
        {"cfg_startup_url:", kAll}, {"cfg_spell_langs:", kAll}, {"cfg_filter_list:", kAll},
        {"cfg_selection_bar:", kLinux | kWindows}, {"cfg_selection_bar_again:", kLinux | kWindows},
        {"cfg_startup_pages:", kLinux | kWindows}, {"startup-from-tabs", kLinux | kWindows},
        {"cfg_ask_download:", kAll}, {"cfg_adblock:", kAll}, {"cfg_cookie_banners:", kLinux | kWindows}, {"cfg_spell:", kAll},
        {"cfg_remember_downloads:", kLinux | kWindows},
        {"cfg_downloads_popup:", kLinux | kWindows},
        {"cfg_history_keep:", kLinux | kWindows},
        {"history-remove-many:", kLinux | kWindows}, {"history-remove-site:", kLinux | kWindows},
        {"cfg_smooth_scroll:", kAll}, {"cfg_min_font:", kAll}, {"cfg_bmbar_mode:", kAll}, {"reload_tabs", kAll},
        {"cfg_unload_minutes:", kAll}, {"cfg_gestures:", kAll}, {"cfg_autofill:", kAll},
        {"cfg_tab_links:", kLinux | kWindows}, {"cfg_tab_after_close:", kLinux | kWindows},
        {"cfg_email_links:", kLinux | kWindows},
        {"cfg_reader:", kLinux | kWindows},
        {"cfg_video_corner:", kLinux | kWindows},
        {"cfg_aid:", kLinux | kWindows}, {"cfg_aid_skip:", kLinux | kWindows}, {"cfg_aid_skip_remove:", kLinux | kWindows},
        {"cfg_clear_cookies_exit:", kAll}, {"cfg_cookie_keep:", kAll},
        {"cfg_perm_default:", kLinux | kWindows},
        {"cfg_https_only:", kLinux | kWindows}, {"cfg_https_only_remove:", kLinux | kWindows},
    };
    return list;
}

// ==================== LOOKUPS ====================
inline const Message* find(const std::string& name) {
    for (const auto& m : all()) if (name == m.name) return &m;
    return nullptr;
}

// Browser command behind the "Delete browsing data" buttons ("" for any other message).
inline std::string data_command(const std::string& msg) {
    if (msg == "save_all_session") return "s";
    if (msg == "remove_trackers") return "rt";
    if (msg == "clear_cookies") return "rc";
    if (msg == "purge_cache") return "c";
    return "";
}

// Names a page posts: post('x..'), toggle rows (data-post / data-msg) and the notes board's postNative('x..').
inline std::vector<std::string> posted_by(const std::string& html) {
    std::vector<std::string> out;
    auto scan = [&](const std::string& mark, bool add_colon) {
        for (size_t at = html.find(mark); at != std::string::npos; at = html.find(mark, at + 1)) {
            size_t p = at + mark.size();
            std::string name;
            while (p < html.size() && ((html[p] >= 'a' && html[p] <= 'z') || html[p] == '_' || html[p] == '-')) name.push_back(html[p++]);
            if (p < html.size() && html[p] == ':') name.push_back(':');
            else if (add_colon) name.push_back(':');
            if (name.size() > 1) out.push_back(name);
        }
    };
    scan("post('", false);
    scan("postNative('", false);
    scan("postNative(\"", false);
    scan("data-msg=\"", false);
    scan("data-post=\"", true);
    return out;
}

} // namespace horeyeus::page_messages
