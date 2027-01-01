#pragma once
// Settings that act in web pages on the Windows and macOS ports: the decisions and page scripts behind "secure
// connections only", Global Privacy Control, "Hide cookie banners" and the built-in picture pages. Pure logic, no
// system headers, so the unit tests run it on every system. The WebView2 side is in win_settings_impl.hpp.

#include "cookie_banners.hpp"
#include "https_only.hpp"

#include <string>
#include <vector>

namespace horeyeus::page_settings {

// The same page address, whatever the engine added: the fragment and the "/" after a bare host do not count.
inline std::string address_key(const std::string& url) {
    std::string u = url.substr(0, url.find('#'));
    const size_t scheme = u.find("://");
    if (scheme != std::string::npos && !u.empty() && u.back() == '/' && u.find('/', scheme + 3) == u.size() - 1) u.pop_back();
    return u;
}
inline bool same_address(const std::string& a, const std::string& b) { return address_key(a) == address_key(b); }

// ==================== SECURE CONNECTIONS ONLY ====================
// What one tab remembers: the http address it was asked for, the one the question page offers, and (isolated and Tor
// tabs only) the hosts allowed in this tab.
struct HttpsTab {
    std::string asked, offer;
    https_only::Hosts allowed;
    int upgrades = 0;  // in a row without a page that loaded: ends a site that sends us round in circles
};

enum class Step {
    Load,      // go on as asked
    Upgrade,   // stop and load the https address instead
    Question,  // stop and show the question: the website sent the https address back to http
    Allowed    // the user chose "Continue without protection": go on, `allowed_host` says for which host
};

inline bool is_secure_form_of(const std::string& https_url, const std::string& asked) {
    const std::string secure = https_only::secure_form(asked);
    return !secure.empty() && same_address(secure, https_url);
}

inline std::string host_of_http(const std::string& http_url) {
    https_only::detail::HttpParts p;
    if (!https_only::detail::split_http(http_url, p)) return {};
    while (!p.host.empty() && p.host.back() == '.') p.host.pop_back();
    return p.host;
}

// A navigation of a tab's main page. `on_own_page`: the tab shows a page of the browser; `clicked`: the user did it.
inline Step on_navigation(HttpsTab& tab, const UserConfig& cfg, bool private_tab, https_only::Hosts& session,
                          const std::string& url, bool redirected, bool clicked, bool on_own_page,
                          std::string* allowed_host = nullptr) {
    if (https_only::secure_form(url).empty()) {  // not http
        if (!redirected && !tab.asked.empty() && !is_secure_form_of(url, tab.asked)) tab.asked.clear();
        tab.offer.clear();
        return Step::Load;
    }
    https_only::Hosts& allowed = private_tab ? tab.allowed : session;
    if (on_own_page && clicked && !tab.offer.empty() && same_address(url, tab.offer)) {
        const std::string host = host_of_http(url);
        allowed.insert(host);
        tab.asked.clear();
        tab.offer.clear();
        if (allowed_host) *allowed_host = host;
        tab.upgrades = 0;
        return Step::Allowed;
    }
    if (!https_only::applies(cfg, url, allowed, private_tab)) return Step::Load;
    if (clicked) tab.upgrades = 0;
    const bool sent_back = !tab.asked.empty() && same_address(https_only::secure_form(url), https_only::secure_form(tab.asked));
    if (redirected && (sent_back || tab.upgrades >= 5)) {
        tab.upgrades = 0;
        tab.asked = url;
        tab.offer = url;
        return Step::Question;
    }
    ++tab.upgrades;
    tab.asked = url;
    tab.offer.clear();
    return Step::Upgrade;
}

// A load that failed. `chosen_https`: the https address the browser chose itself for a typed name ("" otherwise).
// `reachable_by_name`: false for "name not found", offline and stopped loads, which keep the usual error page.
// The http address to ask about, "" when the usual error page is right.
inline std::string question_after_failure(HttpsTab& tab, const UserConfig& cfg, bool private_tab,
                                          const https_only::Hosts& session, const std::string& failing_url,
                                          const std::string& chosen_https, bool reachable_by_name) {
    std::string asked = tab.asked;
    if (!is_secure_form_of(failing_url, asked)) {
        asked.clear();
        if (!chosen_https.empty() && same_address(chosen_https, failing_url) && failing_url.rfind("https://", 0) == 0)
            asked = "http://" + failing_url.substr(8);
    }
    if (!reachable_by_name || asked.empty() ||
        !https_only::applies(cfg, asked, private_tab ? tab.allowed : session, private_tab)) {
        tab.offer.clear();
        return {};
    }
    tab.asked = asked;
    tab.offer = asked;
    return asked;
}

// A failed load that got no HTTP answer: what the error page of a Chromium engine says. It names its error, never translated. True
// only for a connection that was never made; a failed TLS handshake, which WebView2 reports the same way, and anything
// else is false, so HTTP is not offered.
inline bool never_connected(const std::string& error_page_text) {
    auto names = [&](const char* code) { return error_page_text.find(code) != std::string::npos; };
    if (names("ERR_SSL") || names("ERR_CERT")) return false;
    return names("ERR_CONNECTION_REFUSED") || names("ERR_CONNECTION_TIMED_OUT") || names("ERR_TIMED_OUT") ||
           names("ERR_ADDRESS_UNREACHABLE") || names("ERR_CONNECTION_FAILED");
}

// A website really loaded: the attempt is over.
inline void on_loaded(HttpsTab& tab) {
    tab.upgrades = 0;
    tab.asked.clear();
    tab.offer.clear();
}

// ==================== PAGE SCRIPTS ====================
// Global Privacy Control: the property pages read. The header goes on the requests (win_settings_impl.hpp).
inline const char* gpc_on_script() {
    return "try{Object.defineProperty(Navigator.prototype,'globalPrivacyControl',"
           "{get:function(){return true},enumerable:true,configurable:true});}catch(e){}";
}
inline const char* gpc_off_script() { return "try{delete Navigator.prototype.globalPrivacyControl;}catch(e){}"; }

inline std::string js_text(const std::string& s) {
    static const char* const kHex = "0123456789abcdef";
    std::string out = "\"";
    for (const unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 0x20) { out += "\\u00"; out += kHex[c >> 4]; out += kHex[c & 15]; }
        else out += static_cast<char>(c);
    }
    return out + "\"";
}

// Takes the cookie banner sheet off again; it is known by its first rule.
inline std::string cookie_off_script() {
    return "try{document.adoptedStyleSheets=document.adoptedStyleSheets.filter(function(s){try{return !(s.cssRules[0]&&"
           "s.cssRules[0].selectorText===" + js_text(cookie_banners::selectors().front()) + ");}catch(e){return true;}});}catch(e){}";
}

// Puts the sheet of cookie_banners.hpp on a website, all frames. `off_sites`: websites whose blocking is off (as
// SitePrefs::host_of writes them); the website of the top page decides. A constructed sheet is not stopped by the
// page's content security policy.
inline std::string cookie_on_script(const std::vector<std::string>& off_sites) {
    std::string off;
    for (const auto& h : off_sites) off += (off.empty() ? "" : ",") + js_text(h);
    return "(function(){try{if(location.protocol!=='http:'&&location.protocol!=='https:')return;"
           "var a=location.ancestorOrigins,h=location.hostname;"
           "if(a&&a.length){try{h=new URL(a[a.length-1]).hostname;}catch(e){}}"
           "h=h.toLowerCase().replace(/\\.+$/,'').replace(/^www\\./,'');if([" + off + "].indexOf(h)>=0)return;" +
           cookie_off_script() +
           "var s=new CSSStyleSheet();s.replaceSync(" + js_text(cookie_banners::sheet()) + ");"
           "document.adoptedStyleSheets=Array.from(document.adoptedStyleSheets).concat([s]);}catch(e){}})();";
}

// ==================== PICTURE PAGES ====================
// perow://logo/, creator/ and favicon/ answer with a picture on Linux; here a page shows that picture.
// `data_uri` is built by the caller from its own files.
inline std::string picture_page(const std::string& title, const std::string& data_uri, const std::string& background) {
    return "<!doctype html><html><head><meta charset=\"utf-8\"><title>" + title +
           "</title><style>html,body{margin:0;height:100%}body{display:flex;align-items:center;justify-content:center;"
           "background:" + background + "}img{max-width:90%;max-height:90%}</style></head><body><img alt=\"\" src=\"" +
           data_uri + "\"></body></html>";
}

// The value of ?host= in a perow://favicon/ address ("" when there is none).
inline std::string favicon_query_host(const std::string& url) {
    const size_t at = url.find("?host=");
    if (at == std::string::npos) return {};
    const std::string v = url.substr(at + 6);
    return v.substr(0, v.find_first_of("&#"));
}

}  // namespace horeyeus::page_settings
