#pragma once
// Loads the feeds of perow://feeds (by roman a. s. arco). Blocking: run it on a worker thread, never on the UI thread.
// Only addresses the user added or typed are contacted, plus the one feed link a typed web page names. Same mechanism as
// the site icons: curl through the updater's argv runner (no shell). No cookies, no sign-ins, no referrer, redirects by
// hand. With Tor on, everything goes through the Tor proxy or nothing is loaded: there is never a direct request.

#include "ai_agent.hpp"
#include "feeds_api.hpp"
#include "https_only.hpp"
#include "tor_proxy.hpp"
#include "updater.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace horeyeus::feeds::fetch {

constexpr int kMaxRedirects = 5;
constexpr size_t kMaxBytes = 2 * 1024 * 1024;
constexpr int kSeconds = 20;                 // for one feed, redirects included
constexpr size_t kParallel = 4;
constexpr size_t kMaxFeeds = 100;
constexpr size_t kMaxChoices = 20;
constexpr int64_t kStaleSeconds = 30 * 60;

// The sentences shown at the address field. The list of feeds keeps the reason without the full stop.
constexpr const char* kBadAddress = "Enter an address that starts with https:// or http://.";
constexpr const char* kNoFeed = "This website offers no feed.";
constexpr const char* kNotAFeed = "This is not a feed.";
constexpr const char* kNotReachable = "Not reachable.";
constexpr const char* kHaveIt = "You already have this feed.";
constexpr const char* kFull = "You have 100 feeds. Remove one to add another.";
constexpr const char* kTorNotReady = "Tor is not ready. Nothing was loaded.";
constexpr const char* kTypeIt = "Type the address of a feed in your own network yourself.";
constexpr const char* kNormalTab = "Open Feeds in a normal tab to add or refresh feeds.";

// A time in the future means the clock was set back: asked again.
// The page counts its due feeds by the same rule.
inline bool due(int64_t tried, int64_t now) { return tried <= 0 || tried > now || now - tried >= kStaleSeconds; }

// ==================== ADDRESSES ====================
// The address as it may be requested: http or https, no sign-in in it, no space or control character. "" otherwise.
inline std::string clean_address(const std::string& raw) {
    const size_t a = raw.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const std::string s = raw.substr(a, raw.find_last_not_of(" \t\r\n") - a + 1);
    if (s.size() > 2048) return {};
    for (unsigned char c : s)
        if (c <= 0x20 || c == 0x7f || c == '"' || c == '<' || c == '>' || c == '\\') return {};
    const size_t se = s.find("://");
    if (se == std::string::npos) return {};
    std::string scheme = s.substr(0, se);
    for (char& c : scheme) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (scheme != "http" && scheme != "https") return {};
    const size_t end = s.find_first_of("/?#", se + 3);
    const std::string auth = s.substr(se + 3, end == std::string::npos ? std::string::npos : end - se - 3);
    if (auth.empty() || auth.front() == ':' || auth.find_first_of("@%") != std::string::npos) return {};
    return scheme + s.substr(se);
}

// True for an address on the public web. `resolve` also checks what the name resolves to (never with Tor, so that no name
// is looked up outside the proxy). The port does not matter.
inline bool public_address(const std::string& url, bool resolve) {
    const std::string clean = clean_address(url);
    if (clean.empty()) return false;
    const size_t start = clean.find("://") + 3;
    const size_t end = clean.find_first_of("/?#", start);
    std::string host = clean.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (host.front() == '[') {  // an IPv6 number
        const size_t close = host.find(']');
        return close != std::string::npos && ai::address_is_public(host.substr(1, close - 1));
    }
    host = host.substr(0, host.find(':'));
    if (host.find_first_not_of("0123456789.") == std::string::npos)  // a leading 0 means octal to curl: not trusted
        for (size_t i = 0; i + 1 < host.size(); ++i)
            if (host[i] == '0' && host[i + 1] != '.' && (i == 0 || host[i - 1] == '.')) return false;
    return ai::is_public_http_url("http://" + host + "/", resolve);
}

// What an address leads to. Unchecked: a name curl rewrites, so it can be neither checked nor pinned.
// Refused: a name that was not found, or that answers with public and private addresses.
enum class Reach { Refused, Public, Private, Unchecked };

// One look-up; `pin` gets the curl entry that holds the request to its answer. With Tor nothing is looked up: a name
// then counts as public, unless it is localhost, has no dot or ends like a name of a home network.
inline Reach reach(const std::string& url, bool tor, std::string& pin) {
    pin.clear();
    const Reach written = public_address(url, false) ? Reach::Public : Reach::Private;
    const size_t start = url.find("://") + 3;
    const size_t end = url.find_first_of("/?#", start);
    std::string host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (tor || host.empty() || host.front() == '[') return written;
    host = host.substr(0, host.find(':'));
    for (char& c : host) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (std::any_of(host.begin(), host.end(), [](char c) { return static_cast<unsigned char>(c) >= 0x80; })) return Reach::Unchecked;
    if (host.find_first_not_of("0123456789.") == std::string::npos) return written;  // a number: nothing to look up
    std::vector<std::string> addresses;
    if (!ai::lookup_fn()(host, addresses) || addresses.empty()) return Reach::Refused;
    const auto open = std::count_if(addresses.begin(), addresses.end(), ai::address_is_public);
    if (open != 0 && static_cast<size_t>(open) != addresses.size()) return Reach::Refused;
    pin = ai::resolve_entry(url, addresses);
    if (pin.empty()) return Reach::Refused;
    return open != 0 ? Reach::Public : Reach::Private;
}

// The check of one step of a request, and the curl entry that pins it: the name is looked up once and both use that
// answer. False: not to be requested. `from_public` says that an earlier step was on the public web and is set once one
// is; only an address the user typed for his own network may lead to a private one.
inline bool checked_step(const std::string& url, bool tor, bool& from_public, std::string& pin) {
    const Reach to = reach(url, tor, pin);
    if (to == Reach::Refused) return false;
    if (to == Reach::Unchecked && from_public) return false;  // only as typed, never led to
    const bool is_public = to != Reach::Private;
    if (from_public && !is_public) return false;
    from_public = from_public || is_public;
    return true;
}

// A public address never leads to a private or local one. An address the user typed for his own network does.
// Without `resolve` (Tor) no name is looked up.
inline bool redirect_allowed(const std::string& from, const std::string& to, bool resolve) {
    bool from_public = false;
    std::string pin;
    const std::string a = clean_address(from), b = clean_address(to);
    return !a.empty() && !b.empty() && checked_step(a, !resolve, from_public, pin) && checked_step(b, !resolve, from_public, pin);
}

// ==================== STOPPING ====================
// Tor switched on for the whole browser: what was started before must not go on without it.
using Stop = std::shared_ptr<std::atomic<bool>>;

namespace stop_detail {
inline std::mutex& guard() {
    static std::mutex m;
    return m;
}
inline Stop& current() {
    static Stop flag = std::make_shared<std::atomic<bool>>(false);
    return flag;
}
}  // namespace stop_detail

// The flag of the loads that start now.
inline Stop stop_flag() {
    const std::lock_guard<std::mutex> lock(stop_detail::guard());
    return stop_detail::current();
}

// Stops every load that runs now; later ones get a new flag.
inline void stop_all() {
    const std::lock_guard<std::mutex> lock(stop_detail::guard());
    stop_detail::current()->store(true);
    stop_detail::current() = std::make_shared<std::atomic<bool>>(false);
}

// From a Tor or isolated tab nothing is loaded. With Tor for the whole browser every tab is one and all goes through Tor.
inline bool tab_may_load(bool tor_whole_browser, bool isolated, bool tor_tab) {
    return tor_whole_browser || (!isolated && !tor_tab);
}

// ==================== ONE REQUEST ====================
struct Policy {
    std::string user_agent;
    bool tor = false;          // Tor for the whole browser, or the page stands in a Tor tab
    std::string tor_proxy;     // "socks5://127.0.0.1:<port>"
    bool private_tab = false;  // the page stands in an isolated or Tor tab
    UserConfig rules;          // for "only over a secure connection"
    https_only::Hosts allowed; // hosts allowed without it until PEROW closes
    Stop stop;                 // nothing is requested once it is set, and the running curl is killed
    bool stopped() const { return stop && stop->load(); }
};

// The proxy argument for curl: names are resolved by Tor. "" when `uri` is not the local Tor proxy.
inline std::string socks_proxy(const std::string& uri) {
    for (const char* prefix : {"socks5://127.0.0.1:", "socks5h://127.0.0.1:"}) {
        const std::string p = prefix;
        if (uri.size() > p.size() && uri.compare(0, p.size(), p) == 0) return "socks5h://" + uri.substr(uri.find("://") + 3);
    }
    return {};
}

inline bool tor_ready(const Policy& policy) {
    if (!policy.tor) return true;
    const std::string proxy = socks_proxy(policy.tor_proxy);
    return !proxy.empty() && TorManager::is_local_port_open(std::atoi(proxy.c_str() + proxy.rfind(':') + 1));
}

// The https form of an http address when only secure connections are allowed: it is never asked for over http.
inline std::string secured(const Policy& policy, const std::string& url) {
    if (!https_only::applies(policy.rules, url, policy.allowed, policy.private_tab)) return url;
    return https_only::secure_form(url);
}

inline std::vector<std::string> curl_args(const std::string& url, const std::string& user_agent, const std::string& proxy,
                                          int seconds, const std::string& resolve = {}) {
#if defined(_WIN32)
    const std::string curl_bin = "curl.exe";
#else
    const std::string curl_bin = "curl";
#endif
    // -q comes first: no .curlrc may add cookies or anything else. No cookie options and no --referer: curl sends neither.
    std::vector<std::string> args = {curl_bin, "-q", "--silent", "--fail", "--globoff", "--compressed", "--proto", "=http,https",
                                     "--max-time", std::to_string(seconds), "--connect-timeout", "10",
                                     "--max-filesize", std::to_string(kMaxBytes), "--user-agent", user_agent,
                                     "-H", "Accept: application/rss+xml,application/atom+xml,application/xml;q=0.9,"
                                           "text/xml;q=0.9,text/html;q=0.8,*/*;q=0.5"};
    if (!proxy.empty()) args.insert(args.end(), {"--proxy", proxy, "--noproxy", ""});  // NO_PROXY must not open a way past
    if (!resolve.empty()) args.insert(args.end(), {"--resolve", resolve});  // curl must not look the name up again
    args.insert(args.end(), {"-w", "\n__HXF__%{http_code} %{redirect_url}", url});
    return args;
}

using Runner = std::function<void(const std::vector<std::string>& args, std::string& out, int& exit_code)>;

struct Answer {
    std::string error;  // "" = `body` is the answer
    std::string body;
    std::string final_url;
    bool from_public = false;  // a step of the request was on the public web: what it names must be there too
    bool stopped = false;      // Policy::stop was set: not a failure of the feed
};

// One GET, redirects followed by hand (at most kMaxRedirects, every hop checked). `run` is replaced in tests only.
// `public_only`: the address was named by a public web page, not typed, so it may not be a private one.
inline Answer get(const std::string& address, const Policy& policy, const Runner& run = {}, bool public_only = false) {
    Answer answer;
    answer.error = kNotReachable;
    const std::string proxy = policy.tor ? socks_proxy(policy.tor_proxy) : std::string();
    if (policy.tor && proxy.empty()) {
        answer.error = kTorNotReady;
        return answer;
    }
    std::string cur = clean_address(address);
    if (cur.empty()) return answer;
    cur = secured(policy, cur);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(kSeconds);
    bool from_public = public_only;
    for (int hop = 0; hop <= kMaxRedirects; ++hop) {
        std::string pin;
        answer.stopped = policy.stopped();  // before the look-up, and again before the request
        if (answer.stopped || !checked_step(cur, policy.tor, from_public, pin)) return answer;
        answer.stopped = policy.stopped();
        if (answer.stopped) return answer;
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) return answer;
        const std::vector<std::string> args = curl_args(cur, policy.user_agent, proxy, static_cast<int>((left + 999) / 1000), pin);
        std::string out;
        int code = -1;
        if (run) run(args, out, code);
        else updater::detail::run_argv(args, &out, &code, policy.stop.get());
        answer.stopped = policy.stopped();
        if (answer.stopped) return answer;
        const size_t mark = out.rfind("\n__HXF__");
        if (mark == std::string::npos) return answer;  // no answer, or more than the runner keeps
        const std::string info = out.substr(mark + 8);
        out.erase(mark);
        const int status = std::atoi(info.c_str());
        const size_t sp = info.find(' ');
        std::string next = sp == std::string::npos ? std::string() : info.substr(sp + 1);
        while (!next.empty() && (next.back() == '\n' || next.back() == '\r')) next.pop_back();
        if (status >= 300 && status < 400 && !next.empty()) {
            const std::string to = clean_address(next);
            if (to.empty()) return answer;
            cur = secured(policy, to);  // checked at the top of the loop
            continue;
        }
        if (code != 0 || status < 200 || status >= 300 || out.size() > kMaxBytes) return answer;
        answer.error.clear();
        answer.body = std::move(out);
        answer.final_url = cur;
        answer.from_public = from_public;
        return answer;
    }
    return answer;  // too many redirects
}

// ==================== WEB PAGES WITH FEEDS ====================
inline std::string lowered(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline bool looks_like_html(const std::string& body) {
    const std::string head = lowered(body.substr(0, 2048));
    return head.find("<!doctype html") != std::string::npos || head.find("<html") != std::string::npos;
}

// The <link ...> elements of a page, each as written.
inline std::vector<std::string> link_tags(const std::string& html) {
    const std::string low = lowered(html);
    std::vector<std::string> tags;
    size_t end = 0;  // the ">" found last stays the next one until a tag starts behind it: one pass
    for (size_t at = low.find("<link"); at != std::string::npos && tags.size() < 200; at = low.find("<link", at + 5)) {
        if (end <= at) end = html.find('>', at);
        if (end == std::string::npos) break;
        if (end - at <= 4096) tags.push_back(html.substr(at, end - at + 1));
    }
    return tags;
}

// The page's <base ...>, "" when none: the links are relative to it.
inline std::string base_tag(const std::string& html) {
    const size_t at = lowered(html).find("<base");
    const size_t end = at == std::string::npos ? at : html.find('>', at);
    return end == std::string::npos || end - at > 4096 ? std::string() : html.substr(at, end - at + 1);
}

// The title="..." of one element with the common entities decoded, "" when it has none.
inline std::string tag_title(const std::string& tag) {
    const std::string low = lowered(tag);
    for (size_t at = low.find("title"); at != std::string::npos; at = low.find("title", at + 5)) {
        if (at == 0 || !std::isspace(static_cast<unsigned char>(low[at - 1]))) continue;
        size_t i = at + 5;
        while (i < tag.size() && std::isspace(static_cast<unsigned char>(tag[i]))) ++i;
        if (i >= tag.size() || tag[i] != '=') continue;
        ++i;
        while (i < tag.size() && std::isspace(static_cast<unsigned char>(tag[i]))) ++i;
        if (i >= tag.size() || (tag[i] != '"' && tag[i] != '\'')) return {};
        const size_t close = tag.find(tag[i], i + 1);
        if (close == std::string::npos) return {};
        std::string out = tag.substr(i + 1, std::min<size_t>(close - i - 1, 200));
        for (const auto& e : {std::make_pair("&quot;", "\""), std::make_pair("&#39;", "'"), std::make_pair("&lt;", "<"),
                              std::make_pair("&gt;", ">"), std::make_pair("&amp;", "&")})
            for (size_t p = out.find(e.first); p != std::string::npos; p = out.find(e.first, p + 1))
                out.replace(p, std::string(e.first).size(), e.second);
        return out;
    }
    return {};
}

// ==================== ADDING AND REFRESHING ====================
// One writer of the loaded feeds at a time: an added address and running loads work beside each other.
inline std::mutex& writing() {
    static std::mutex m;
    return m;
}

struct Added {
    std::string error;                                         // "" = added, or `choices` to ask with
    std::vector<std::pair<std::string, std::string>> choices;  // address and title: a web page with several feeds
    bool stopped = false;                                      // Policy::stop was set: nothing is said or stored
};

// The page marks an address that was not typed into its field (from "?add=" or a choice) with a "?" before it.
inline bool take_mark(std::string& value) {
    if (value.empty() || value.front() != '?') return false;
    value.erase(0, 1);
    return true;
}

// The links of a page in the user's own network that he typed. Choosing one of them may lead there, marked or not.
namespace offered_detail {
inline std::mutex& guard() {
    static std::mutex m;
    return m;
}
inline std::set<std::string>& links() {
    static std::set<std::string> all;
    return all;
}
}  // namespace offered_detail

inline void offer(const std::vector<std::string>& urls) {
    const std::lock_guard<std::mutex> lock(offered_detail::guard());
    if (offered_detail::links().size() > 200) offered_detail::links().clear();
    offered_detail::links().insert(urls.begin(), urls.end());
}

inline bool offered(const std::string& url) {
    const std::lock_guard<std::mutex> lock(offered_detail::guard());
    return offered_detail::links().count(url) != 0;
}

// Adds what was typed: a feed, or a web page that names exactly one. Nothing is stored unless a feed was read.
// `marked`: the address was not typed by the user, so it may not be one of his own network.
inline Added add_address(const std::string& data_root, const std::string& typed, const Policy& policy, int64_t now,
                         const Runner& run = {}, bool marked = false) {
    Added res;
    std::string url = clean_address(typed);
    if (url.empty()) {
        res.error = kBadAddress;
        return res;
    }
    const std::vector<Feed> have = feeds::feeds(data_root);
    auto known = [&](const std::string& u) {
        return std::any_of(have.begin(), have.end(), [&](const Feed& f) { return f.url == u; });
    };
    if (known(url) || have.size() >= kMaxFeeds) {
        res.error = known(url) ? kHaveIt : kFull;
        return res;
    }
    const bool public_only = marked && !offered(url);
    if (public_only && !policy.stopped()) {
        std::string pin;
        const Reach to = reach(url, policy.tor, pin);
        if (to == Reach::Private || to == Reach::Unchecked) {
            res.error = kTypeIt;
            return res;
        }
    }
    Answer page = get(url, policy, run, public_only);
    res.stopped = page.stopped;
    if (!page.error.empty()) {
        res.error = page.error;
        return res;
    }
    Parsed got = feeds::parse(page.body, page.final_url);
    if (!got.ok) {
        std::vector<std::string> links;
        for (const std::string& link : feeds::find_feed_links(page.body, page.final_url)) {
            res.stopped = policy.stopped();  // the check of a link looks its name up
            if (res.stopped) {
                res.error = kNotReachable;
                return res;
            }
            const std::string c = clean_address(link);
            if (c.empty() || (page.from_public && !public_address(c, !policy.tor))) continue;
            if (links.size() < kMaxChoices && std::find(links.begin(), links.end(), c) == links.end()) links.push_back(c);
        }
        if (links.empty()) {
            res.error = looks_like_html(page.body) ? kNoFeed : kNotAFeed;
            return res;
        }
        if (links.size() > 1) {
            std::map<std::string, std::string> titles;
            const std::string base = base_tag(page.body);
            for (const std::string& tag : link_tags(page.body))
                for (const std::string& link : feeds::find_feed_links(base + tag, page.final_url))
                    titles.emplace(clean_address(link), tag_title(tag));
            for (const std::string& link : links) res.choices.push_back({link, titles[link]});
            if (!page.from_public) offer(links);
            return res;
        }
        url = links.front();
        if (known(url)) {
            res.error = kHaveIt;
            return res;
        }
        const Answer feed = get(url, policy, run, page.from_public);
        res.stopped = feed.stopped;
        if (!feed.error.empty()) {
            res.error = feed.error;
            return res;
        }
        got = feeds::parse(feed.body, feed.final_url);
        if (!got.ok) {
            res.error = kNotAFeed;
            return res;
        }
    }
    const std::lock_guard<std::mutex> lock(writing());
    res.error = feeds::add(data_root, url, got.title);
    if (res.error.empty()) feeds::store(data_root, url, got, "", now);
    return res;
}

// The feeds to load now. `tried_here` holds the attempts of this run: a time that could not be written to disk must not
// make the page load its feeds again and again.
inline std::vector<std::string> wanted(const std::vector<Feed>& all, const std::map<std::string, int64_t>& tried_here,
                                       bool only_due, int64_t now) {
    std::vector<std::string> urls;
    for (const Feed& f : all) {
        const auto it = tried_here.find(f.url);
        const int64_t tried = std::max(f.tried, it == tried_here.end() ? int64_t{0} : it->second);
        if (!only_due || due(tried, now)) urls.push_back(f.url);
    }
    return urls;
}

// Loads each address, kParallel at a time. A failed one keeps its old entries; its time of the attempt is stored too.
// The stored time is the one of the answer, so that the page sees a load it asked for as newer than its question.
// Returns the addresses that were not loaded because of Policy::stop: nothing is stored for them.
inline std::vector<std::string> refresh(const std::string& data_root, const std::vector<std::string>& urls, const Policy& policy,
                                        const Runner& run = {}) {
    std::atomic<size_t> next{0};
    std::vector<std::string> left;
    auto work = [&]() {
        for (size_t i = next++; i < urls.size(); i = next++) {
            const Answer answer = get(urls[i], policy, run);
            Parsed got;
            std::string error;
            if (!answer.error.empty()) error = "Not reachable";
            else {
                got = feeds::parse(answer.body, answer.final_url);
                if (!got.ok) error = "This is not a feed";
            }
            const std::lock_guard<std::mutex> lock(writing());
            if (answer.stopped) left.push_back(urls[i]);
            else feeds::store(data_root, urls[i], got, error, static_cast<int64_t>(std::time(nullptr)));
        }
    };
    std::vector<std::thread> threads;
    for (size_t i = 1; i < std::min(kParallel, urls.size()); ++i) threads.emplace_back(work);
    work();
    for (std::thread& t : threads) t.join();
    return left;
}

// ==================== THE WEBSITE ON SCREEN ====================
// The first feed the page on screen names, "" when none.
inline const char* page_feed_script() {
    return "(function(){try{var l=document.querySelector('link[rel~=\"alternate\" i][type=\"application/rss+xml\" i][href],"
           "link[rel~=\"alternate\" i][type=\"application/atom+xml\" i][href],"
           "link[rel~=\"alternate\" i][type=\"application/rdf+xml\" i][href]');return l?String(l.href).slice(0,2049):'';}"
           "catch(_){return '';}})()";
}

}  // namespace horeyeus::feeds::fetch
