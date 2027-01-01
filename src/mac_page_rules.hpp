#pragma once
// The decisions of the macOS port behind the settings that act in pages (src/mac_page_settings.hpp). What is shared
// with the other ports is in page_settings.hpp; here is only what WKWebView needs of its own. No system headers, so the
// unit tests run it on every system.

#include "page_settings.hpp"

#include <string>

namespace horeyeus::mac_page_rules {

// ==================== USER SCRIPTS THAT CAN BE TAKEN BACK ====================
// WKUserContentController cannot remove one script. Every script that a setting switches starts with this mark, so that
// all scripts can be taken off and the others put back.
inline constexpr const char* kMark = "/*perow-setting:";

inline std::string managed_script(const char* name, const std::string& source) {
    return std::string(kMark) + name + "*/\n" + source;
}
inline bool is_managed(const std::string& source) { return source.rfind(kMark, 0) == 0; }

// ==================== SECURE CONNECTIONS ONLY ====================
// WKNavigationAction does not say that it is a server redirect. One that arrives while the tab is already loading, and
// was not clicked, is taken for one: that is all the shared logic needs it for (a site that sends https back to http).
inline bool is_redirect(bool tab_is_loading, bool link_click) { return tab_is_loading && !link_click; }

// What a failed load (a code of NSURLErrorDomain) means for the mode's question.
enum class Failure {
    Ignore,          // stopped, a certificate or TLS error (HTTP is never offered after one), or nothing to ask about
    NoName,          // the name was not found or the computer is offline: the usual error page
    NoSecureVersion  // no server answered over https: ask
};

inline Failure failure_of(long code) {
    switch (code) {
        case -1003:  // NSURLErrorCannotFindHost
        case -1006:  // NSURLErrorDNSLookupFailed
        case -1009:  // NSURLErrorNotConnectedToInternet
        case -1018:  // NSURLErrorInternationalRoamingOff
        case -1019:  // NSURLErrorCallIsActive
        case -1020:  // NSURLErrorDataNotAllowed
            return Failure::NoName;
        case -1001:  // NSURLErrorTimedOut
        case -1004:  // NSURLErrorCannotConnectToHost
        case -1005:  // NSURLErrorNetworkConnectionLost
        case -1007:  // NSURLErrorHTTPTooManyRedirects
        case -1010:  // NSURLErrorRedirectToNonExistentLocation
        case -1011:  // NSURLErrorBadServerResponse
        case -1017:  // NSURLErrorCannotParseResponse
            return Failure::NoSecureVersion;
        default:  // -999 cancelled, -1200 to -1206 TLS and certificates, and everything else
            return Failure::Ignore;
    }
}

// ==================== GLOBAL PRIVACY CONTROL ====================
// WKWebView cannot add a header to every request. A clicked link is loaded again with it, and only when that changes
// nothing else: a GET of another web page, in a tab that already shows one (a new window keeps its link to the opener).
inline bool reload_with_gpc(bool gpc_on, bool link_click, const std::string& method, bool has_header,
                            const std::string& url, const std::string& shown_url) {
    if (!gpc_on || !link_click || has_header || method != "GET" || shown_url.empty()) return false;
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return false;
    return !page_settings::same_address(url, shown_url);  // a jump inside the page loads nothing
}

}  // namespace horeyeus::mac_page_rules
