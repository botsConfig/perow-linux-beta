#pragma once
// Reading aids on the Linux window: the one user style sheet of all tabs and the reading line of a tab. Included by
// browser_ui.cpp only.

#include "gtk_webkit_abi.hpp"
#include "reading_aids.hpp"

#include <algorithm>
#include <string>
#include <vector>
#include <dlfcn.h>

namespace horeyeus {

// ==================== THE SHEET ====================
inline WebKitUserStyleSheet* g_aid_sheet = nullptr;  // our reference; nullptr while no aid is on
inline std::string g_aid_key;                        // what that sheet was made of

// Makes the sheet follow the settings. `open` are the managers of all tabs, `fresh` is one that was just made (or nullptr).
// Only our own sheet is ever removed: other features have their own on the same managers.
inline void reading_aids_apply(const UserConfig& cfg, bool dark, std::vector<WebKitUserContentManager*> open,
                               WebKitUserContentManager* fresh) {
    const std::string css = reading_aids::sheet(cfg, dark);
    std::vector<std::string> block;
    if (!css.empty()) block = reading_aids::skip_patterns(cfg.aid_skip_sites);
    std::string key = css;
    for (const std::string& p : block) key += "\n" + p;
    if (fresh) open.erase(std::remove(open.begin(), open.end(), fresh), open.end());
    if (key == g_aid_key) {
        if (fresh && g_aid_sheet) webkit_user_content_manager_add_style_sheet(fresh, g_aid_sheet);
        return;
    }
    if (fresh) open.push_back(fresh);
    if (g_aid_sheet) {
        for (WebKitUserContentManager* m : open) webkit_user_content_manager_remove_style_sheet(m, g_aid_sheet);
        webkit_user_style_sheet_unref(g_aid_sheet);
        g_aid_sheet = nullptr;
    }
    g_aid_key = key;
    if (css.empty()) return;
    const std::vector<std::string> allow = reading_aids::allow_patterns();
    std::vector<const gchar*> allow_list, block_list;
    for (const std::string& p : allow) allow_list.push_back(p.c_str());
    allow_list.push_back(nullptr);
    for (const std::string& p : block) block_list.push_back(p.c_str());
    block_list.push_back(nullptr);
    g_aid_sheet = webkit_user_style_sheet_new(css.c_str(), WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES, WEBKIT_USER_STYLE_LEVEL_USER,
                                              allow_list.data(), block_list.data());
    for (WebKitUserContentManager* m : open)
        if (!g_object_get_data(m, "pw-aid-off")) webkit_user_content_manager_add_style_sheet(m, g_aid_sheet);
}

// PEROW's own pages at a web address (load error, http fallback, HTTPS-only) are not websites: their tab goes without
// the sheet while one is shown. Call it at every commit with `own` = the committed page is such a page.
inline void reading_aids_own_page(WebKitUserContentManager* manager, bool own) {
    if (!manager || own == (g_object_get_data(manager, "pw-aid-off") != nullptr)) return;
    g_object_set_data(manager, "pw-aid-off", own ? manager : nullptr);
    if (!g_aid_sheet) return;
    if (own) webkit_user_content_manager_remove_style_sheet(manager, g_aid_sheet);
    else webkit_user_content_manager_add_style_sheet(manager, g_aid_sheet);
}

// ==================== THE READING LINE ====================
inline constexpr const char* kAidLineWorld = "perow-reading-line";

// WebKit throws a named script world away, with the band's listener and keys, once nothing holds it. A message handler
// (never used; page scripts cannot reach it) holds the world for as long as the tab lives.
inline void reading_line_keep_world(WebKitWebView* view) {
    using ManagerFn = WebKitUserContentManager* (*)(WebKitWebView*);
    using RegisterFn = gboolean (*)(WebKitUserContentManager*, const gchar*, const gchar*);
    static const auto manager_of = reinterpret_cast<ManagerFn>(dlsym(RTLD_DEFAULT, "webkit_web_view_get_user_content_manager"));
    static const auto add = reinterpret_cast<RegisterFn>(
        dlsym(RTLD_DEFAULT, "webkit_user_content_manager_register_script_message_handler_in_world"));
    if (!manager_of || !add) return;
    WebKitUserContentManager* manager = manager_of(view);
    if (!manager || g_object_get_data(manager, "pw-aid-world")) return;
    add(manager, "perowReadingLine", kAidLineWorld);
    g_object_set_data(manager, "pw-aid-world", manager);
}

inline void reading_line_run(WebKitWebView* view, const std::string& script) {
    reading_line_keep_world(view);
    webkit_web_view_evaluate_javascript(view, script.c_str(), -1, kAidLineWorld, nullptr, nullptr, nullptr, nullptr);
}

inline bool reading_line_on(WebKitWebView* view) { return view && g_object_get_data(view, "pw-aid-line"); }

inline void reading_line_set(WebKitWebView* view, bool on) {
    if (!view) return;
    if (on && !g_object_get_data(view, "pw-aid-hooked")) {
        // A new document has no band, so the keys are free again.
        horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent ev, gpointer) {
            if (ev == WEBKIT_LOAD_COMMITTED) g_object_set_data(v, "pw-aid-line", nullptr);
        }), nullptr);
        g_object_set_data(view, "pw-aid-hooked", view);
    }
    g_object_set_data(view, "pw-aid-line", on ? view : nullptr);
    reading_line_run(view, reading_aids::line_script(on));
}

}  // namespace horeyeus
