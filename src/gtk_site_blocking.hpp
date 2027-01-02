#pragma once
// Blocking off for one site (by roman a. s. arco): which filter and cookie banner sheet a view needs and, on Linux,
// putting them there. The page in the tab decides, never a frame inside it. Isolated and Tor tabs always keep both.
// All calls run on the GTK main thread.

#include <string>

namespace horeyeus::gtk_blocking {

// The filter list belongs on a view when there is one, unless the user switched blocking off for the page's site.
// Stored choices do not count in an isolated or Tor tab.
inline bool wants_filter(bool have_filter, bool private_tab, bool blocking_off) {
    return have_filter && (private_tab || !blocking_off);
}

// The same rule for the sheet that hides cookie banners, when the setting for it is on.
inline bool wants_sheet(bool hide_banners, bool private_tab, bool blocking_off) {
    return hide_banners && (private_tab || !blocking_off);
}

// The switch "Block ads and trackers on this site": `blocker_on` is the setting, `site` the host of the page shown
// (empty for PEROW's own pages and anything else that is no website). `text` stands under the switch.
struct SiteSwitch {
    bool shown, on, enabled;
    const char* text;
};

inline SiteSwitch site_switch(bool blocker_on, const std::string& site, bool private_tab, bool blocking_off) {
    return {blocker_on && !site.empty(), wants_filter(true, private_tab, blocking_off), !private_tab,
            private_tab ? "Always on in isolated and Tor tabs." : "Cookie blocking and permissions stay as they are."};
}

}  // namespace horeyeus::gtk_blocking

#if defined(__linux__)

#include "app_alive.hpp"
#include "cookie_banners.hpp"
#include "gtk_webkit_abi.hpp"
#include "site_prefs.hpp"

#include <dlfcn.h>
#include <cstdint>

namespace horeyeus::gtk_blocking {

// The compiled filters every filtered view gets. An exception works only inside its own filter, so ads and trackers
// are two; the user's own list is `ads`.
struct FilterSet {
    WebKitUserContentFilter *ads = nullptr, *trackers = nullptr;
    unsigned revision = 0;  // goes up with every change of the two: a new filter may have an old one's address

    explicit operator bool() const { return ads || trackers; }

    void add_to(WebKitUserContentManager* manager) const {
        if (ads) webkit_user_content_manager_add_filter(manager, ads);
        if (trackers) webkit_user_content_manager_add_filter(manager, trackers);
    }

    using RemoveFn = void (*)(WebKitUserContentManager*, WebKitUserContentFilter*);
    static RemoveFn remover() {
        static const auto remove = reinterpret_cast<RemoveFn>(dlsym(RTLD_DEFAULT, "webkit_user_content_manager_remove_filter"));
        return remove;
    }

    void remove_from(WebKitUserContentManager* manager) const {
        const RemoveFn remove = remover();
        if (!remove) return;
        if (ads) remove(manager, ads);
        if (trackers) remove(manager, trackers);
    }

    // Lets go of both.
    void clear() {
        if (ads) webkit_user_content_filter_unref(ads);
        if (trackers) webkit_user_content_filter_unref(trackers);
        ads = trackers = nullptr;
    }
};

// Kept on a view: where its filter and sheet go, and the site of the page it shows. `filter`, `prefs` and `hide_banners`
// (the setting) point to objects that live as long as the program; the content manager is held by the view itself.
struct ViewState {
    WebKitUserContentManager* manager = nullptr;
    const FilterSet* filter = nullptr;
    const SitePrefs* prefs = nullptr;
    const bool* hide_banners = nullptr;
    bool private_tab = false;
    std::string host;
};

inline constexpr const char* kViewKey = "pw-site-blocking";

inline ViewState* state_of(WebKitWebView* view) { return static_cast<ViewState*>(g_object_get_data(view, kViewKey)); }

// What apply() did last to a manager's filters, so that it does nothing when nothing is different.
inline constexpr const char* kAppliedKey = "pw-site-blocking-applied";

// The manager's filters were all replaced.
inline void forget(WebKitUserContentManager* manager) { g_object_set_data(manager, kAppliedKey, nullptr); }

// True when the manager's filters were changed.
inline bool apply(const ViewState& s) {
    const bool off = s.prefs->blocking_off(s.host);
    cookie_banners::apply(s.manager, wants_sheet(*s.hide_banners, s.private_tab, off));
    const FilterSet& filter = *s.filter;
    if (!FilterSet::remover() || !filter) return false;
    const bool want = wants_filter(true, s.private_tab, off);
    const std::uintptr_t mark = static_cast<std::uintptr_t>(filter.revision) * 2 + (want ? 2 : 1);
    if (reinterpret_cast<std::uintptr_t>(g_object_get_data(s.manager, kAppliedKey)) == mark) return false;
    filter.remove_from(s.manager);  // so that it is never added twice
    if (want) filter.add_to(s.manager);
    g_object_set_data(s.manager, kAppliedKey, reinterpret_cast<gpointer>(mark));
    return true;
}

// Puts the view's filter and sheet right again, after the filter was added everywhere or a choice changed. A view without
// a page yet keeps what it has.
inline bool sync(WebKitWebView* view, bool private_tab) {
    ViewState* s = state_of(view);
    if (!s) return false;
    s->private_tab = private_tab;
    return apply(*s);
}

// A pop-up window: `blocking_off` is the choice for the site that opened it, which counts for the whole life of the window.
inline void dress_popup(WebKitWebView* popup, const FilterSet& filter, bool hide_banners, bool private_tab, bool blocking_off) {
    using ManagerFn = WebKitUserContentManager* (*)(WebKitWebView*);
    static const auto manager_of = reinterpret_cast<ManagerFn>(dlsym(RTLD_DEFAULT, "webkit_web_view_get_user_content_manager"));
    WebKitUserContentManager* manager = manager_of ? manager_of(popup) : nullptr;
    if (!manager) return;
    cookie_banners::apply(manager, wants_sheet(hide_banners, private_tab, blocking_off));
    if (wants_filter(static_cast<bool>(filter), private_tab, blocking_off)) filter.add_to(manager);
}

// A page taken from the back/forward cache has no response, and a load can end without replacing the page: then the
// address the view shows says which page it is.
inline void on_view_load_changed(WebKitWebView* view, WebKitLoadEvent event, gpointer) {
    if (event != WEBKIT_LOAD_COMMITTED && event != WEBKIT_LOAD_FINISHED) return;
    if (!app_alive_flag() || !app_alive_flag()->load()) return;
    ViewState* s = state_of(view);
    if (!s) return;
    const gchar* uri = webkit_web_view_get_uri(view);
    s->host = SitePrefs::host_of(uri ? uri : "");
    apply(*s);
}

// The response for a tab's main frame: the change already counts for the parts of the page that follows.
inline void on_page_response(WebKitWebView* view, WebKitResponsePolicyDecision* decision, WebKitUserContentManager* manager,
                             const FilterSet* filter, const SitePrefs* prefs, const bool* hide_banners,
                             bool private_tab) {
    using MainFn = gboolean (*)(WebKitResponsePolicyDecision*);
    using ResponseFn = void* (*)(WebKitResponsePolicyDecision*);
    using UriFn = const gchar* (*)(void*);
    static const auto is_main = reinterpret_cast<MainFn>(dlsym(RTLD_DEFAULT, "webkit_response_policy_decision_is_main_frame_main_resource"));
    static const auto response_of = reinterpret_cast<ResponseFn>(dlsym(RTLD_DEFAULT, "webkit_response_policy_decision_get_response"));
    static const auto uri_of = reinterpret_cast<UriFn>(dlsym(RTLD_DEFAULT, "webkit_uri_response_get_uri"));
    if (!manager || !is_main || !response_of || !uri_of || !is_main(decision)) return;
    void* response = response_of(decision);
    const gchar* uri = response ? uri_of(response) : nullptr;
    ViewState* s = state_of(view);
    if (!s) {
        s = new ViewState;
        g_object_set_data_full(view, kViewKey, s, +[](gpointer p) { delete static_cast<ViewState*>(p); });
        horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(on_view_load_changed), nullptr);
    }
    s->manager = manager;
    s->filter = filter;
    s->prefs = prefs;
    s->hide_banners = hide_banners;
    s->private_tab = private_tab;
    s->host = SitePrefs::host_of(uri ? uri : "");
    apply(*s);
}

}  // namespace horeyeus::gtk_blocking

#endif
