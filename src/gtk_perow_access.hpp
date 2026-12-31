// The Linux side of perow_access.hpp (by roman a. s. arco): what each view shows and what the browser loads itself,
// kept on the view. Included by browser_ui.cpp and by the gtk_*.hpp files that load an address.
#pragma once

#include "gtk_webkit_abi.hpp"
#include "perow_access.hpp"

#include <string>

namespace horeyeus::gtk_perow_access {

// "pw-perow-committed": the page shown. "pw-perow-ours": it is one of our own under a web address.
// "pw-perow-writing": such a page is being loaded. "pw-perow-own": the host of the perow:// address the browser is
// loading itself. "pw-perow-ok": the perow:// address of the last navigation that was allowed.
// "pw-perow-asked": the perow:// address of the last navigation the engine asked about, allowed or not.
// "pw-perow-starting": that address while the page itself is loading it.
inline std::string text(WebKitWebView* view, const char* key) {
    const auto* value = static_cast<const std::string*>(g_object_get_data(view, key));
    return value ? *value : std::string();
}

inline void set_text(WebKitWebView* view, const char* key, const std::string& value) {
    g_object_set_data_full(view, key, new std::string(value), +[](gpointer p) { delete static_cast<std::string*>(p); });
}

inline bool flag(WebKitWebView* view, const char* key) { return g_object_get_data(view, key) != nullptr; }
inline void set_flag(WebKitWebView* view, const char* key, bool on) { g_object_set_data(view, key, on ? view : nullptr); }

// A page was committed. The address is taken from the loaded page, not from the view: that may already name the next one.
inline void on_committed(WebKitWebView* view) {
    WebKitWebResource* resource = webkit_web_view_get_main_resource(view);
    WebKitURIResponse* response = resource ? webkit_web_resource_get_response(resource) : nullptr;
    const gchar* uri = resource ? webkit_web_resource_get_uri(resource) : nullptr;
    if (!uri) uri = webkit_web_view_get_uri(view);
    const unsigned status = response ? webkit_uri_response_get_status_code(response) : 0;
    const std::string committed = perow_access::committed_address(uri ? uri : "", status);
    const bool ours = response && perow_access::own_page(committed, flag(view, "pw-perow-writing"), status);
    set_flag(view, "pw-perow-writing", false);
    set_text(view, "pw-perow-committed", committed);
    set_flag(view, "pw-perow-ours", ours);
}

// Once for every view that can ask for perow://, before any other handler of the view.
inline void watch(WebKitWebView* view) {
    horeyeus_signal_connect(view, "decide-policy", reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitPolicyDecision* decision,
                                                                                  WebKitPolicyDecisionType type, gpointer) -> gboolean {
        if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) return 0;
        WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(
            reinterpret_cast<WebKitNavigationPolicyDecision*>(decision));
        WebKitURIRequest* request = action ? webkit_navigation_action_get_request(action) : nullptr;
        const gchar* uri = request ? webkit_uri_request_get_uri(request) : nullptr;
        if (uri && perow_access::is_internal(uri)) set_text(v, "pw-perow-asked", perow_access::without_fragment(uri));
        return 0;  // only noted here: the view's own handler decides
    }), nullptr);
    horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent event, gpointer) {
        if (event == WEBKIT_LOAD_STARTED) {
            set_text(v, "pw-perow-starting", text(v, "pw-perow-asked"));
            return;
        }
        if (event == WEBKIT_LOAD_COMMITTED) on_committed(v);
        if (event == WEBKIT_LOAD_COMMITTED || event == WEBKIT_LOAD_FINISHED) set_text(v, "pw-perow-starting", "");
    }), nullptr);
}

inline std::string committed(WebKitWebView* view) { return text(view, "pw-perow-committed"); }

// The view shows a perow:// page or one of our own: its links and windows are the user's.
inline bool shows_ours(WebKitWebView* view) {
    return flag(view, "pw-perow-ours") || perow_access::is_internal(committed(view));
}

// A pop-up view starts with what its opener shows.
inline void inherit(WebKitWebView* popup, WebKitWebView* opener) { set_text(popup, "pw-perow-committed", committed(opener)); }

// The browser is about to load this address by its own choice (never for an address a web page asked for).
inline void loading(WebKitWebView* view, const std::string& url) {
    if (perow_access::is_internal(url)) set_text(view, "pw-perow-own", perow_access::host_of(url));
}

// Instead of webkit_web_view_load_html, for a page of our own under the address of the website (or file) it stands for.
inline void load_html(WebKitWebView* view, const char* html, const char* address) {
    set_flag(view, "pw-perow-writing", true);
    webkit_web_view_load_html(view, perow_access::for_web_address(html).c_str(), address);
}

// Pass: nothing to do with perow://, or allowed. Refuse: stop it. PageLink: a link on one of our own pages under a web
// address; stop it and load perow_access::linked_address() instead.
enum class Step { Pass, Refuse, PageLink };

// decide-policy, a navigation or a new window.
inline Step navigation(WebKitWebView* view, WebKitNavigationAction* action, const std::string& uri, bool new_window) {
    if (perow_access::is_page_link(uri))
        return flag(view, "pw-perow-ours") && webkit_navigation_action_is_user_gesture(action) ? Step::PageLink : Step::Refuse;
    if (!perow_access::is_internal(uri)) return Step::Pass;
    bool by_browser = false;
    if (!new_window && !webkit_navigation_action_is_redirect(action)) {
        const WebKitNavigationType type = webkit_navigation_action_get_navigation_type(action);
        const std::string own = text(view, "pw-perow-own");
        const bool loaded = !own.empty() && own == perow_access::host_of(uri);
        if (loaded) set_text(view, "pw-perow-own", "");
        by_browser = loaded || type == WEBKIT_NAVIGATION_TYPE_BACK_FORWARD || type == WEBKIT_NAVIGATION_TYPE_RELOAD;
    }
    if (!perow_access::may_answer({committed(view), flag(view, "pw-perow-ours"), true, by_browser})) return Step::Refuse;
    if (!new_window) set_text(view, "pw-perow-ok", perow_access::without_fragment(uri));
    return Step::Pass;
}

// The "create" signal of the view that opens the window.
inline Step new_window(WebKitWebView* opener, const std::string& uri) {
    if (perow_access::is_page_link(uri)) return flag(opener, "pw-perow-ours") ? Step::PageLink : Step::Refuse;
    return perow_access::is_internal(uri) && !shows_ours(opener) ? Step::Refuse : Step::Pass;
}

struct Asked {
    bool answer = false;
    bool main_frame = false;
};

// The scheme handler: the engine does not say which frame asks (perow_access::is_the_page).
inline Asked asked(WebKitWebView* view, const std::string& uri) {
    Asked a;
    if (!view) return a;
    const gchar* shown = webkit_web_view_get_uri(view);
    const std::string bare = perow_access::without_fragment(uri), own = text(view, "pw-perow-own");
    a.main_frame = perow_access::is_the_page(shown ? shown : "", text(view, "pw-perow-starting"), uri);
    const bool by_browser = text(view, "pw-perow-ok") == bare || (!own.empty() && own == perow_access::host_of(uri));
    a.answer = perow_access::may_answer({committed(view), flag(view, "pw-perow-ours"), a.main_frame, by_browser}) &&
               (a.main_frame || perow_access::may_be_part(uri));
    return a;
}

}  // namespace horeyeus::gtk_perow_access
