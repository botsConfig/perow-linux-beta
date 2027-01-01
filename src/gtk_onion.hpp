#pragma once
// No .onion name is looked up past Tor on Linux, also not for a frame, picture or script of a page (onion_rule.hpp):
// a WebKit content filter for every content manager whose pages do not go through Tor. GTK main thread only.

#include "app_alive.hpp"
#include "gtk_webkit_abi.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace horeyeus::gtk_onion {

// The user name, port and the dot at the end of a name all stand before the first "/".
inline constexpr const char* kRules =
    R"([{"trigger":{"url-filter":"^[a-z]+://[^/]*\\.onion[:/]"},"action":{"type":"block"}},)"
    R"({"trigger":{"url-filter":"^[a-z]+://[^/]*\\.onion\\.[:/]"},"action":{"type":"block"}}])";

struct State {
    WebKitUserContentFilter* filter = nullptr;
    std::vector<WebKitUserContentManager*> waiting;  // asked for before the filter was compiled
};
inline State& state() { static State s; return s; }

inline void attach(WebKitUserContentManager* manager) {
    State& s = state();
    if (s.filter) { webkit_user_content_manager_add_filter(manager, s.filter); return; }
    if (std::find(s.waiting.begin(), s.waiting.end(), manager) != s.waiting.end()) return;
    g_object_ref(manager);
    s.waiting.push_back(manager);
}

// A manager whose pages go through Tor from now on does not get the filter.
inline void forget(WebKitUserContentManager* manager) {
    State& s = state();
    const auto at = std::find(s.waiting.begin(), s.waiting.end(), manager);
    if (at == s.waiting.end()) return;
    g_object_unref(*at);
    s.waiting.erase(at);
}

// Once, at the start. `dir`: where WebKit keeps the compiled rules.
inline void load(const std::string& dir) {
    WebKitUserContentFilterStore* store = webkit_user_content_filter_store_new(dir.c_str());
    GBytes* bytes = g_bytes_new(kRules, std::strlen(kRules));
    webkit_user_content_filter_store_save(store, "perow-onion", bytes, nullptr,
        +[](GObject*, GAsyncResult* res, gpointer data) {
            GError* err = nullptr;
            WebKitUserContentFilter* filter = webkit_user_content_filter_store_save_finish(
                static_cast<WebKitUserContentFilterStore*>(data), res, &err);
            if (err) g_error_free(err);
            if (!filter || !app_alive_flag() || !app_alive_flag()->load()) return;
            State& s = state();
            s.filter = filter;
            for (auto* manager : s.waiting) {
                webkit_user_content_manager_add_filter(manager, filter);
                g_object_unref(manager);
            }
            s.waiting.clear();
        }, store);
    g_bytes_unref(bytes);
}

}  // namespace horeyeus::gtk_onion
