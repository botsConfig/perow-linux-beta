#pragma once
// HTTPS-only mode (by roman a. s. arco): which http addresses must be tried over https, when a failed try means "this
// site has no secure version", the page that asks before opening it anyway, and the stored list of allowed hosts.
// Pure: no platform calls. The browser side switches the engine feature and keeps what is allowed until PEROW closes.

#include "https_only_api.hpp"
#include "navigation.hpp"
#include "page_art.hpp"
#include "page_style.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace horeyeus::https_only {

namespace detail {

inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct HttpParts {
    std::string userinfo;  // with its "@", or ""
    std::string host;      // lower case; an IPv6 address keeps its brackets
    std::string port;      // without ":", or ""
    std::string tail;      // path, query and fragment
};

// False unless the address starts with http:// (any case) and names a host.
inline bool split_http(const std::string& url, HttpParts& out) {
    if (url.size() < 8 || lower(url.substr(0, 7)) != "http://") return false;
    const std::string rest = url.substr(7);
    const size_t end = rest.find_first_of("/?#\\");
    std::string host = rest.substr(0, end);
    out = HttpParts{};
    if (end != std::string::npos) out.tail = rest.substr(end);
    const size_t at = host.rfind('@');
    if (at != std::string::npos) {
        out.userinfo = host.substr(0, at + 1);
        host.erase(0, at + 1);
    }
    size_t colon = std::string::npos;
    if (!host.empty() && host.front() == '[') {
        const size_t close = host.find(']');
        if (close == std::string::npos) return false;
        if (close + 1 < host.size() && host[close + 1] == ':') colon = close + 1;
        else if (close + 1 != host.size()) return false;
    } else {
        colon = host.rfind(':');
    }
    if (colon != std::string::npos) {
        out.port = host.substr(colon + 1);
        host.resize(colon);
    }
    out.host = lower(host);
    return !out.host.empty();
}

// IP addresses, this computer and names that only exist on the local network: they rarely have a certificate.
inline bool exempt_host(const std::string& host) {
    if (host.empty()) return false;
    if (host.front() == '[' || host == "localhost") return true;
    return is_ipv4_literal(host) || is_local_network_host(host);
}

inline std::vector<std::string> stored_hosts(const UserConfig& cfg) {
    std::vector<std::string> out;
    const std::string list = UserConfig::sanitize_https_only_sites(cfg.https_only_sites);
    for (size_t at = 0; at < list.size();) {
        size_t end = list.find(',', at);
        if (end == std::string::npos) end = list.size();
        out.push_back(list.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

// The address as the page shows it: no name and password in front of the host, and not endless.
inline std::string shown_address(const std::string& http_url) {
    HttpParts p;
    std::string s = split_http(http_url, p)
                        ? "http://" + p.host + (p.port.empty() ? std::string() : ":" + p.port) + p.tail
                        : http_url;
    constexpr size_t kMax = 300;
    if (s.size() > kMax) {
        size_t cut = kMax;
        while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;  // not inside a UTF-8 character
        s = s.substr(0, cut) + "...";
    }
    return s;
}

}  // namespace detail

// True when this address must not be opened over http: the mode is on and the host is neither exempt nor allowed.
// `allowed_now` holds the hosts allowed until PEROW closes (in a private tab: those of that tab). A private tab ignores
// the stored hosts.
inline bool applies(const UserConfig& cfg, const std::string& url, const Hosts& allowed_now, bool private_tab) {
    if (!cfg.https_only) return false;
    detail::HttpParts p;
    if (!detail::split_http(url, p)) return false;
    std::string host = p.host;
    while (!host.empty() && host.back() == '.') host.pop_back();
    if (detail::exempt_host(host) || allowed_now.count(host)) return false;
    if (private_tab) return true;
    const std::vector<std::string> stored = detail::stored_hosts(cfg);
    return std::find(stored.begin(), stored.end(), host) == stored.end();
}

// The notice after "Continue". In an isolated or Tor tab the permission ends with the tab.
inline std::string unprotected_notice(const std::string& host, bool private_tab) {
    return host + " opens without protection until you close " + (private_tab ? "this tab" : "PEROW");
}

inline std::string secure_form(const std::string& http_url) {
    detail::HttpParts p;
    if (!detail::split_http(http_url, p)) return {};
    const std::string port = p.port.empty() || p.port == "80" ? std::string() : ":" + p.port;
    return "https://" + p.userinfo + p.host + port + p.tail;
}

// A failed load of the https form: true when no connection to the site could be made that way, so the question is shown.
// A certificate or TLS error keeps the certificate page (connection_never_made). A name that was not found (or whose
// lookup ran out of time), being offline and a load that was stopped keep the usual error page.
inline bool no_secure_version(const std::string& error_domain, int code, const std::string& message) {
    const std::string d = detail::lower(error_domain), m = detail::lower(message);
    if (d.find("policy") != std::string::npos || d.find("plugin") != std::string::npos ||
        d.find("download") != std::string::npos || d.find("g-resolver") != std::string::npos) return false;
    if (d == "webkitnetworkerror" && code == 302) return false;  // cancelled
    // GIO: cancelled 19, host not found 28, network unreachable 38.
    if (d.find("g-io") != std::string::npos && (code == 19 || code == 28 || code == 38)) return false;
    for (const char* words : {"cancelled", "canceled", "error resolving", "could not resolve", "name resolution",
                              "not known", "unknown host", "name not found", "no address associated",
                              "network is unreachable", "network unreachable"})
        if (m.find(words) != std::string::npos) return false;
    return connection_never_made(error_domain, code, message);
}

// The question. "Continue without protection" is a plain link to the address that was asked for, shown only for a real
// http:// address.
inline std::string page_html(const UserConfig& cfg, const std::string& http_url) {
    const auto pal = cfg.palette();
    std::string out =
        "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>No secure version // PEROW</title><style>" + page_base_css(pal) +
        ".wrap{max-width:640px;display:flex;flex-direction:column;align-items:center;gap:16px;text-align:center}"
        ".wrap p{margin:0}.wrap .muted{word-break:break-all}.wrap .actions{justify-content:center}"
        "</style></head><body><main class=\"wrap\" data-cause=\"https-only\">" +
        art::img("error/certificate", pal.is_light, 280, 168) +
        "<h1>This site has no secure version</h1>"
        "<p class=\"muted\" translate=\"no\">" + escape_html(detail::shown_address(http_url)) + "</p>"
        "<p>Anyone on the same network can read and change what you see and type there.</p>"
        "<div class=\"actions\"><button type=\"button\" class=\"btn btn-primary\" id=\"https-only-back\" autofocus "
        "onclick=\"if(history.length>1)history.back();else location.href='perow://home/'\">Go back</button>";
    if (!secure_form(http_url).empty())
        out += "<a class=\"btn btn-ghost\" id=\"https-only-continue\" href=\"" + escape_html(http_url) +
               "\">Continue without protection</a>";
    return out + "</div></main></body></html>";
}

// "Always": stores the exact host. True when it is in the list afterwards.
inline bool remember(UserConfig& cfg, const std::string& host) {
    const std::string h = UserConfig::normalize_https_only_host(host);
    if (h.empty()) return false;
    const std::vector<std::string> stored = detail::stored_hosts(cfg);
    if (std::find(stored.begin(), stored.end(), h) != stored.end()) return true;
    if (stored.size() >= UserConfig::kMaxHttpsOnlySites) return false;
    cfg.https_only_sites += (cfg.https_only_sites.empty() ? "" : ",") + h;
    return true;
}

// Takes one host off the list. False when it was not on it.
inline bool forget(UserConfig& cfg, const std::string& host) {
    const std::string h = UserConfig::normalize_https_only_host(host);
    std::string left;
    bool found = false;
    for (const std::string& s : detail::stored_hosts(cfg)) {
        if (s == h) found = true;
        else left += (left.empty() ? "" : ",") + s;
    }
    if (found) cfg.https_only_sites = left;
    return found;
}

// Settings: the list below the switch, one row per stored host. It is always written and stays hidden while the mode is off
// and nothing is stored; the script shows and hides it with the switch. A change in another window loads the page again.
inline std::string sites_html(const UserConfig& cfg) {
    const std::vector<std::string> hosts = detail::stored_hosts(cfg);
    const std::string row = "<div class=\"row\" data-keywords=\"https secure connection protection sites\"><div>";
    std::string out = std::string("<div id=\"https-only-sites\" data-optional") + (hosts.empty() ? " data-empty" : "") +
                      (!cfg.https_only && hosts.empty() ? " hidden" : "") + ">" + row +
                      "<span class=\"row-title\">Sites that may open without protection</span>" +
                      (hosts.empty() ? "<span class=\"row-desc\">None yet.</span>" : "") + "</div></div>";
    for (const std::string& host : hosts) {
        const std::string h = escape_html(host);  // stored hosts hold letters, digits, dots, dashes and underscores only
        out += row + "<span class=\"row-desc\" translate=\"no\">" + h + "</span></div><div class=\"row-ctl\">"
               "<button type=\"button\" class=\"btn btn-sm\" aria-label=\"Remove " + h +
               "\" onclick=\"post('cfg_https_only_remove:" + h + "');setTimeout(()=>location.reload(),150)\">Remove</button></div></div>";
    }
    return out + "</div><script>document.addEventListener('change',function(e){var s=e.target;"
                 "if(!s||!s.dataset||s.dataset.post!=='cfg_https_only')return;var l=document.getElementById('https-only-sites');"
                 "l.hidden=!s.checked&&l.hasAttribute('data-empty');var q=document.getElementById('s-q');"
                 "if(q&&q.value)filterSettings(q.value);});</script>";
}

}  // namespace horeyeus::https_only
