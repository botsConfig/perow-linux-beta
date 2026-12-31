#pragma once
// Blocking off for one site (by roman a. s. arco): which filter and cookie banner sheet a view needs and, on Linux,
// putting them there. The page in the tab decides, never a frame inside it. Isolated and Tor tabs always keep both.
// All calls run on the GTK main thread.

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

}  // namespace horeyeus::gtk_blocking

#if defined(__linux__)

#include "app_alive.hpp"
#include "cookie_banners.hpp"
#include "gtk_webkit_abi.hpp"
#include "site_prefs.hpp"

#include <dlfcn.h>
#include <string>

namespace horeyeus::gtk_blocking {

// Kept on a view: where its filter and sheet go, and the site of the page it shows. `filter`, `prefs` and `hide_banners`
// (the setting) point to objects that live as long as the program; the content manager is held by the view itself.
struct ViewState {
    WebKitUserContentManager* manager = nullptr;
    WebKitUserContentFilter* const* filter = nullptr;
    const SitePrefs* prefs = nullptr;
    const bool* hide_banners = nullptr;
    bool private_tab = false;
    std::string host;
};

inline constexpr const char* kViewKey = "pw-site-blocking";

inline ViewState* state_of(WebKitWebView* view) { return static_cast<ViewState*>(g_object_get_data(view, kViewKey)); }

inline void apply(const ViewState& s) {
    using RemoveFn = void (*)(WebKitUserContentManager*, WebKitUserContentFilter*);
    static const auto remove = reinterpret_cast<RemoveFn>(dlsym(RTLD_DEFAULT, "webkit_user_content_manager_remove_filter"));
    const bool off = s.prefs->blocking_off(s.host);
    cookie_banners::apply(s.manager, wants_sheet(*s.hide_banners, s.private_tab, off));
    WebKitUserContentFilter* filter = *s.filter;
    if (!remove || !filter) return;
    remove(s.manager, filter);  // so that it is never added twice
    if (wants_filter(true, s.private_tab, off)) webkit_user_content_manager_add_filter(s.manager, filter);
}

// Puts the view's filter and sheet right again, after the filter was added everywhere or a choice changed. A view without
// a page yet keeps what it has.
inline void sync(WebKitWebView* view, bool private_tab) {
    ViewState* s = state_of(view);
    if (!s) return;
    s->private_tab = private_tab;
    apply(*s);
}

// A pop-up window: `blocking_off` is the choice for the site that opened it, which counts for the whole life of the window.
inline void dress_popup(WebKitWebView* popup, WebKitUserContentFilter* filter, bool hide_banners, bool private_tab, bool blocking_off) {
    using ManagerFn = WebKitUserContentManager* (*)(WebKitWebView*);
    static const auto manager_of = reinterpret_cast<ManagerFn>(dlsym(RTLD_DEFAULT, "webkit_web_view_get_user_content_manager"));
    WebKitUserContentManager* manager = manager_of ? manager_of(popup) : nullptr;
    if (!manager) return;
    cookie_banners::apply(manager, wants_sheet(hide_banners, private_tab, blocking_off));
    if (wants_filter(filter != nullptr, private_tab, blocking_off)) webkit_user_content_manager_add_filter(manager, filter);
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
                             WebKitUserContentFilter* const* filter, const SitePrefs* prefs, const bool* hide_banners,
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
