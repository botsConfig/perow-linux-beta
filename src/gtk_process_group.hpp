#pragma once
// Which views share a web process (by roman a. s. arco). A view made from a "related-view" runs in the process of its
// opener; the two carry the same number under "pw-proc". GTK thread only.

#include "gtk_webkit_abi.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace horeyeus::process_group {

inline constexpr const char* kKey = "pw-proc";

// The views with a number that still exist.
inline std::vector<WebKitWebView*>& members() {
    static std::vector<WebKitWebView*> list;
    return list;
}

inline void forget(GtkWidget* widget, gpointer) {
    auto& list = members();
    list.erase(std::remove(list.begin(), list.end(), reinterpret_cast<WebKitWebView*>(widget)), list.end());
}

inline void remember(WebKitWebView* view) {
    auto& list = members();
    if (std::find(list.begin(), list.end(), view) != list.end()) return;
    list.push_back(view);
    horeyeus_signal_connect(view, "destroy", reinterpret_cast<GCallback>(forget), nullptr);
}

// `view` was made to share the process of `opener`.
inline void join(WebKitWebView* view, WebKitWebView* opener) {
    static intptr_t last = 0;
    void* group = g_object_get_data(opener, kKey);
    if (!group) {
        group = reinterpret_cast<void*>(++last);
        g_object_set_data(opener, kKey, group);
    }
    g_object_set_data(view, kKey, group);
    remember(opener);
    remember(view);
}

// Does another view that still exists use the process of this one?
inline bool shared(WebKitWebView* view) {
    void* group = g_object_get_data(view, kKey);
    if (!group) return false;
    for (WebKitWebView* v : members())
        if (v != view && g_object_get_data(v, kKey) == group) return true;
    return false;
}

}  // namespace horeyeus::process_group
