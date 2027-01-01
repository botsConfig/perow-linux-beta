#pragma once

// A .onion address exists only inside Tor. Asked for directly it goes to DNS, which tells the resolver and everyone
// on the way which hidden service was wanted (RFC 7686). One rule for all systems: it goes over Tor or not at all.

#include <cctype>
#include <string>

namespace horeyeus::onion {

// For a Chromium engine that does not go through Tor: no frame, picture, script or preview can look such a name up.
inline constexpr const char* kResolverRules = "--host-resolver-rules=\"MAP *.onion ~NOTFOUND , MAP *.onion. ~NOTFOUND\"";

// `host` as written: any case, percent escapes, the other dots the engines read as ".", a dot at the end.
inline bool is_onion_host(const std::string& written) {
    auto hex = [](unsigned char c) { return std::isdigit(c) ? c - '0' : std::tolower(c) - 'a' + 10; };
    std::string host;
    for (size_t i = 0; i < written.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(written[i]);
        if (c == '%' && i + 2 < written.size() && std::isxdigit(static_cast<unsigned char>(written[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(written[i + 2]))) {
            c = static_cast<unsigned char>(hex(written[i + 1]) * 16 + hex(written[i + 2]));
            i += 2;
        }
        host += static_cast<char>(std::tolower(c));
    }
    for (const char* dot : {"\xE3\x80\x82", "\xEF\xBC\x8E", "\xEF\xBD\xA1"})
        for (size_t at = host.find(dot); at != std::string::npos; at = host.find(dot, at)) host.replace(at, 3, ".");
    while (!host.empty() && host.back() == '.') host.pop_back();
    return host.size() > 6 && host.compare(host.size() - 6, 6, ".onion") == 0;
}

// The host of an address with "//" in it; false for anything else (a search, a built-in page, a file).
inline bool is_onion_url(const std::string& url) {
    const size_t scheme = url.find("://");
    if (scheme == std::string::npos) return false;
    const size_t start = scheme + 3;
    const size_t end = url.find_first_of("/?#\\", start);
    std::string host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
    const size_t at = host.rfind('@');
    if (at != std::string::npos) host.erase(0, at + 1);
    if (host.empty() || host.front() == '[') return false;
    return is_onion_host(host.substr(0, host.find(':')));
}

// For WebKit's content rules (macOS): the navigation rule sees only navigations, so pictures, scripts, frames and
// fetches of a page need a block rule of their own. The URL a rule sees is the engine's canonical one (dots and percent
// escapes already read); the patterns stay within the expressions content rules allow (no "|", no "{}").
inline constexpr const char* kContentRuleFilters[] = {
    R"(^[a-z][a-z0-9+.-]*://([^/?#@]*@)?[^/?#:@]+\.onion\.?(:[0-9]+)?[/?#])",
    R"(^[a-z][a-z0-9+.-]*://([^/?#@]*@)?[^/?#:@]+\.onion\.?(:[0-9]+)?$)",
};

// The rule list as WKContentRuleListStore compiles it.
inline std::string content_rules_json() {
    std::string out = "[";
    for (const char* filter : kContentRuleFilters) {
        if (out.size() > 1) out += ',';
        out += "{\"trigger\":{\"url-filter\":\"";
        for (const char* c = filter; *c; ++c) {
            if (*c == '\\' || *c == '"') out += '\\';
            out += *c;
        }
        out += "\"},\"action\":{\"type\":\"block\"}}";
    }
    return out + "]";
}

// The rule: true when this address must not be asked for.
inline bool blocked(const std::string& url, bool over_tor) { return !over_tor && is_onion_url(url); }

}  // namespace horeyeus::onion
