#pragma once
// The feeds on this computer (by roman a. s. arco): <data root>/feeds/list.tsv and one <hash>.tsv with the entries of
// each feed. Its first line names the feed; another address with the same hash gets <hash>-2.tsv. Owner-only files, written new, synced and renamed under a lock on the folder. Every change reads the
// files again under that lock, so two windows never lose a feed or a read mark. A file that cannot be read is never
// written over. Everything stored comes from a stranger: one line per field, limited in size, links http(s) only.

#include "favicon_cache.hpp"  // hash_name
#include "feeds_api.hpp"
#include "passkeys.hpp"  // sanitize_utf8
#include "platform.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>

namespace horeyeus::feeds {

constexpr size_t kMaxFeeds = 100, kMaxEntries = 200;
constexpr size_t kMaxAddress = 2000;                              // bytes of an address
constexpr size_t kMaxId = 500, kMaxTitle = 300, kMaxText = 300;  // characters
constexpr std::uintmax_t kMaxFileBytes = 4 * 1024 * 1024;
constexpr int kMaxNames = 16;             // feeds whose addresses give one hash
constexpr int64_t kDaySeconds = 24 * 60 * 60;

// An http or https address with a host, without spaces or control characters.
inline bool web_address(const std::string& url) {
    if (url.size() > kMaxAddress) return false;
    std::string low = url.substr(0, 8);
    for (char& c : low)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    const size_t host = low.rfind("https://", 0) == 0 ? 8 : low.rfind("http://", 0) == 0 ? 7 : 0;
    if (!host || url.size() <= host || url[host] == '/' || url[host] == '?' || url[host] == '#') return false;
    for (unsigned char c : url)
        if (c <= 0x20 || c == 0x7f) return false;
    return true;
}

// An entry as it lies in the file. `seen` orders the entries that carry no date.
struct Saved {
    Entry entry;
    int64_t seen = 0;
    int64_t when() const { return entry.time > 0 ? entry.time : seen; }
};

namespace store_detail {

namespace fs = std::filesystem;

// One line of clean UTF-8, at most `max` characters.
inline std::string one_line(const std::string& raw, size_t max) {
    std::string s = passkeys::sanitize_utf8(raw.substr(0, max * 4 + 64));
    for (char& c : s)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) c = ' ';
    s = trim_space(without_turning(s));  // also a title that was stored before
    size_t i = 0;
    for (size_t seen = 0; i < s.size(); ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80 && seen++ == max) break;
    return trim_space(s.substr(0, i));
}

inline std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> f;
    for (size_t start = 0;;) {
        const size_t tab = line.find('\t', start);
        f.push_back(line.substr(start, tab == std::string::npos ? tab : tab - start));
        if (tab == std::string::npos) return f;
        start = tab + 1;
    }
}

inline bool number(const std::string& s, int64_t& out) {
    const char* end = s.data() + s.size();
    const auto r = std::from_chars(s.data(), end, out);
    return !s.empty() && r.ec == std::errc() && r.ptr == end;
}

inline fs::path folder(const std::string& data_root) { return fs::path(data_root) / "feeds"; }
inline fs::path list_file(const std::string& data_root) { return folder(data_root) / "list.tsv"; }
// The file that names `url` in its first line, else the first free name; empty when all of them are taken. <hash>.tsv
// without such a line was written by an older version: it is taken and gets the line when it is written next.
inline fs::path entries_file(const std::string& data_root, const std::string& url) {
    const std::string hash = favicon_cache::hash_name(url);
    fs::path free;
    for (int i = 1; i <= kMaxNames; ++i) {
        const fs::path file = folder(data_root) / (hash + (i == 1 ? std::string() : "-" + std::to_string(i)) + ".tsv");
        std::error_code ec;
        if (fs::status(file, ec).type() == fs::file_type::not_found) {
            if (free.empty()) free = file;
            continue;
        }
        std::ifstream in(file, std::ios::binary);
        std::string first;
        std::getline(in, first);
        if (!first.empty() && first.back() == '\r') first.pop_back();
        if (first.rfind("@feed\t", 0) == 0) {
            if (first.compare(6, std::string::npos, url) == 0) return file;
        } else if (i == 1) {
            return file;  // also one that cannot be read: reading it fails, and it is not written over
        }
    }
    return free;
}

// False when the file is there but cannot be read. A missing file has no lines.
inline bool read_lines(const fs::path& file, std::vector<std::string>& out) {
    out.clear();
    std::error_code ec;
    const fs::file_status st = fs::status(file, ec);
    if (st.type() == fs::file_type::not_found) return true;
    if (ec || st.type() != fs::file_type::regular) return false;
    const std::uintmax_t size = fs::file_size(file, ec);
    if (ec || size > kMaxFileBytes) return false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) out.push_back(std::move(line));
    }
    return !platform::read_failed(in, file);
}

struct Listed {
    std::optional<Feed> feed;
    std::string raw;  // a line that cannot be read, kept as it is
};

// url, tried, title, error
inline bool load_list(const std::string& data_root, std::vector<Listed>& out) {
    out.clear();
    std::vector<std::string> lines;
    if (!read_lines(list_file(data_root), lines)) return false;
    for (std::string& line : lines) {
        const std::vector<std::string> f = fields(line);
        Feed feed;
        Listed l;
        if (f.size() == 4 && web_address(f[0]) && number(f[1], feed.tried)) {
            feed.url = f[0];
            feed.title = one_line(f[2], kMaxTitle);
            feed.error = one_line(f[3], kMaxTitle);
            l.feed = std::move(feed);
        } else {
            l.raw = std::move(line);
        }
        out.push_back(std::move(l));
    }
    return true;
}

inline bool save_list(const std::string& data_root, const std::vector<Listed>& list) {
    std::string out;
    for (const Listed& l : list)
        out += (l.feed ? l.feed->url + '\t' + std::to_string(l.feed->tried) + '\t' + l.feed->title + '\t' + l.feed->error : l.raw) + '\n';
    return platform::write_private_file(list_file(data_root), out, true);
}

// id, time, seen, read, link, title, text. A damaged line is left out.
inline bool load_entries(const fs::path& file, std::vector<Saved>& out) {
    out.clear();
    std::vector<std::string> lines;
    if (!read_lines(file, lines)) return false;
    for (const std::string& line : lines) {
        const std::vector<std::string> f = fields(line);
        Saved s;
        if (f.size() != 7 || f[0].empty() || !number(f[1], s.entry.time) || !number(f[2], s.seen) || (f[3] != "0" && f[3] != "1")) continue;
        s.entry.id = one_line(f[0], kMaxId);
        s.entry.read = f[3] == "1";
        if (web_address(f[4])) s.entry.link = f[4];
        s.entry.title = one_line(f[5], kMaxTitle);
        s.entry.text = one_line(f[6], kMaxText);
        out.push_back(std::move(s));
        if (out.size() == kMaxEntries) break;
    }
    return true;
}

inline std::string entries_text(const std::string& url, const std::vector<Saved>& list) {
    std::string out = "@feed\t" + url + "\n";
    for (const Saved& s : list)
        out += s.entry.id + '\t' + std::to_string(s.entry.time) + '\t' + std::to_string(s.seen) + '\t' + (s.entry.read ? "1" : "0") + '\t' +
               s.entry.link + '\t' + s.entry.title + '\t' + s.entry.text + '\n';
    return out;
}

// The new answer joined with what the file holds: read marks stay, entries the feed no longer lists stay too, the
// newest come first and only kMaxEntries are kept. A date more than one day ahead is unknown: it cannot stay on top.
inline std::vector<Saved> merged(const std::vector<Entry>& got, const std::vector<Saved>& old, int64_t now) {
    const auto dated = [now](int64_t time) { return time > 0 && time <= now + kDaySeconds ? time : int64_t{0}; };
    std::map<std::string, const Saved*> known;
    for (const Saved& s : old) known.emplace(s.entry.id, &s);
    std::vector<Saved> out;
    std::set<std::string> taken;
    for (const Entry& e : got) {
        Saved s;
        if (web_address(e.link)) s.entry.link = e.link;
        s.entry.title = one_line(e.title, kMaxTitle);
        s.entry.text = one_line(e.text, kMaxText);
        s.entry.id = one_line(!e.id.empty() ? e.id : !s.entry.link.empty() ? s.entry.link : s.entry.title, kMaxId);
        if (s.entry.id.empty() || !taken.insert(s.entry.id).second) continue;
        s.entry.time = dated(e.time);
        s.entry.read = e.read;
        s.seen = now;
        const auto before = known.find(s.entry.id);
        if (before != known.end()) {
            s.entry.read = s.entry.read || before->second->entry.read;
            if (s.entry.time == 0) s.entry.time = dated(before->second->entry.time);
            s.seen = before->second->seen;
        }
        out.push_back(std::move(s));
        if (out.size() == 4 * kMaxEntries) break;  // an answer of 2 MB cannot make the work grow without end
    }
    for (const Saved& s : old)
        if (!taken.count(s.entry.id)) {
            out.push_back(s);
            out.back().entry.time = dated(s.entry.time);
        }
    std::stable_sort(out.begin(), out.end(), [](const Saved& a, const Saved& b) { return a.when() > b.when(); });
    if (out.size() > kMaxEntries) out.resize(kMaxEntries);
    return out;
}

// The folder lock. Another window holds it for milliseconds only, so the wait is longer than the usual one: a fetch
// or a read mark must not get lost.
struct Locked {
    std::optional<platform::FolderLock> lock;
    explicit Locked(const std::string& data_root) {
        std::error_code ec;
        fs::create_directories(folder(data_root), ec);
        auto& deadline = platform::lock_deadline();
        const auto before = deadline;
        deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        lock.emplace(folder(data_root));
        deadline = before;
    }
    bool busy() const { return lock->busy(); }
};

}  // namespace store_detail

inline std::vector<Feed> feeds(const std::string& data_root) {
    std::vector<store_detail::Listed> list;
    std::vector<Feed> out;
    if (data_root.empty() || !store_detail::load_list(data_root, list)) return out;
    for (auto& l : list)
        if (l.feed) out.push_back(std::move(*l.feed));
    return out;
}

// False when the list is there but cannot be read.
inline bool readable(const std::string& data_root) {
    std::vector<store_detail::Listed> list;
    return data_root.empty() || store_detail::load_list(data_root, list);
}

// The entries of one feed, newest first.
inline std::vector<Saved> saved_entries(const std::string& data_root, const std::string& url) {
    std::vector<Saved> out;
    if (!data_root.empty()) store_detail::load_entries(store_detail::entries_file(data_root, url), out);
    return out;
}

inline std::string add(const std::string& data_root, const std::string& url, const std::string& title) {
    namespace d = store_detail;
    const std::string address = trim_space(url);
    if (!web_address(address)) return "Enter an address that starts with https:// or http://.";
    if (data_root.empty()) return "The feed could not be saved.";
    const d::Locked held(data_root);
    if (held.busy()) return "PEROW is busy. Try again.";
    std::vector<d::Listed> list;
    if (!d::load_list(data_root, list)) return "Your feeds could not be read.";
    size_t count = 0;
    for (const auto& l : list) {
        if (!l.feed) continue;
        if (l.feed->url == address) return "You already have this feed.";
        ++count;
    }
    if (count >= kMaxFeeds) return "You have 100 feeds. Remove one to add another.";
    Feed feed;
    feed.url = address;
    feed.title = d::one_line(title, kMaxTitle);
    list.push_back({feed, std::string()});
    return d::save_list(data_root, list) ? std::string() : std::string("The feed could not be saved.");
}

inline std::string remove(const std::string& data_root, const std::string& url) {
    namespace d = store_detail;
    if (data_root.empty()) return "The feed could not be removed.";
    const d::Locked held(data_root);
    if (held.busy()) return "PEROW is busy. Try again.";
    std::vector<d::Listed> list;
    if (!d::load_list(data_root, list)) return "Your feeds could not be read.";
    const auto end = std::remove_if(list.begin(), list.end(), [&](const d::Listed& l) { return l.feed && l.feed->url == url; });
    if (end == list.end()) return std::string();
    list.erase(end, list.end());
    if (!d::save_list(data_root, list)) return "The feed could not be removed.";
    std::error_code ec;
    std::filesystem::remove(d::entries_file(data_root, url), ec);
    return std::string();
}

// What a load brought. A failed one (error, or got not ok) keeps the old entries. A feed that was removed in the
// meantime stays removed.
inline void store(const std::string& data_root, const std::string& url, const Parsed& got, const std::string& error, int64_t now) {
    namespace d = store_detail;
    if (data_root.empty()) return;
    const d::Locked held(data_root);
    std::vector<d::Listed> list;
    if (held.busy() || !d::load_list(data_root, list)) return;
    const auto found = std::find_if(list.begin(), list.end(), [&](const d::Listed& l) { return l.feed && l.feed->url == url; });
    if (found == list.end()) return;
    Feed& feed = *found->feed;
    feed.tried = now;
    feed.error = d::one_line(error, kMaxTitle);
    if (feed.error.empty() && !got.ok) feed.error = "This is not a feed";
    if (feed.error.empty()) {
        const std::string title = d::one_line(got.title, kMaxTitle);
        if (!title.empty()) feed.title = title;
        const std::filesystem::path file = d::entries_file(data_root, url);
        std::vector<Saved> old;
        if (!file.empty() && d::load_entries(file, old))
            platform::write_private_file(file, d::entries_text(url, d::merged(got.entries, old, now)), true);
    }
    d::save_list(data_root, list);
}

// Empty id: all entries of the feed. Empty url: all feeds.
inline void mark_read(const std::string& data_root, const std::string& url, const std::string& id) {
    namespace d = store_detail;
    if (data_root.empty()) return;
    const d::Locked held(data_root);
    std::vector<d::Listed> list;
    if (held.busy() || !d::load_list(data_root, list)) return;
    for (const auto& l : list) {
        if (!l.feed || (!url.empty() && l.feed->url != url)) continue;
        const std::filesystem::path file = d::entries_file(data_root, l.feed->url);
        std::vector<Saved> entries;
        if (!d::load_entries(file, entries)) continue;
        bool changed = false;
        for (Saved& s : entries) {
            if (s.entry.read || (!id.empty() && s.entry.id != id)) continue;
            s.entry.read = changed = true;
        }
        if (changed) platform::write_private_file(file, d::entries_text(l.feed->url, entries), true);
    }
}

}  // namespace horeyeus::feeds
