#pragma once
// User scripts and bookmarklets (by roman a. s. arco): the header reader, the website patterns and the store in
// <data root>/userscripts/ (one file per script plus state.tsv). No GTK. Everything in a script is untrusted text.

#include "user_scripts_api.hpp"

#include "extensions_manager.hpp"  // js_string_literal
#include "platform.hpp"
#include "site_prefs.hpp"  // utf8_seq_len, read_state_file
#include "text_util.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <system_error>
#include <vector>

namespace horeyeus::user_scripts {

inline constexpr std::size_t kMaxScripts = 100;
inline constexpr std::size_t kMaxBytes = 500 * 1024;
inline constexpr std::size_t kMaxName = 100;  // characters

// What the user reads when something is refused.
inline constexpr const char* kNoHeader = "This is not a user script. It has no header.";
inline constexpr const char* kTooLarge = "This script is larger than 500 KB.";
inline constexpr const char* kFull = "You have 100 scripts. Remove one to add another.";
inline constexpr const char* kNoName = "Enter a name.";
inline constexpr const char* kNotSaved = "This could not be saved.";
inline constexpr const char* kNoSites = "This script does not say on which websites it runs.";
inline constexpr const char* kBadExclude = "It excludes websites in a way PEROW cannot read.";
inline constexpr const char* kUnnamed = "Unnamed script";

// ==================== TEXT ====================
namespace detail {

inline std::string trim(const std::string& s) {
    const std::size_t b = s.find_first_not_of(" \t\r\n\f\v");
    if (b == std::string::npos) return std::string();
    return s.substr(b, s.find_last_not_of(" \t\r\n\f\v") - b + 1);
}

inline std::string lower(std::string s) {
    for (char& c : s) c = site_prefs_detail::lower(c);
    return s;
}

inline std::string without_bom(const std::string& s) { return s.rfind("\xEF\xBB\xBF", 0) == 0 ? s.substr(3) : s; }

// Valid UTF-8 without NUL: what is not becomes the replacement character.
inline std::string clean_utf8(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t n = site_prefs_detail::utf8_seq_len(s, i);
        if (!n) {
            out += "\xEF\xBF\xBD";
            ++i;
            continue;
        }
        if (s[i] != '\0') out.append(s, i, n);
        i += n;
    }
    return out;
}

// One line of at most `max` characters, without control characters.
inline std::string one_line(const std::string& s, std::size_t max) {
    const std::string in = clean_utf8(s);
    std::string out;
    std::size_t count = 0;
    for (std::size_t i = 0; i < in.size() && count < max; ++count) {
        const std::size_t n = site_prefs_detail::utf8_seq_len(in, i);
        const unsigned char c = static_cast<unsigned char>(in[i]);
        if (c < 0x20 || c == 0x7f) out += ' ';
        else out.append(in, i, n);
        i += n;
    }
    return trim(out);
}

// "host:8080" into "host" and "8080". False: it names no port (the colons of "[::1]" are the address's own).
inline bool take_port(std::string& host, std::string& port) {
    const std::size_t colon = host.rfind(':');
    if (colon == std::string::npos || host.find(']', colon) != std::string::npos) return false;
    port = host.substr(colon + 1);
    host.resize(colon);
    return true;
}

}  // namespace detail

// ==================== HEADER ====================
struct Header {
    std::string name, version, description, run_at;
    std::vector<std::string> matches, exclude_matches, includes, excludes, grants, requires_, resources;
};

// The first "// ==UserScript==" block, when nothing but comments stands before it (so a text inside a string of a
// script is never taken for its header) and it has its end line.
inline bool parse_header(const std::string& text, Header& out) {
    const std::string src = detail::without_bom(text);
    Header h;
    bool inside = false, comment = false;
    for (std::size_t from = 0; from < src.size();) {
        std::size_t nl = src.find('\n', from);
        if (nl == std::string::npos) nl = src.size();
        std::string line = detail::trim(src.substr(from, nl - from));
        from = nl + 1;
        if (!inside) {
            if (comment) {
                const std::size_t end = line.find("*/");
                if (end == std::string::npos) continue;
                comment = false;
                line = detail::trim(line.substr(end + 2));
            }
            while (line.rfind("/*", 0) == 0) {
                const std::size_t end = line.find("*/", 2);
                comment = end == std::string::npos;
                line = comment ? std::string() : detail::trim(line.substr(end + 2));
            }
            if (line.empty() || line == "'use strict';" || line == "\"use strict\";") continue;
            if (line.rfind("//", 0) != 0) return false;
            inside = detail::trim(line.substr(2)) == "==UserScript==";
            continue;
        }
        if (line.rfind("//", 0) != 0) continue;
        const std::string body = detail::trim(line.substr(2));
        if (body == "==/UserScript==") {
            out = std::move(h);
            return true;
        }
        if (body.empty() || body[0] != '@') continue;
        const std::size_t gap = body.find_first_of(" \t");
        const std::string key = body.substr(1, gap == std::string::npos ? std::string::npos : gap - 1);
        const std::string value = gap == std::string::npos ? std::string() : detail::trim(body.substr(gap));
        if (value.empty()) continue;
        if (key == "name" && h.name.empty()) h.name = detail::trim(without_turning(detail::one_line(value, kMaxName)));
        else if (key == "version" && h.version.empty()) h.version = detail::one_line(value, 40);
        else if (key == "description" && h.description.empty()) h.description = detail::one_line(value, 1000);
        else if (key == "run-at" && h.run_at.empty()) h.run_at = value;
        else if (key == "match") h.matches.push_back(value);
        else if (key == "exclude-match") h.exclude_matches.push_back(value);
        else if (key == "include") h.includes.push_back(value);
        else if (key == "exclude") h.excludes.push_back(value);
        else if (key == "grant") h.grants.push_back(value);
        else if (key == "require") h.requires_.push_back(value);
        else if (key == "resource") h.resources.push_back(value);
    }
    return false;
}

// ==================== BOOKMARKLETS ====================
inline std::string percent_decode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    const auto hex = [](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
            out += static_cast<char>(hex(s[i + 1]) * 16 + hex(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

// "javascript:...", with its name in a first line "// @name ..." (that is how the page sends the name it asked for).
// code: what to run, decoded. False: not a bookmarklet.
inline bool parse_bookmarklet(const std::string& text, std::string& name, std::string& code) {
    std::string rest = detail::trim(detail::without_bom(text));
    std::string named;
    if (rest.rfind("//", 0) == 0) {
        const std::size_t nl = rest.find('\n');
        if (nl == std::string::npos) return false;
        const std::string body = detail::trim(rest.substr(2, nl - 2));
        if (body != "@name" && body.rfind("@name ", 0) != 0) return false;
        named = detail::trim(without_turning(detail::one_line(body.substr(5), kMaxName)));
        rest = detail::trim(rest.substr(nl + 1));
    }
    if (detail::lower(rest.substr(0, 11)) != "javascript:") return false;
    name = named;
    code = detail::clean_utf8(percent_decode(rest.substr(11)));
    return true;
}

// ==================== WEBSITE PATTERNS ====================
// One @match line (glob = false) or @include / @exclude line (glob = true) as patterns: only "http://host/path" and
// "https://host/path", with ":port" behind the host when the line names one that is not the scheme's own; the path as
// written. Empty: the line cannot be written that way.
inline std::vector<std::string> patterns_of(const std::string& line, bool glob) {
    const std::string p = detail::trim(line);
    if (p.empty() || p.size() > 1000) return {};
    for (const char c : p)
        if (static_cast<unsigned char>(c) <= ' ' || c == 0x7f) return {};
    if (p == "<all_urls>" || (glob && p == "*")) return {"http://*/*", "https://*/*"};
    const std::size_t sep = p.find("://");
    if (sep == std::string::npos) return {};
    const std::string scheme = detail::lower(p.substr(0, sep));
    std::vector<std::string> schemes;
    if (scheme == "*" || (glob && scheme == "http*")) schemes = {"http", "https"};
    else if (scheme == "http" || scheme == "https") schemes = {scheme};
    else return {};
    const std::string rest = p.substr(sep + 3);
    const std::size_t slash = rest.find('/');
    std::string host = detail::lower(rest.substr(0, slash));
    std::string path = slash == std::string::npos ? std::string() : rest.substr(slash);
    if (slash == std::string::npos) {
        // Without a path: only a glob may say it, and "example.com*" would also be "example.com.evil.net".
        if (!glob || (host != "*" && !host.empty() && host.back() == '*')) return {};
        path = host == "*" ? "/*" : "/";
    }
    std::string port_text;
    int port = 0;  // any port, also for "host:*"
    if (detail::take_port(host, port_text) && port_text != "*") {
        if (port_text.empty() || port_text.size() > 5 || port_text.find_first_not_of("0123456789") != std::string::npos) return {};
        port = std::atoi(port_text.c_str());
        if (port < 1 || port > 65535) return {};
    }
    if (host != "*") {
        const std::string name = host.rfind("*.", 0) == 0 ? host.substr(2) : host;
        if (name.empty()) return {};
        if (name[0] == '[') {
            if (name != host || name.size() < 3 || name.back() != ']' ||
                name.find_first_not_of("0123456789abcdef:.", 1) != name.size() - 1) return {};
        } else {
            if (name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_.") != std::string::npos) return {};
            if (name.front() == '.' || name.back() == '.' || name.find("..") != std::string::npos) return {};
            // "google.tld" is a word of other script managers, not an address.
            if (glob && name.size() > 4 && name.compare(name.size() - 4, 4, ".tld") == 0) return {};
        }
    }
    std::vector<std::string> out;
    for (const std::string& s : schemes) {
        const bool named = port && port != (s == "http" ? 80 : 443);
        out.push_back(s + "://" + host + (named ? ":" + std::to_string(port) : std::string()) + path);
    }
    return out;
}

// The host of a pattern made above, without "*.", with its port: "*" (also "*:8080") means every website.
inline std::string pattern_host(const std::string& pattern) {
    const std::size_t from = pattern.find("://") + 3;
    const std::string host = pattern.substr(from, pattern.find('/', from) - from);
    return host.rfind("*.", 0) == 0 ? host.substr(2) : host;
}

// ==================== THE QUERY AND THE PORT ====================
// WebKit compares only scheme, host and the path of an address (seen with 2.54.5): a pattern with "?" never matches, one
// with a port matches nothing, and a path also matches with any query behind it. So WebKit gets a wider line, and the
// script asks for the full address itself before any of its code runs.
namespace detail {

inline bool has_query(const std::string& pattern) { return pattern.find('?') != std::string::npos; }

struct Parts {
    std::string scheme, host, port, path;  // port: "" when the pattern names none
};
inline Parts parts_of(const std::string& pattern) {
    const std::size_t sep = pattern.find("://"), slash = pattern.find('/', sep + 3);
    Parts out{pattern.substr(0, sep), pattern.substr(sep + 3, slash - sep - 3), std::string(), pattern.substr(slash)};
    take_port(out.host, out.port);
    return out;
}

// What WebKit is given for a line: no port, no query, and nothing behind the first "*" (which may stand for a part of
// the query). It is never narrower than the line.
inline std::string for_webkit(const std::string& pattern) {
    Parts p = parts_of(pattern);
    const std::size_t query = p.path.find('?'), star = p.path.find('*');
    if (star < query) p.path.resize(star + 1);
    else if (query != std::string::npos) p.path.resize(query);
    return p.scheme + "://" + p.host + p.path;
}

// WebKit's own comparison says the same as the line: no port, no query, and its only "*" is at the end.
inline bool whole(const std::string& pattern) { return pattern.back() == '*' && for_webkit(pattern) == pattern; }

// WebKit would leave out no more than the line says: no port it does not have, and any query belongs to the line.
inline bool may_block(const std::string& pattern) {
    return pattern.back() == '*' && !has_query(pattern) && parts_of(pattern).port.empty();
}

// One pattern as JavaScript: ["http:","host","/path?query","port"].
inline std::string rule_js(const std::string& pattern) {
    const Parts p = parts_of(pattern);
    return "[" + ExtensionsManager::js_string_literal(p.scheme + ":") + "," + ExtensionsManager::js_string_literal(p.host) + "," +
           ExtensionsManager::js_string_literal(p.path) + "," + ExtensionsManager::js_string_literal(p.port) + "]";
}

inline std::string rules_js(const std::vector<std::string>& patterns) {
    std::string out;
    for (const std::string& p : patterns) out += (out.empty() ? "" : ",") + rule_js(p);
    return "[" + out + "]";
}

// A function that answers whether the script may run here. allow: empty when WebKit's own list says enough.
// It reads only location (which a page cannot replace) and calls no method a page could have changed; the path of a
// line is compared with path and query together; an exclusion is also compared with the decoded address, so that it
// never excludes less than it says.
inline std::string guard_js(const std::vector<std::string>& allow, const std::vector<std::string>& block) {
    return "(function(){\nvar A=" + (allow.empty() ? std::string("null") : rules_js(allow)) + ",B=" + rules_js(block) + ";" +
           R"GJS(
var l=location,u=l.href,q='',s=false,i,c;
for(i=0;i<u.length;i++){c=u[i];if(c==='#')break;if(c==='?')s=true;if(s)q+=c;}
var f=l.pathname+q,d=f;
try{d=decodeURI(f);}catch(_){}
function w(x,y){var i=0,j=0,k=-1,n=0;
while(j<y.length){if(i<x.length&&x[i]==='*'){k=i++;n=j;}else if(i<x.length&&x[i]===y[j]){i++;j++;}else if(k>=0){i=k+1;j=++n;}else return false;}
while(i<x.length&&x[i]==='*')i++;return i===x.length;}
function h(x){var n=l.hostname,i;if(x==='*'||x===n)return true;if(x[0]!=='*')return false;
if(n.length===x.length-2){for(i=0;i<n.length;i++)if(n[i]!==x[i+2])return false;return true;}return w(x,n);}
function t(r,y){return r[0]===l.protocol&&h(r[1])&&(!r[3]||r[3]===l.port)&&w(r[2],y);}
for(i=0;i<B.length;i++)if(t(B[i],f)||t(B[i],d))return false;
if(!A)return true;
for(i=0;i<A.length;i++)if(t(A[i],f))return true;
return false;
})())GJS" ")";
}

}  // namespace detail

// ==================== ONE SCRIPT ====================
struct Info {
    Script script;                   // id and on are filled by the store
    std::string version, description, text;
    std::vector<std::string> hosts;  // where it runs, each once
    std::vector<std::string> needs;  // what its header asks for and PEROW does not have
    bool all_sites = false;
    bool bad_exclude = false;          // an exclusion that cannot be kept: it can never be switched on
};

namespace detail {
inline void add_once(std::vector<std::string>& list, const std::string& value) {
    if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
}

// An exclusion of a place where no script ever runs ("file://*", "about:blank"): there is nothing to keep out.
inline bool elsewhere(const std::string& line) {
    const std::string l = lower(line);
    if (l.rfind("about:", 0) == 0) return true;
    const std::size_t sep = l.find("://");
    if (sep == std::string::npos || sep == 0 || l.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789+-.") != sep) return false;
    const std::string scheme = l.substr(0, sep);
    return scheme != "http" && scheme != "https";
}
}  // namespace detail

// What a text is. False: neither a user script nor a bookmarklet.
inline bool read_info(const std::string& text, Info& out) {
    Info info;
    info.text = detail::without_bom(text);
    Script& s = info.script;
    std::string name, code;
    if (parse_bookmarklet(text, name, code)) {
        if (detail::trim(code).empty()) return false;
        s.by_hand = true;
        s.name = name;
        s.code = code;
        out = std::move(info);
        return true;
    }
    Header h;
    if (!parse_header(text, h)) return false;
    s.name = h.name.empty() ? std::string(kUnnamed) : h.name;
    s.at_start = h.run_at == "document-start";
    info.version = h.version;
    info.description = h.description;
    // wanted: every allowed line as written; refused: every excluded one. s.allow and s.block are WebKit's lists.
    std::vector<std::string> wanted, refused;
    std::vector<std::string> hosts;  // of every allowed line, with its port
    bool narrow = false;             // an allowed line says more than WebKit can compare
    const auto allow = [&](const std::vector<std::string>& lines, bool glob) {
        for (const std::string& line : lines)
            for (const std::string& p : patterns_of(line, glob)) {
                detail::add_once(wanted, p);
                narrow = narrow || !detail::whole(p);
                detail::add_once(hosts, pattern_host(p));
                detail::add_once(s.allow, detail::for_webkit(p));
            }
    };
    const auto exclude = [&](const std::vector<std::string>& lines, bool glob) {
        for (const std::string& line : lines)
            for (std::string p : patterns_of(line, glob)) {
                // A fragment is never compared: such a line excludes more, never less.
                if (const std::size_t cut = p.find('#'); cut != std::string::npos) {
                    p.resize(cut);
                    if (p.back() != '*') p += '*';
                }
                detail::add_once(refused, p);
                // Else the line is only the script's to check: WebKit would leave out too much, or never match it.
                if (detail::may_block(p)) detail::add_once(s.block, p);
            }
    };
    allow(h.matches, false);
    allow(h.includes, true);
    exclude(h.exclude_matches, false);
    exclude(h.excludes, true);
    // A function of its own, as other script managers do it: "return" works and names do not meet other scripts'.
    s.code = "(function(){\n" + detail::clean_utf8(info.text) + "\n})();";
    if (narrow || !refused.empty()) {
        if (!narrow) wanted.clear();
        s.code = "(function(){\nif(!" + detail::guard_js(wanted, refused) + "return;\n" + s.code + "\n})();";
    }
    // An @include or @match that cannot be read only makes it run in fewer places; an exclusion would make it run in more.
    const auto unreadable = [](const std::vector<std::string>& lines, bool glob) {
        for (const std::string& line : lines)
            if (!detail::elsewhere(line) && patterns_of(line, glob).empty()) return true;
        return false;
    };
    info.bad_exclude = unreadable(h.exclude_matches, false) || unreadable(h.excludes, true);
    for (const std::string& host : hosts) {
        if (host == "*" || host.rfind("*:", 0) == 0) info.all_sites = true;
        else info.hosts.push_back(host);
    }
    // No list for WebKit at all. The page still says where it would have run.
    if (info.bad_exclude) s.allow.clear();
    for (const std::string& g : h.grants)
        if (g != "none") detail::add_once(info.needs, detail::one_line(g, 60));
    if (!h.requires_.empty()) info.needs.push_back("@require");
    if (!h.resources.empty()) info.needs.push_back("@resource");
    out = std::move(info);
    return true;
}

// ==================== STORE ====================
inline std::filesystem::path folder(const std::string& data_root) {
    return std::filesystem::path(data_root) / "userscripts";
}

// The only ids there are: "s" and hex digits. Nothing else ever becomes a file name, so no id leaves the folder.
inline bool valid_id(const std::string& id) {
    return id.size() >= 2 && id.size() <= 40 && id[0] == 's' && id.find_first_not_of("0123456789abcdef", 1) == std::string::npos;
}

namespace detail {

inline std::filesystem::path script_file(const std::filesystem::path& dir, const std::string& id) { return dir / (id + ".js"); }

// Newest first: an id begins with the time it was made.
inline std::vector<std::string> ids_in(const std::filesystem::path& dir) {
    std::vector<std::string> ids;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::filesystem::path& p = it->path();
        if (p.extension() == ".js" && valid_id(p.stem().string())) ids.push_back(p.stem().string());
    }
    std::sort(ids.begin(), ids.end(), std::greater<std::string>());
    return ids;
}

// The switches. False: the file is there but cannot be read, so it must not be replaced. Missing or empty: all off.
inline bool read_state(const std::filesystem::path& dir, std::map<std::string, bool>& on) {
    std::string text;
    const auto state = site_prefs_detail::read_state_file(dir / "state.tsv", text);
    if (state == site_prefs_detail::FileState::Unreadable) return false;
    if (state != site_prefs_detail::FileState::Ok) return true;
    for (std::size_t from = 0; from < text.size();) {
        std::size_t nl = text.find('\n', from);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(from, nl - from);
        from = nl + 1;
        const std::size_t tab = line.find('\t');
        if (tab != std::string::npos && valid_id(line.substr(0, tab))) on[line.substr(0, tab)] = line.substr(tab + 1) == "1";
    }
    return true;
}

inline bool write_state(const std::filesystem::path& dir, const std::map<std::string, bool>& on) {
    std::string text = "# PEROW user scripts\n";  // never empty
    for (const std::string& id : ids_in(dir)) {
        const auto found = on.find(id);
        text += id + (found != on.end() && found->second ? "\t1\n" : "\t0\n");
    }
    return platform::write_private_file(dir / "state.tsv", text, true);
}

inline bool read_text(const std::filesystem::path& file, std::string& out) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(file, ec);
    return !ec && size <= kMaxBytes && site_prefs_detail::read_state_file(file, out) == site_prefs_detail::FileState::Ok;
}

inline std::string new_id(const std::vector<std::string>& ids) {
    std::uint64_t now = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    // After the newest one there is, also when the clock went back.
    if (!ids.empty() && ids.front().size() >= 17)
        now = std::max<std::uint64_t>(now, std::strtoull(ids.front().substr(1, 16).c_str(), nullptr, 16) + 1);
    char buf[32];
    std::snprintf(buf, sizeof buf, "s%016llx%04x", static_cast<unsigned long long>(now),
                  static_cast<unsigned>(std::random_device{}() & 0xffffu));
    return buf;
}

}  // namespace detail

// The script that "Add" on its own page has just stored: the next drawing of perow://scripts points to it.
inline std::string& just_added() {
    static std::string id;
    return id;
}

// Every stored script with what the page shows, newest first. A file that cannot be read is left out, never removed.
inline std::vector<Info> list(const std::string& data_root) {
    std::vector<Info> out;
    const std::filesystem::path dir = folder(data_root);
    std::map<std::string, bool> on;
    if (!detail::read_state(dir, on)) on.clear();
    for (const std::string& id : detail::ids_in(dir)) {
        std::string text;
        Info info;
        if (!detail::read_text(detail::script_file(dir, id), text) || !read_info(text, info)) continue;
        info.script.id = id;
        // Without a website it is never on, whatever the file says.
        info.script.on = !info.script.by_hand && !info.script.allow.empty() && on[id];
        out.push_back(std::move(info));
    }
    return out;
}

inline std::vector<Script> all(const std::string& data_root) {
    std::vector<Script> out;
    // What has an exclusion that cannot be kept never comes out here, whatever its stored switch says.
    for (Info& info : list(data_root))
        if (!info.bad_exclude) out.push_back(std::move(info.script));
    return out;
}

// Stores a new script, always switched off.
inline std::string add(const std::string& data_root, const std::string& text, std::string& id_out, Take take) {
    id_out.clear();
    if (text.size() > kMaxBytes) return kTooLarge;
    if (take == Take::HeaderOnly) {
        // The same order as read_info(): a text that begins like a bookmarklet would be stored as one, header or not.
        std::string name, code;
        Header header;
        if (parse_bookmarklet(text, name, code) || !parse_header(text, header)) return kNoHeader;
    }
    Info info;
    if (!read_info(text, info)) return kNoHeader;
    if (info.script.by_hand && info.script.name.empty()) return kNoName;
    const std::filesystem::path dir = folder(data_root);
    if (!platform::ensure_private_dir(dir)) return kNotSaved;
    const platform::FolderLock lock(dir);
    std::map<std::string, bool> on;
    if (lock.busy() || !detail::read_state(dir, on)) return kNotSaved;
    const std::vector<std::string> ids = detail::ids_in(dir);
    if (ids.size() >= kMaxScripts) return kFull;
    const std::string id = detail::new_id(ids);
    const std::filesystem::path file = detail::script_file(dir, id);
    if (!platform::write_private_file(file, text, true)) return kNotSaved;
    on[id] = false;
    if (!detail::write_state(dir, on)) {
        std::error_code ec;
        std::filesystem::remove(file, ec);
        return kNotSaved;
    }
    id_out = id;
    return std::string();
}

inline std::string set_on(const std::string& data_root, const std::string& id, bool value) {
    if (!valid_id(id)) return kNotSaved;
    const std::filesystem::path dir = folder(data_root);
    const platform::FolderLock lock(dir);
    std::map<std::string, bool> on;
    std::string text;
    Info info;
    if (lock.busy() || !detail::read_state(dir, on) || !detail::read_text(detail::script_file(dir, id), text) ||
        !read_info(text, info) || info.script.by_hand) return kNotSaved;
    if (value && info.bad_exclude) return kBadExclude;
    if (value && info.script.allow.empty()) return kNoSites;
    on[id] = value;
    return detail::write_state(dir, on) ? std::string() : std::string(kNotSaved);
}

inline std::string remove(const std::string& data_root, const std::string& id) {
    if (!valid_id(id)) return kNotSaved;
    const std::filesystem::path dir = folder(data_root);
    const platform::FolderLock lock(dir);
    if (lock.busy()) return kNotSaved;
    std::error_code ec;
    std::filesystem::remove(detail::script_file(dir, id), ec);  // already gone is fine
    if (ec) return kNotSaved;
    std::map<std::string, bool> on;
    if (detail::read_state(dir, on) && on.erase(id)) detail::write_state(dir, on);
    return std::string();
}

}  // namespace horeyeus::user_scripts
