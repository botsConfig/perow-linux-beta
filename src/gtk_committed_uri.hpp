#pragma once
// Which page a view really shows, and scripts that stay on it (by roman a. s. arco).
//
// webkit_web_view_get_uri() is the address asked for while a page loads; evaluate_javascript() runs in the page still
// shown. So nothing may be run, or handed to a page, by that address. committed_uri() is the address of the shown page;
// the only_* functions put the same test into the script itself, where no load can come between test and run.

#include "extensions_manager.hpp"  // js_string_literal
#include "gtk_webkit_abi.hpp"

#include <dlfcn.h>

#include <string>

namespace horeyeus {

// May the view's address be taken as the shown page's? At the commit, and whenever nothing is loading (a page that
// changed its own address, a load that was stopped or failed).
inline bool committed_moves(bool commit, bool loading) { return commit || !loading; }

namespace committed_detail {
inline constexpr const char* kKey = "pw-committed-uri";

inline void take(WebKitWebView* view, bool commit) {
    if (!committed_moves(commit, webkit_web_view_is_loading(view) != 0)) return;
    const gchar* uri = webkit_web_view_get_uri(view);
    g_object_set_data_full(view, kKey, new std::string(uri ? uri : ""), +[](gpointer p) { delete static_cast<std::string*>(p); });
}
inline void on_load(WebKitWebView* view, WebKitLoadEvent event, gpointer) { take(view, event == WEBKIT_LOAD_COMMITTED); }
inline void on_notify(WebKitWebView* view, void*, gpointer) { take(view, false); }

// "scheme://host[:port]", as location.protocol + "//" + location.host say it.
inline std::string origin_key(const std::string& uri) {
    const std::size_t sep = uri.find("://");
    if (sep == std::string::npos || sep == 0) return std::string();
    std::string host = uri.substr(sep + 3, uri.find_first_of("/?#", sep + 3) - (sep + 3));
    host.erase(0, host.rfind('@') + 1);  // npos + 1 == 0: nothing to take away
    return uri.substr(0, sep + 3) + host;
}
}  // namespace committed_detail

// Once per view, before the browser's own "load-changed" handlers are connected: they read committed_uri().
inline void watch_committed(WebKitWebView* view) {
    horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(committed_detail::on_load), nullptr);
    horeyeus_signal_connect(view, "notify::uri", reinterpret_cast<GCallback>(committed_detail::on_notify), nullptr);
    horeyeus_signal_connect(view, "notify::is-loading", reinterpret_cast<GCallback>(committed_detail::on_notify), nullptr);
}

// The address of the page the view shows. "" before the first one, and for a view that is not watched.
inline std::string committed_uri(WebKitWebView* view) {
    const auto* uri = view ? static_cast<const std::string*>(g_object_get_data(view, committed_detail::kKey)) : nullptr;
    return uri ? *uri : std::string();
}

// ==================== SCRIPTS THAT STAY WHERE THEY BELONG ====================
// Parses, never runs. A code that is a whole script cannot close a block that is put around it.
inline bool whole_script(const std::string& code) {
    using New = JSCContext* (*)();
    using Check = int (*)(JSCContext*, const char*, gssize, int, const char*, unsigned, void**);
    static const auto make = reinterpret_cast<New>(dlsym(RTLD_DEFAULT, "jsc_context_new"));
    static const auto check = reinterpret_cast<Check>(dlsym(RTLD_DEFAULT, "jsc_context_check_syntax"));
    if (!make || !check || code.find('\0') != std::string::npos) return false;
    static JSCContext* const context = make();  // nothing ever runs in it; main thread only
    return context && check(context, code.c_str(), static_cast<gssize>(code.size()), 0 /* a script */, "", 1, nullptr) == 0;
}

// `code` behind `condition`: none of it runs unless that holds, its value stays the script's value. A page's own CSP
// forbids eval, so this is one block and not a string. "" (nothing to run) when the code is not a whole script.
inline std::string run_if(const std::string& condition, const std::string& code) {
    if (!whole_script(code)) return std::string();
    return "if(" + condition + "){\n" + code + "\n}";
}

// Only in a page of the same website (scheme, host, port) as `uri`. "" for an address without one.
inline std::string only_on(const std::string& uri, const std::string& code) {
    const std::string origin = committed_detail::origin_key(uri);
    if (origin.empty()) return std::string();
    return run_if("location.protocol+'//'+location.host===" + ExtensionsManager::js_string_literal(origin), code);
}
// Only in a page of PEROW: for answers that only those may read.
inline std::string only_internal(const std::string& code) { return run_if("location.protocol==='perow:'", code); }
// Never in a page of PEROW: for code that is not PEROW's own.
inline std::string never_internal(const std::string& code) { return run_if("location.protocol!=='perow:'", code); }
// Only on a website.
inline std::string only_web(const std::string& code) {
    return run_if("location.protocol==='http:'||location.protocol==='https:'", code);
}
// Only in the page of a goudp:// app: the browser loads its own shell there, whose real address is about:blank.
inline std::string only_blank(const std::string& code) { return run_if("location.protocol==='about:'", code); }

}  // namespace horeyeus
