#pragma once
// HTTPS-only mode, the Linux side (by roman a. s. arco): WebKit's "HTTPSByDefault" feature is switched per view and per
// navigation, the http address asked for is kept on the view, and the mode's page with its "Continue" link is shown when
// there is no secure version. A page over http that was not allowed is refused when its response arrives, so the mode
// holds without the WebKit feature too. All calls run on the GTK main thread.

#include "app_alive.hpp"
#include "gtk_perow_access.hpp"
#include "gtk_webkit_abi.hpp"
#include "https_only_api.hpp"
#include "navigation.hpp"
#include "page_finish.hpp"
#include "tor_proxy.hpp"
#include "ui_save.hpp"

#include <dlfcn.h>

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <utility>

namespace horeyeus::gtk_https_only {

// "Continue without protection": only a real click, only on a page of the browser's own (pw-error-page 2), and only to
// exactly the address that page offers.
inline bool offer_accepted(std::intptr_t mark, bool gesture, const std::string& uri, const std::string& offered) {
    return mark == 2 && gesture && !offered.empty() && uri == offered;
}

// The host of an http address as applies() looks it up: lower case, no port, no dot at the end.
inline std::string host_key(const std::string& http_url) {
    if (http_url.size() < 8) return {};
    std::string host = http_url.substr(7, http_url.find_first_of("/?#\\", 7) - 7);
    host.erase(0, host.rfind('@') + 1);
    const size_t close = host.find(']');  // an IPv6 address keeps its brackets
    const size_t colon = close == std::string::npos ? host.rfind(':') : host.find(':', close);
    if (colon != std::string::npos) host.resize(colon);
    for (char& c : host) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    while (!host.empty() && host.back() == '.') host.pop_back();
    return host;
}

// Hosts that "Continue" opened until PEROW closes (memory only). Isolated and Tor tabs keep their own set on the view.
inline https_only::Hosts& session_hosts() {
    static https_only::Hosts hosts;
    return hosts;
}

inline https_only::Hosts& allowed_hosts(WebKitWebView* view, bool private_tab) {
    if (!private_tab) return session_hosts();
    auto* own = static_cast<https_only::Hosts*>(g_object_get_data(view, "pw-https-allowed"));
    if (!own) {
        own = new https_only::Hosts;
        g_object_set_data_full(view, "pw-https-allowed", own, +[](gpointer p) { delete static_cast<https_only::Hosts*>(p); });
    }
    return *own;
}

// The strings kept on a view: pw-https-from (the http address asked for) and pw-https-offer (the one "Continue" opens).
inline std::string view_text(WebKitWebView* view, const char* key) {
    const auto* text = static_cast<const std::string*>(g_object_get_data(view, key));
    return text ? *text : std::string();
}

inline void set_view_text(WebKitWebView* view, const char* key, const std::string& value) {
    g_object_set_data_full(view, key, new std::string(value), +[](gpointer p) { delete static_cast<std::string*>(p); });
}

inline std::intptr_t error_mark(WebKitWebView* view) {
    return reinterpret_cast<std::intptr_t>(g_object_get_data(view, "pw-error-page"));
}

inline bool is_secure_form_of(const std::string& https_url, const std::string& asked) {
    const std::string secure = https_only::secure_form(asked);
    return !secure.empty() && secure.substr(0, secure.find('#')) == https_url.substr(0, https_url.find('#'));
}

// Switches WebKit's own upgrade for this view. A view that never had it on is left as WebKit made it.
inline void set_upgrade(WebKitWebView* view, bool on) {
    if (on == (g_object_get_data(view, "pw-https-upgrade") != nullptr)) return;
    using AllFn = void* (*)();
    using FindFn = void* (*)(void*, const char*);
    using SetFn = void (*)(WebKitSettings*, void*, gboolean);
    static const auto all = reinterpret_cast<AllFn>(dlsym(RTLD_DEFAULT, "webkit_settings_get_all_features"));
    static const auto find = reinterpret_cast<FindFn>(dlsym(RTLD_DEFAULT, "webkit_feature_list_find"));
    static const auto set = reinterpret_cast<SetFn>(dlsym(RTLD_DEFAULT, "webkit_settings_set_feature_enabled"));
    static void* const feature = all && find ? find(all(), "HTTPSByDefault") : nullptr;  // the list stays for good
    WebKitSettings* settings = webkit_web_view_get_settings(view);
    if (!feature || !set || !settings) return;  // refuse_response() still keeps http pages out
    set(settings, feature, on ? 1 : 0);
    g_object_set_data(view, "pw-https-upgrade", reinterpret_cast<gpointer>(static_cast<std::intptr_t>(on ? 1 : 0)));
}

// A page that really loaded ends the attempt: a later failure of its https address is a plain error.
inline void watch(WebKitWebView* view) {
    if (g_object_get_data(view, "pw-https-watch")) return;
    g_object_set_data(view, "pw-https-watch", reinterpret_cast<gpointer>(static_cast<std::intptr_t>(1)));
    horeyeus_signal_connect(view, "load-changed",
                            reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent event, gpointer) {
        if (event != WEBKIT_LOAD_COMMITTED || error_mark(v) == 2) return;
        g_object_set_data(v, "pw-https-from", nullptr);
        g_object_set_data(v, "pw-https-offer", nullptr);
    }), nullptr);
}

// An http address that is about to load.
inline void ask(WebKitWebView* view, const UserConfig& cfg, bool private_tab, const std::string& http_url) {
    const bool secure = https_only::applies(cfg, http_url, allowed_hosts(view, private_tab), private_tab);
    if (secure) {
        watch(view);
        set_view_text(view, "pw-https-from", http_url);
    }
    set_upgrade(view, secure);
}

// A navigation of a view (decide-policy). Returns the host "Continue" has just allowed, "" otherwise.
inline std::string on_navigation(WebKitWebView* view, const UserConfig& cfg, bool private_tab,
                                 WebKitNavigationAction* action, const std::string& uri) {
    if (https_only::secure_form(uri).empty()) {  // not http
        // The https address of the last attempt, opened by the user himself: it gets no way to http. Redirects,
        // reloads and the loading of the mode's own page (mark 1) are not that.
        using RedirectFn = gboolean (*)(WebKitNavigationAction*);
        static const auto is_redirect = reinterpret_cast<RedirectFn>(dlsym(RTLD_DEFAULT, "webkit_navigation_action_is_redirect"));
        if (is_secure_form_of(uri, view_text(view, "pw-https-from")) && error_mark(view) != 1 &&
            !(is_redirect && is_redirect(action)) &&
            webkit_navigation_action_get_navigation_type(action) != WEBKIT_NAVIGATION_TYPE_RELOAD)
            g_object_set_data(view, "pw-https-from", nullptr);
        return "";
    }
    if (offer_accepted(error_mark(view), webkit_navigation_action_is_user_gesture(action) != 0, uri,
                       view_text(view, "pw-https-offer"))) {
        const std::string host = host_key(uri);
        allowed_hosts(view, private_tab).insert(host);
        g_object_set_data(view, "pw-https-from", nullptr);
        g_object_set_data(view, "pw-https-offer", nullptr);
        set_upgrade(view, false);
        return host;
    }
    ask(view, cfg, private_tab, uri);
    return "";
}

inline void show_page(WebKitWebView* view, const UserConfig& cfg, const std::string& http_url) {
    watch(view);
    set_view_text(view, "pw-https-from", http_url);
    set_view_text(view, "pw-https-offer", http_url);
    g_object_set_data(view, "pw-error-page", reinterpret_cast<gpointer>(static_cast<std::intptr_t>(1)));  // 2 once it commits
    gtk_perow_access::load_html(view, finish_builtin_page(https_only::page_html(cfg, http_url), cfg, false).c_str(),
                                https_only::secure_form(http_url).c_str());
}

// load-failed: true when the mode's page replaces the error page. tor_proxy is the proxy of a Tor tab ("" otherwise):
// while nothing listens there, the failure is Tor's and not the website's.
inline bool show_if_no_secure_version(WebKitWebView* view, const UserConfig& cfg, bool private_tab, const std::string& tor_proxy,
                                      const std::string& failing_uri, const GError* error) {
    const std::string domain = error ? g_quark_to_string(error->domain) : "";
    const std::string message = error && error->message ? error->message : "";
    const int code = error ? error->code : 0;
    std::string asked = view_text(view, "pw-https-from");
    // An address typed without a scheme, which PEROW made https itself, is asked about on this page too.
    if (!is_secure_form_of(failing_uri, asked) && view_text(view, "pw-https-chosen") == failing_uri)
        asked = http_fallback_for(failing_uri, domain, code, false, message).value_or("");
    const bool proxy_up = tor_proxy.empty() ||
                          TorManager::is_local_port_open(std::atoi(tor_proxy.c_str() + tor_proxy.rfind(':') + 1));
    if (!proxy_up || !is_secure_form_of(failing_uri, asked) ||
        !https_only::applies(cfg, asked, allowed_hosts(view, private_tab), private_tab) ||
        !https_only::no_secure_version(domain, code, message)) {
        g_object_set_data(view, "pw-https-offer", nullptr);
        return false;
    }
    show_page(view, cfg, asked);
    return true;
}

// The second check (decide-policy, RESPONSE): a main page over http that was not allowed is not shown.
inline bool refuse_response(WebKitWebView* view, const UserConfig& cfg, bool private_tab,
                            WebKitResponsePolicyDecision* response) {
    using RequestFn = WebKitURIRequest* (*)(WebKitResponsePolicyDecision*);
    using MainFn = gboolean (*)(WebKitResponsePolicyDecision*);
    static const auto request_of = reinterpret_cast<RequestFn>(dlsym(RTLD_DEFAULT, "webkit_response_policy_decision_get_request"));
    static const auto is_main = reinterpret_cast<MainFn>(
        dlsym(RTLD_DEFAULT, "webkit_response_policy_decision_is_main_frame_main_resource"));
    WebKitURIRequest* request = request_of ? request_of(response) : nullptr;
    const gchar* uri_c = request ? webkit_uri_request_get_uri(request) : nullptr;
    if (!uri_c) return false;
    const std::string uri = uri_c;
    if (https_only::secure_form(uri).empty() ||
        !https_only::applies(cfg, uri, allowed_hosts(view, private_tab), private_tab))
        return false;
    const gchar* shown = webkit_web_view_get_uri(view);
    if (is_main ? !is_main(response) : !(shown && uri == shown)) return false;
    webkit_policy_decision_ignore(reinterpret_cast<WebKitPolicyDecision*>(response));
    show_page(view, cfg, uri);
    return true;
}

// The toast after "Continue". "Always" stores the host; isolated and Tor tabs store nothing.
template <class App>
void announce(App* app, UserConfig& cfg, const std::string& host, bool private_tab) {
    const std::string text = https_only::unprotected_notice(host, private_tab);
    if (private_tab) {
        app->show_status_toast(text);
        return;
    }
    app->show_status_toast_action(text, "Always", [app, &cfg, host]() {
        if (!https_only::remember(cfg, host)) {
            app->show_status_toast("Not saved: the list of sites without protection is full.");
            return;
        }
        cfg.save();
        session_hosts().erase(host);  // the stored list counts now, so "Remove" in Settings does too
    });
}

// A pop-up window is not a tab of the browser, so it gets its own handlers for the same checks.
struct Popup {
    UserConfig* cfg;
    bool private_tab;
    std::string tor_proxy;
    std::function<void(const std::string&)> allowed;  // "Continue" allowed this host
};

inline void watch_popup(WebKitWebView* view, UserConfig& cfg, bool private_tab, const std::string& tor_proxy,
                        const std::string& first_url, std::function<void(const std::string&)> allowed) {
    auto* popup = new Popup{&cfg, private_tab, tor_proxy, std::move(allowed)};
    g_object_set_data_full(view, "pw-https-popup", popup, +[](gpointer p) { delete static_cast<Popup*>(p); });
    // The error page mark the browser keeps for its tabs. Connected first: watch() reads the new value.
    horeyeus_signal_connect(view, "load-changed",
                            reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent event, gpointer d) {
        // With the JavaScript blocker on, the page's own scripts do not run: the browser puts the language in.
        if (event == WEBKIT_LOAD_FINISHED && error_mark(v) == 2 && app_alive_flag() && app_alive_flag()->load()) {
            const UserConfig& now = *static_cast<Popup*>(d)->cfg;
            const std::string js = now.js_blocker_enabled ? ui_i18n::page_script(now.ui_language) : std::string();
            if (!js.empty()) webkit_web_view_evaluate_javascript(v, js.c_str(), -1, "perow_i18n", nullptr, nullptr, nullptr, nullptr);
        }
        if (event != WEBKIT_LOAD_COMMITTED) return;
        g_object_set_data(v, "pw-error-page", reinterpret_cast<gpointer>(static_cast<std::intptr_t>(error_mark(v) == 1 ? 2 : 0)));
    }), popup);
    horeyeus_signal_connect(view, "decide-policy", reinterpret_cast<GCallback>(+[](WebKitWebView* v,
                                WebKitPolicyDecision* decision, WebKitPolicyDecisionType type, gpointer d) -> gboolean {
        if (!app_alive_flag() || !app_alive_flag()->load()) return 0;
        auto* p = static_cast<Popup*>(d);
        if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE)
            return refuse_response(v, *p->cfg, p->private_tab, reinterpret_cast<WebKitResponsePolicyDecision*>(decision)) ? 1 : 0;
        if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) return 0;
        WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(
            reinterpret_cast<WebKitNavigationPolicyDecision*>(decision));
        WebKitURIRequest* request = action ? webkit_navigation_action_get_request(action) : nullptr;
        const gchar* uri = request ? webkit_uri_request_get_uri(request) : nullptr;
        if (!uri) return 0;
        const std::string host = on_navigation(v, *p->cfg, p->private_tab, action, uri);
        if (!host.empty()) p->allowed(host);
        return 0;
    }), popup);
    horeyeus_signal_connect(view, "load-failed", reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent,
                                const gchar* uri, GError* error, gpointer d) -> gboolean {
        if (!app_alive_flag() || !app_alive_flag()->load() || !uri || !error) return 0;
        if ((error->message && std::string(error->message).find("Load request cancelled") != std::string::npos) ||
            is_download_handoff_failure(g_quark_to_string(error->domain), error->code))
            return 0;
        auto* p = static_cast<Popup*>(d);
        return show_if_no_secure_version(v, *p->cfg, p->private_tab, p->tor_proxy, uri, error) ? 1 : 0;
    }), popup);
    if (!https_only::secure_form(first_url).empty()) ask(view, cfg, private_tab, first_url);
}

}  // namespace horeyeus::gtk_https_only
