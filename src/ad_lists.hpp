#pragma once
// The block lists PEROW keeps up to date (by roman a. s. arco): which lists, when they are asked for and renewed, what a
// loaded file must look like, the name of the compiled filter, and the words for all of it. Pure: no GTK, no network,
// no files apart from what UserConfig looks at. Nothing is downloaded before the user said yes (mode() is Off).

#include "config.hpp"
#include "filter_list.hpp"
#include "ui_i18n.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

namespace horeyeus::ad_lists {

// ==================== THE QUESTION ====================
inline constexpr const char* kQuestion = "Block ads and trackers?";
inline constexpr const char* kExplain2 =
    "PEROW downloads two block lists from easylist.to and renews them about every four days. That server sees your "
    "internet address, like any website you visit, but nothing about you or the pages you open. Some websites may look "
    "broken or ask you to switch the blocker off. You can switch it off for each site.";
inline constexpr const char* kExplain3 =  // with German as interface language
    "PEROW downloads three block lists from easylist.to and renews them about every four days. That server sees your "
    "internet address, like any website you visit, but nothing about you or the pages you open. Some websites may look "
    "broken or ask you to switch the blocker off. You can switch it off for each site.";
inline constexpr const char* kYes = "Block ads and trackers";
inline constexpr const char* kNo = "Not now";

// ==================== STATE OF THE SETTING ====================
enum class Mode { Off, Own, OwnMissing, Auto };

inline Mode mode(const UserConfig& cfg) {
    if (!cfg.adblock_enabled) return Mode::Off;
    if (cfg.adblock_source == "auto") return Mode::Auto;
    return cfg.filter_list_file_exists() ? Mode::Own : Mode::OwnMissing;
}

// Not for who answered, has the kept lists, or already blocks with a list of their own.
inline bool should_ask(const UserConfig& cfg) {
    return !cfg.adblock_asked && cfg.adblock_source != "auto" && !(cfg.adblock_enabled && !cfg.filter_list_path.empty());
}

inline void answer(UserConfig& cfg, bool yes) {
    cfg.adblock_asked = true;
    cfg.adblock_enabled = yes;
    if (yes) cfg.adblock_source = "auto";
}

// The switch in Settings.
inline void switch_to(UserConfig& cfg, bool on) {
    cfg.adblock_asked = true;
    cfg.adblock_enabled = on;
    if (on && cfg.filter_list_path.empty() && cfg.adblock_source != "own") cfg.adblock_source = "auto";
}

inline void set_own_file(UserConfig& cfg, const std::string& path) {
    cfg.filter_list_path = UserConfig::valid_filter_list_path(path) ? path : "";
    if (!cfg.filter_list_path.empty()) {
        cfg.adblock_source = "own";
        cfg.adblock_asked = true;
    } else {
        cfg.adblock_source = cfg.adblock_source == "own" && cfg.adblock_enabled ? "auto" : "";
    }
}

// ==================== THE LISTS ====================
struct List {
    const char *id, *name, *file, *path;
    bool tracker;
};

inline bool german(const std::string& language) { return language.rfind("de", 0) == 0; }

inline std::vector<List> lists_for(const std::string& language) {
    std::vector<List> out = {
        {"easylist", "EasyList", "easylist.txt", "/easylist/easylist.txt", false},
        {"easyprivacy", "EasyPrivacy", "easyprivacy.txt", "/easylist/easyprivacy.txt", true},
    };
    if (german(language))
        out.push_back({"easylistgermany", "EasyList Germany", "easylistgermany.txt", "/easylistgermany/easylistgermany.txt", false});
    return out;
}

// A test server on this computer: "http://127.0.0.1:<port>", nothing else.
inline bool test_address(const std::string& url) {
    const std::string head = "http://127.0.0.1:";
    if (url.rfind(head, 0) != 0) return false;
    size_t i = head.size();
    while (i < url.size() && url[i] >= '0' && url[i] <= '9') ++i;
    return i > head.size() && (i == url.size() || url[i] == '/');
}

inline std::string address(const List& list, const std::string& test_base) {
    std::string base = "https://easylist.to";
    if (test_address(test_base)) {
        base = test_base;
        while (base.back() == '/') base.pop_back();
    }
    return base + list.path;
}

// ==================== FETCHING ====================
constexpr size_t kMinBytes = 50 * 1024;
constexpr size_t kMaxBytes = 10 * 1024 * 1024;
constexpr int kMaxRedirects = 5;

// Nothing that tells the user apart: no cookies, no referrer, no ETag and no If- header. -q comes first, so that no
// .curlrc can add one. With Tor, `socks_proxy` is the proxy of the feeds (feeds::fetch::socks_proxy).
inline std::vector<std::string> curl_args(const std::string& url, const std::string& user_agent, const std::string& socks_proxy,
                                          const std::string& out_file, int seconds) {
#if defined(_WIN32)
    const std::string curl_bin = "curl.exe";
#else
    const std::string curl_bin = "curl";
#endif
    const std::string proto = test_address(url) ? "=http,https" : "=https";
    std::vector<std::string> args = {curl_bin, "-q", "--silent", "--fail", "--globoff", "--compressed", "--location",
                                     "--proto", proto, "--proto-redir", proto, "--max-redirs", std::to_string(kMaxRedirects),
                                     "--max-time", std::to_string(seconds), "--connect-timeout", "10",
                                     "--max-filesize", std::to_string(kMaxBytes), "--user-agent", user_agent,
                                     "-H", "Accept: text/plain,*/*;q=0.5"};
    if (!socks_proxy.empty()) args.insert(args.end(), {"--proxy", socks_proxy, "--noproxy", ""});
    args.insert(args.end(), {"-o", out_file, url});
    return args;
}

// ==================== WHAT A LOADED FILE MUST LOOK LIKE ====================
enum class Verdict { Take, Refuse, KeepOld };

// The lines that are rules: not empty, no comment, no header.
inline size_t rule_lines(const std::string& text) {
    size_t count = 0;
    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        size_t at = start;
        while (at < end && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r')) ++at;
        if (at < end && text[at] != '!' && text[at] != '[') ++count;
        start = end + 1;
    }
    return count;
}

// `halves` counts the answers in a row with less than half of the old rules: the third one is believed.
inline Verdict check(const std::string& text, size_t new_rules, size_t old_rules, int& halves) {
    if (text.size() < kMinBytes || text.size() > kMaxBytes || text.rfind("[Adblock Plus", 0) != 0 ||
        !filter_list_detail::valid_utf8(text)) {
        halves = 0;
        return Verdict::Refuse;
    }
    if (new_rules < old_rules / 2 + old_rules % 2 && halves < 2) {
        ++halves;
        return Verdict::KeepOld;
    }
    halves = 0;
    return Verdict::Take;
}

// ==================== STATE FILE ====================
struct Stored {
    std::string id, hash;
    size_t lines = 0;
    int halves = 0;
};

struct State {
    int64_t renewed = 0, tried = 0, due = 0;
    std::string problem;  // "", "offline", "refused"
    size_t rules = 0, left_out = 0;
    std::string rules_for;
    std::vector<Stored> lists;
};

namespace detail {
// Reads the JSON that write_state() writes; `ok` turns false at the first thing that does not fit.
struct Reader {
    const std::string& s;
    size_t at = 0;
    bool ok = true;

    void space() {
        while (at < s.size() && (s[at] == ' ' || s[at] == '\n' || s[at] == '\r' || s[at] == '\t')) ++at;
    }
    bool take(char c) {
        space();
        if (!ok || at >= s.size() || s[at] != c) return false;
        ++at;
        return true;
    }
    void need(char c) {
        if (!take(c)) ok = false;
    }
    std::string text() {
        std::string out;
        need('"');
        while (ok && at < s.size() && s[at] != '"') {
            char c = s[at++];
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (at >= s.size()) break;
            c = s[at++];
            if (c == 'n') out.push_back('\n');
            else if (c == 'r') out.push_back('\r');
            else if (c == 't') out.push_back('\t');
            else if (c == '"' || c == '\\') out.push_back(c);
            else if (c == 'u' && at + 4 <= s.size()) {  // only control characters are written so
                out.push_back(static_cast<char>(std::strtol(s.substr(at, 4).c_str(), nullptr, 16)));
                at += 4;
            } else ok = false;
        }
        need('"');
        return out;
    }
    int64_t number() {
        space();
        int64_t n = 0;
        size_t digits = 0;
        while (at < s.size() && s[at] >= '0' && s[at] <= '9' && digits < 18) n = n * 10 + (s[at++] - '0'), ++digits;
        if (!digits || (at < s.size() && s[at] >= '0' && s[at] <= '9')) ok = false;
        return n;
    }
    // {"key":value,...}; `value` reads the value of a key.
    template <class F>
    void object(F value) {
        need('{');
        if (take('}')) return;
        do {
            const std::string key = text();
            need(':');
            if (ok) value(key);
        } while (ok && take(','));
        need('}');
    }
};
}  // namespace detail

inline std::string write_state(const State& state) {
    using filter_list_detail::json_string;
    const auto text = [](const std::string& s) {
        std::string out;
        json_string(out, s);
        return out;
    };
    std::string out = "{\"renewed\":" + std::to_string(state.renewed) + ",\"tried\":" + std::to_string(state.tried) +
                      ",\"due\":" + std::to_string(state.due) + ",\"problem\":" + text(state.problem) +
                      ",\"rules\":" + std::to_string(state.rules) + ",\"left_out\":" + std::to_string(state.left_out) +
                      ",\"rules_for\":" + text(state.rules_for) + ",\"lists\":[";
    for (size_t i = 0; i < state.lists.size(); ++i) {
        const Stored& l = state.lists[i];
        out += std::string(i ? "," : "") + "{\"id\":" + text(l.id) + ",\"hash\":" + text(l.hash) +
               ",\"lines\":" + std::to_string(l.lines) + ",\"halves\":" + std::to_string(l.halves) + "}";
    }
    return out + "]}\n";
}

// Damaged text: an empty State.
inline State read_state(const std::string& json) {
    State state;
    detail::Reader r{json};
    r.object([&](const std::string& key) {
        if (key == "renewed") state.renewed = r.number();
        else if (key == "tried") state.tried = r.number();
        else if (key == "due") state.due = r.number();
        else if (key == "problem") state.problem = r.text();
        else if (key == "rules") state.rules = static_cast<size_t>(r.number());
        else if (key == "left_out") state.left_out = static_cast<size_t>(r.number());
        else if (key == "rules_for") state.rules_for = r.text();
        else if (key == "lists") {
            r.need('[');
            if (r.take(']')) return;
            do {
                Stored l;
                r.object([&](const std::string& k) {
                    if (k == "id") l.id = r.text();
                    else if (k == "hash") l.hash = r.text();
                    else if (k == "lines") l.lines = static_cast<size_t>(r.number());
                    else if (k == "halves") l.halves = static_cast<int>(r.number() % 100);
                    else r.ok = false;
                });
                state.lists.push_back(std::move(l));
            } while (r.ok && state.lists.size() < 16 && r.take(','));
            r.need(']');
        } else {
            r.ok = false;
        }
    });
    r.space();
    if (!r.ok || r.at != json.size() || (!state.problem.empty() && state.problem != "offline" && state.problem != "refused"))
        return State();
    return state;
}

// ==================== WHEN ====================
constexpr int64_t kDay = 86400;
constexpr int64_t kEvery = 4 * kDay;
constexpr int64_t kRetry = 6 * 3600;

inline int64_t next_due(int64_t now, uint32_t random) { return now + kEvery + random % (kDay + 1); }

// A time that cannot be from this clock (it was set back) does not hold anything up.
inline bool due(const State& state, int64_t now) {
    if (!state.problem.empty()) return state.tried > now || now - state.tried >= kRetry;
    return state.due <= now || state.due - now > kEvery + kDay;
}

inline int first_wait_seconds(uint32_t random) { return 300 + static_cast<int>(random % 601); }

// ==================== NAME OF THE COMPILED FILTER ====================
inline std::string content_hash(const std::string& text) { return filter_list_detail::fnv1a_hex(text); }

inline std::string filter_name(const std::string& kind, const std::string& lists_hash, const std::string& engine_version) {
    std::string out;
    for (char c : kind)
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') out.push_back(c);
    return out + "-" + content_hash(lists_hash + "\n" + std::to_string(kConverterVersion) + "\n" + engine_version);
}

// ==================== WHAT THE PAGES SHOW ====================
// What this run knows. UI thread only.
struct Live {
    bool loading = false, ready = false;
    State state;
    std::string own_problem;  // what went wrong with the user's own file, as an English sentence
};
inline Live& live() {
    static Live l;
    return l;
}

struct View {
    std::string state;  // off | loading | ready | offline | refused | own | own_missing
    std::string text, lists_line, left_line;
    bool renew = false, retry = false;
};

namespace detail {
inline std::string grouped(size_t n) {
    std::string out = std::to_string(n);
    for (size_t at = out.size(); at > 3; at -= 3) out.insert(at - 3, ",");
    return out;
}
// "2 January, 14:05" in local time; "" for a time that cannot be shown.
inline std::string day_and_time(int64_t when) {
    static const char* const months[] = {"January", "February", "March",     "April",   "May",      "June",
                                         "July",    "August",   "September", "October", "November", "December"};
    const std::time_t t = static_cast<std::time_t>(when);
    std::tm tm{};
#if defined(_WIN32)
    if (localtime_s(&tm, &t) != 0) return {};
#else
    if (!localtime_r(&t, &tm)) return {};
#endif
    const auto two = [](int v) { return (v < 10 ? "0" : "") + std::to_string(v); };
    return std::to_string(tm.tm_mday) + " " + months[tm.tm_mon] + ", " + two(tm.tm_hour) + ":" + two(tm.tm_min);
}
// The file name of a path, at most 80 bytes and not cut inside a character.
inline std::string short_name(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    if (name.size() > 80) {
        size_t end = 80;
        while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) --end;
        name = name.substr(0, end) + "…";
    }
    return name;
}
inline std::string script_string(const std::string& s) {
    static const char* const hex = "0123456789abcdef";
    std::string out = "\"";
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == '"' || c == '\\') out.push_back('\\'), out.push_back(static_cast<char>(c));
        else if (c < 0x20 || c == 0x7f || c == '<' || c == '>' || c == '&' || c == '\'')
            out += "\\x", out.push_back(hex[c >> 4]), out.push_back(hex[c & 15]);
        else if (s.compare(i, 3, "\xe2\x80\xa8") == 0) out += "\\u2028", i += 2;
        else if (s.compare(i, 3, "\xe2\x80\xa9") == 0) out += "\\u2029", i += 2;
        else out.push_back(static_cast<char>(c));
    }
    return out + "\"";
}
}  // namespace detail

inline View view(const UserConfig& cfg, const Live& now, const std::string& language) {
    using ui_i18n::say;
    View v;
    switch (mode(cfg)) {
        case Mode::Off:
            v.state = "off";
            v.text = say(std::string(german(language) ? "Three" : "Two") +
                         " block lists from easylist.to, renewed about every four days. Off: nothing is downloaded.");
            return v;
        case Mode::Own:
            v.state = "own";
            v.text = say(now.own_problem.empty() ? "Uses your list file " + detail::short_name(cfg.filter_list_path) + "."
                                                 : now.own_problem);
            return v;
        case Mode::OwnMissing:
            v.state = "own_missing";
            v.text = say("Switched on, but your list file was not found. Nothing is blocked.");
            return v;
        case Mode::Auto:
            break;
    }
    v.renew = true;
    if (!now.loading && now.state.problem == "offline") {
        v.state = "offline";
        v.text = say("The lists could not be loaded. PEROW tries again later.");
        v.retry = true;
    } else if (!now.loading && now.state.problem == "refused") {
        v.state = "refused";
        v.text = say("The new list looks damaged. PEROW keeps the old one.");
    } else if (!now.loading && now.ready) {
        v.state = "ready";
        v.text = say("Ready: ads and trackers are blocked.");
    } else {
        v.state = "loading";
        v.text = say("Getting the lists…");
    }
    v.lists_line = say(german(language) ? "EasyList, EasyList Germany and EasyPrivacy." : "EasyList and EasyPrivacy.");
    if (now.state.renewed > 0) {
        const std::string when = say(detail::day_and_time(now.state.renewed));
        if (!when.empty()) v.lists_line += " " + say("Renewed " + when + ".");
    }
    if (now.state.rules > 0) v.lists_line += " " + say(detail::grouped(now.state.rules) + " rules.");
    if (now.state.left_out == 1) v.left_line = say("1 rule did not fit and is not used.");
    else if (now.state.left_out > 1) v.left_line = say(detail::grouped(now.state.left_out) + " rules did not fit and are not used.");
    return v;
}

inline std::string view_js(const View& v) {
    using detail::script_string;
    return "if(window.adblockStatus)adblockStatus({state:" + script_string(v.state) + ",text:" + script_string(v.text) +
           ",lists_line:" + script_string(v.lists_line) + ",left_line:" + script_string(v.left_line) +
           ",renew:" + (v.renew ? "true" : "false") + ",retry:" + (v.retry ? "true" : "false") + "});";
}

}  // namespace horeyeus::ad_lists
