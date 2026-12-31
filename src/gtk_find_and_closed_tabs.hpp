#pragma once
// Recently closed tabs, find bar state and per-site preferences of the Linux window. Included by browser_ui.cpp only.

#include "closed_tabs_store.hpp"
#include "config.hpp"
#include "find_options.hpp"
#include "find_seed.hpp"
#include "gtk_webkit_abi.hpp"
#include "site_prefs.hpp"
#include "ui_keys.hpp"
#include "ui_life.hpp"
#include "ui_i18n.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace horeyeus {

// ==================== RECENTLY CLOSED TABS (kept across restarts) ====================
// One store per process, saved to <profile>/closed_tabs.txt (owner-only) after every change.
static ClosedTabsStore g_closed_tabs;
static std::string g_closed_tabs_path;

// Never stored: private (isolated / Tor) tabs, and every address that is not an ordinary web or file address (no internal
// pages at all, no goudp:// chats): reopening them is pointless and some show secrets.
static bool closed_tab_storable(const std::string& uri, bool isolated, bool tor) {
    if (isolated || tor) return false;
    return ui_life::closed_tab_address_ok(uri);  // [life] item 1: http, https and file only
}

// [life] item 1: the list is written to disk only while the user keeps tabs across restarts (restore_tabs); otherwise it
// lives in memory only and the file is removed. Set once at start-up; the setting message re-checks it.
static const UserConfig* g_closed_tabs_cfg = nullptr;
static bool closed_tabs_may_persist() {
    return g_closed_tabs_cfg && ui_life::closed_tabs_may_persist(g_closed_tabs_cfg->restore_tabs, g_closed_tabs_cfg->tor_whole_browser);
}

static void closed_tabs_save() {
    if (g_closed_tabs_path.empty()) return;
    std::error_code ec;
    if (!closed_tabs_may_persist() || (g_closed_tabs.items().empty() && g_closed_tabs.windows().empty())) {
        fs::remove(g_closed_tabs_path, ec);  // memory only, or nothing left to remember: no file stays
        return;
    }
    fs::create_directories(fs::path(g_closed_tabs_path).parent_path(), ec);
    {
        std::ofstream create(g_closed_tabs_path, std::ios::binary | std::ios::trunc);  // created, then closed to restrict it
    }
    fs::permissions(g_closed_tabs_path, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, ec);
    std::ofstream out(g_closed_tabs_path, std::ios::binary | std::ios::trunc);
    out << g_closed_tabs.serialize();
}

static void closed_tabs_load(const std::string& root, const UserConfig& cfg) {
    g_closed_tabs_path = (fs::path(root) / "closed_tabs.txt").string();
    g_closed_tabs_cfg = &cfg;
    if (!closed_tabs_may_persist()) {  // [life] item 1: a file left by an older version or an earlier setting goes now
        std::error_code ec;
        fs::remove(g_closed_tabs_path, ec);
        return;
    }
    std::ifstream in(g_closed_tabs_path, std::ios::binary);
    if (!in) return;
    g_closed_tabs = ClosedTabsStore::parse(std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
    // Older versions also stored internal pages: drop them now (the list keeps only web and file addresses).
    ClosedTabsStore kept;
    for (auto it = g_closed_tabs.items().rbegin(); it != g_closed_tabs.items().rend(); ++it)
        if (ui_life::closed_tab_address_ok(it->url)) kept.push(*it);
    for (auto it = g_closed_tabs.windows().rbegin(); it != g_closed_tabs.windows().rend(); ++it) {
        std::vector<ClosedTab> w;
        for (const auto& t : *it) if (ui_life::closed_tab_address_ok(t.url)) w.push_back(t);
        kept.push_window(std::move(w));
    }
    g_closed_tabs = std::move(kept);
}

// ==================== FIND BAR STATE (match case, "3 of 12") ====================
// WebKit reports only the number of matches, not their positions, so the current index is kept here and follows
// next / previous. There is no whole-word option: WebKit cannot do it and a control that cannot work is worse than none.
struct FindUi {
    GtkWidget* count_label = nullptr;
    GtkWidget* case_btn = nullptr;
    FindOptions opts;
    std::string last_text;
    guint last_flags = 0;
    WebKitWebView* last_view = nullptr;
    unsigned current = 0, total = 0;
    bool counted = false;  // [keys] find fix: false until WebKit has reported the number of matches for the last search
    bool from_selection = false;  // the text came from the page selection: the label shows the number only
    bool seeding = false;         // the field is being filled from the selection, not typed into
    unsigned searches = 0;        // counts find_in_page calls, so a late selection never replaces a newer search
    GtkWidget* select_on_count = nullptr;  // the field, when its new text has to be selected again after the count
};
static FindUi g_find;

inline void find_ui_refresh() {
    if (!g_find.count_label) return;
    const std::string label = g_find.last_text.empty() ? std::string()
        : g_find.from_selection ? find_seed::count_only_text(g_find.counted, g_find.total)
        : find_label_text(g_find.counted, g_find.current, g_find.total);
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(g_find.count_label), horeyeus::ui_i18n::say(label).c_str());
}

// Selects the whole find text, so that typing replaces it. WebKit takes this selection away when it selects a match.
inline void find_select_text(GtkWidget* entry) {
    if (gtk_window_get_focus(reinterpret_cast<GtkWindow*>(gtk_widget_get_toplevel(entry))) == entry)
        gtk_editable_select_region(reinterpret_cast<GtkEditable*>(entry), 0, -1);
}

inline void ensure_find_signals(WebKitFindController* fc) {
    if (!fc || g_object_get_data(fc, "pw-find-signals")) return;
    g_object_set_data(fc, "pw-find-signals", reinterpret_cast<gpointer>(static_cast<intptr_t>(1)));
    // [keys] find fix: webkit_find_controller_search reports its count with "found-text" (it never emits "counted-matches",
    // which belongs to webkit_find_controller_count_matches), so both signals feed the same handler. An unknown count
    // (G_MAXUINT) leaves the label as it is.
    auto on_count = +[](WebKitFindController*, guint n, gpointer) {
        unsigned total = g_find.total;
        if (!find_total_from_webkit(n, &total)) return;
        g_find.total = total;
        g_find.counted = true;
        if (total == 0) g_find.current = 0;
        else if (g_find.current < 1) g_find.current = 1;
        else if (g_find.current > total) g_find.current = total;
        find_ui_refresh();
        if (GtkWidget* entry = std::exchange(g_find.select_on_count, nullptr)) find_select_text(entry);
    };
    horeyeus_signal_connect(fc, "found-text", reinterpret_cast<GCallback>(on_count), nullptr);
    horeyeus_signal_connect(fc, "counted-matches", reinterpret_cast<GCallback>(on_count), nullptr);
    horeyeus_signal_connect(fc, "failed-to-find-text", reinterpret_cast<GCallback>(+[](WebKitFindController*, gpointer) {
        g_find.total = 0;
        g_find.current = 0;
        g_find.counted = true;
        find_ui_refresh();
    }), nullptr);
}

// ==================== PER-SITE PREFERENCES (zoom memory) ====================
// <profile>/site_prefs.ini, owner-only. Isolated and Tor tabs neither read nor write it.
static SitePrefs g_site_prefs;
static std::string g_site_prefs_path;

static void site_prefs_save() {
    if (!g_site_prefs_path.empty()) g_site_prefs.save_file(g_site_prefs_path);  // keeps what other windows changed
}

static void site_prefs_load(const std::string& root) {
    g_site_prefs_path = (fs::path(root) / "site_prefs.ini").string();
    g_site_prefs.load_file(g_site_prefs_path);
}

}  // namespace horeyeus
