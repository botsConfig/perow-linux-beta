#pragma once
// What the warning on copycat websites keeps and counts, without a window: which visits make a site known, the lists a
// check reads, the answers "I know this site" with their file, and the list of them on the Settings page. Logic for all
// ports; the bar is gtk_copycat.hpp. Nothing here writes a log or asks a service.

#include "copycat.hpp"
#include "save_later.hpp"  // platform.hpp: FolderLock, write_private_file

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace horeyeus::copycat {

// ==================== VISITS ====================
// The calendar day of a time, on this computer's clock; only compared with other days.
inline long local_day(std::int64_t unix_seconds) {
    const std::time_t t = static_cast<std::time_t>(unix_seconds);
    std::tm tm{};
#if defined(_WIN32)
    if (localtime_s(&tm, &t) != 0) return 0;
#else
    if (!localtime_r(&t, &tm)) return 0;
#endif
    return static_cast<long>(tm.tm_year) * 400 + tm.tm_yday;
}

// One address of the history and when it was visited (unix seconds, 0 = unknown).
using Visit = std::pair<std::string, std::int64_t>;

struct Visits {
    std::unordered_map<std::string, long> first_day;  // by site_of()
    std::vector<std::string> often;                   // sites visited on kHistoryDays days or more
};

// A visit of unknown time counts for nothing.
inline Visits count_visits(const std::vector<Visit>& history) {
    Visits out;
    std::unordered_map<std::string, std::vector<long>> days;  // at most kHistoryDays different ones for each site
    for (const auto& [address, when] : history) {
        if (when <= 0) continue;
        const std::string site = site_of(address);
        if (site.empty()) continue;
        const long day = local_day(when);
        const auto first = out.first_day.emplace(site, day);
        first.first->second = (std::min)(first.first->second, day);
        std::vector<long>& seen = days[site];
        if (seen.size() >= kHistoryDays || std::find(seen.begin(), seen.end(), day) != seen.end()) continue;
        seen.push_back(day);
        if (seen.size() == kHistoryDays) out.often.push_back(site);
    }
    return out;
}

inline bool used_before(const Visits& visits, const std::string& site, long today) {
    const auto found = visits.first_day.find(site);
    return found != visits.first_day.end() && found->second < today;
}

// ==================== THE LISTS OF A CHECK ====================
// Made in the background, from a copy of the history.
struct Index {
    KnownSites older;  // the history's sites and the built-in list
    Visits visits;
};
inline Index build_index(const std::vector<Visit>& history) {
    Index index;
    index.visits = count_visits(history);
    for (const std::string& site : index.visits.often) index.older.add(site, Source::History);
    index.older.add_built_in();
    return index;
}

// Bookmarks and saved logins (their hosts, none while the passwords are locked): read anew at every check, so that a
// bookmark just made counts. The list is built again only when they changed.
struct Fresh {
    KnownSites sites;
    std::size_t key = 0;
    bool made = false;
};
inline void refresh(Fresh& fresh, const std::vector<std::string>& bookmarks, const std::vector<std::string>& logins) {
    std::size_t key = bookmarks.size() * 31 + logins.size();
    const auto mix = [&key](const std::string& s) { key ^= std::hash<std::string>{}(s) + 0x9e3779b9u + (key << 6) + (key >> 2); };
    for (const std::string& b : bookmarks) mix(b);
    mix("\n");
    for (const std::string& l : logins) mix(l);
    if (fresh.made && fresh.key == key) return;
    fresh.sites = KnownSites();
    for (const std::string& l : logins) fresh.sites.add(l, Source::Login);
    for (const std::string& b : bookmarks) fresh.sites.add(b, Source::Bookmark);
    fresh.key = key;
    fresh.made = true;
}

// The one warning of a page: a saved login first, then a bookmark, the history, the built-in list.
inline std::optional<Warning> choose(const std::string& url, const KnownSites& fresh, const Index& index, long today) {
    const std::string site = site_of(url);
    if (site.empty() || fresh.knows(site) || index.older.knows(site)) return std::nullopt;
    const bool before = used_before(index.visits, site, today);
    if (std::optional<Warning> first = check(url, fresh, before)) return first;
    return check(url, index.older, before);
}

// ==================== "I KNOW THIS SITE" ====================
constexpr std::size_t kMaxAnswers = 500;
constexpr std::size_t kMaxAnswerBytes = kMaxAnswers * 256;

inline std::filesystem::path answers_file(const std::filesystem::path& data_dir) { return data_dir / "known-sites.txt"; }

// One base domain on a line; anything else is left out, and of too many the newest stay.
inline std::vector<std::string> parse_answers(const std::string& text) {
    std::vector<std::string> out;
    std::set<std::string> have;
    for (std::size_t from = 0; from < text.size();) {
        std::size_t end = text.find('\n', from);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(from, end - from);
        from = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line.size() <= 253 && site_of(line) == line && have.insert(line).second) out.push_back(line);
    }
    if (out.size() > kMaxAnswers) out.erase(out.begin(), out.end() - static_cast<std::ptrdiff_t>(kMaxAnswers));
    return out;
}

inline std::vector<std::string> read_answers(const std::filesystem::path& data_dir) {
    std::ifstream in(answers_file(data_dir), std::ios::binary);
    if (!in) return {};
    std::string text(kMaxAnswerBytes, '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(in.gcount()));
    return parse_answers(text);
}

// Adds or removes one site under the folder lock; the file is written new, put on the disk and renamed over the old
// one. While another window holds the folder the change waits (save_later.hpp).
inline bool change_answers(const std::filesystem::path& data_dir, const std::string& site, bool add) {
    if (site.empty() || site_of(site) != site) return false;
    const auto op = [data_dir, site, add]() -> std::optional<bool> {
        std::error_code ec;
        std::filesystem::create_directories(data_dir, ec);
        const platform::FolderLock lock(data_dir);
        if (save_later::must_wait(lock)) return std::nullopt;
        std::vector<std::string> sites = read_answers(data_dir);
        const auto found = std::find(sites.begin(), sites.end(), site);
        if (found != sites.end()) sites.erase(found);
        else if (!add) return true;
        if (add) sites.push_back(site);
        if (sites.size() > kMaxAnswers) sites.erase(sites.begin(), sites.end() - static_cast<std::ptrdiff_t>(kMaxAnswers));
        std::string text;
        for (const std::string& s : sites) text += s + "\n";
        return platform::write_private_file(answers_file(data_dir), text, true);
    };
    return save_later::write<bool>("known-sites:" + data_dir.string(), site, op, true, nullptr, !add);
}

// The answers of this run. One given in an isolated or Tor tab stays here and goes when PEROW closes; it never reaches
// a file.
class Answers {
public:
    bool answered(const std::filesystem::path& data_dir, const std::string& site) const {
        if (run_.count(site)) return true;
        const std::vector<std::string> kept = read_answers(data_dir);
        return std::find(kept.begin(), kept.end(), site) != kept.end();
    }
    void remember(const std::filesystem::path& data_dir, const std::string& site, bool private_tab) {
        run_.insert(site);
        if (!private_tab) change_answers(data_dir, site, true);
    }
    void forget(const std::filesystem::path& data_dir, const std::string& site, bool private_tab) {
        run_.erase(site);
        if (!private_tab) change_answers(data_dir, site, false);
    }

private:
    std::set<std::string> run_;
};
inline Answers& answers() {
    static Answers a;
    return a;
}

// ==================== SETTINGS ====================
// Under the switch: the remembered sites, each with "Remove"; nothing while there are none.
inline std::string sites_html(const std::filesystem::path& data_dir) {
    const std::vector<std::string> sites = read_answers(data_dir);
    if (sites.empty()) return {};
    std::string out = "<details id=\"copycat-sites\"><summary>Sites you know (" + std::to_string(sites.size()) + ")</summary>";
    for (const std::string& site : sites) {
        const std::string h = escape_html(site);  // letters, digits, dots, dashes and underscores only
        out += "<div class=\"row\" data-keywords=\"copycat phishing known site " + h + "\"><div><span class=\"row-desc\" "
               "translate=\"no\">" + h + "</span></div><div class=\"row-ctl\"><button type=\"button\" class=\"btn btn-sm\" "
               "aria-label=\"Remove " + h + "\" onclick=\"post('cfg_copycat_remove:" + h +
               "');setTimeout(()=>location.reload(),150)\">Remove</button></div></div>";
    }
    return out + "</details>";
}

}  // namespace horeyeus::copycat
