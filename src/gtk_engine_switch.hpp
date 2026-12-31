#pragma once
// A WebKit engine feature (2.42+) switched per view, with the functions looked up at run time, and the pop-up windows a
// changed switch must reach too. Included by browser_ui.cpp only (Linux).

#include "gtk_webkit_abi.hpp"

#include <algorithm>
#include <cstring>
#include <dlfcn.h>
#include <vector>

namespace horeyeus {

// False: the feature is missing in this WebKitGTK (nothing is changed).
inline bool engine_switch(WebKitSettings* settings, const char* feature, bool on) {
    using List = void*;
    static const auto all = reinterpret_cast<List (*)()>(dlsym(RTLD_DEFAULT, "webkit_settings_get_all_features"));
    static const auto length = reinterpret_cast<size_t (*)(List)>(dlsym(RTLD_DEFAULT, "webkit_feature_list_get_length"));
    static const auto at = reinterpret_cast<void* (*)(List, size_t)>(dlsym(RTLD_DEFAULT, "webkit_feature_list_get"));
    static const auto name = reinterpret_cast<const char* (*)(void*)>(dlsym(RTLD_DEFAULT, "webkit_feature_get_identifier"));
    static const auto set = reinterpret_cast<void (*)(WebKitSettings*, void*, gboolean)>(
        dlsym(RTLD_DEFAULT, "webkit_settings_set_feature_enabled"));
    if (!settings || !feature || !all || !length || !at || !name || !set) return false;
    static const List features = all();
    for (size_t i = 0; i < length(features); ++i) {
        void* found = at(features, i);
        if (std::strcmp(name(found), feature) != 0) continue;
        set(settings, found, on ? 1 : 0);
        return true;
    }
    return false;
}

// Pop-up windows are not in the tab list. A view stays listed until it is destroyed.
inline std::vector<WebKitWebView*>& engine_popups() {
    static std::vector<WebKitWebView*> views;
    return views;
}

inline void follow_popup(WebKitWebView* view) {
    engine_popups().push_back(view);
    horeyeus_signal_connect(view, "destroy", reinterpret_cast<GCallback>(+[](WebKitWebView* gone, gpointer) {
        auto& views = engine_popups();
        views.erase(std::remove(views.begin(), views.end(), gone), views.end());
    }), nullptr);
}

}  // namespace horeyeus
