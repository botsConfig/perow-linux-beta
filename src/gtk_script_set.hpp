#pragma once
// script_set.hpp on WebKitGTK (by roman a. s. arco): the fingerprint kept on a content manager, and the WebKit
// objects of a set. GTK main thread only.

#include "script_set.hpp"

#if defined(__linux__)
#include "gtk_webkit_abi.hpp"

#include <unordered_map>

namespace horeyeus::gtk_script_set {

inline constexpr const char* kKept = "pw-script-set";

// The manager no longer holds what was kept for it.
inline void drop(WebKitUserContentManager* manager) { g_object_set_data(manager, kKept, nullptr); }

// True when the manager holds something else than `set` (or nothing is kept); `set` is kept from now on.
inline bool take(WebKitUserContentManager* manager, const script_set::Set& set) {
    const std::uint64_t now = script_set::fingerprint(set);
    const auto* kept = static_cast<const std::uint64_t*>(g_object_get_data(manager, kKept));
    if (kept && *kept == now) return false;
    g_object_set_data_full(manager, kKept, new std::uint64_t(now),
                           +[](gpointer p) { delete static_cast<std::uint64_t*>(p); });
    return true;
}

// One WebKit object per script, shared by every manager that holds it.
class Objects {
public:
    Objects() = default;
    Objects(const Objects&) = delete;
    Objects& operator=(const Objects&) = delete;
    ~Objects() {
        for (const auto& [hash, script] : made_) webkit_user_script_unref(script);
    }

    void add_to(WebKitUserContentManager* manager, const script_set::Set& set) {
        for (const script_set::Ref& r : set.scripts) {
            WebKitUserScript*& made = made_[r->hash];
            if (!made) made = create(r->script);
            webkit_user_content_manager_add_script(manager, made);
        }
    }

private:
    static WebKitUserScript* create(const script_set::Script& s) {
        std::vector<const gchar*> allow, block;
        for (const std::string& p : s.allow) allow.push_back(p.c_str());
        for (const std::string& p : s.block) block.push_back(p.c_str());
        allow.push_back(nullptr);
        block.push_back(nullptr);
        const auto frames = s.all_frames ? WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES : WEBKIT_USER_CONTENT_INJECT_TOP_FRAME;
        const auto time = s.at_end ? WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END : WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START;
        const gchar* const* allowed = s.allow.empty() ? nullptr : allow.data();
        const gchar* const* blocked = s.block.empty() ? nullptr : block.data();
        if (!s.world.empty())
            return webkit_user_script_new_for_world(s.source.c_str(), frames, time, s.world.c_str(), allowed, blocked);
        return webkit_user_script_new(s.source.c_str(), frames, time, allowed, blocked);
    }

    std::unordered_map<std::uint64_t, WebKitUserScript*> made_;
};

}  // namespace horeyeus::gtk_script_set
#endif
