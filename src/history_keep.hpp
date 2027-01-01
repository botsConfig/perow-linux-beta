#pragma once
// "Keep history" (Settings -> General): how long visited addresses stay on disk. The files are <saved_data>/history.txt
// (one address per line, oldest first) and history_times.txt ("<unix time> TAB <address>"), readable by their owner
// only. Page titles are never written. Every window is its own process: a write takes the folder lock and reads the
// setting and the file again. An address without a known time stays until it is removed.

#include "legacy_names.hpp"
#include "platform.hpp"
#include "save_later.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace horeyeus::history_keep {

inline constexpr size_t kMaxEntries = 5000;

// ==================== THE SETTING ====================
// session (until PEROW closes), a number of days, or max (as long as there is room).
inline bool valid(const std::string& v) {
    return v == "session" || v == "7" || v == "30" || v == "90" || v == "365" || v == "max";
}

// True when visits are saved as they happen. Anything unknown counts as session.
inline bool keeps(const std::string& v) { return valid(v) && v != "session"; }

// The age limit in days; 0 = none (session and max, and anything unknown).
inline int days(const std::string& v) { return v == "7" ? 7 : v == "30" ? 30 : v == "90" ? 90 : v == "365" ? 365 : 0; }

// What the pages say: the row "History" in Settings, and the header of the history page.
struct Text {
    std::string row;
    std::string header;
};

inline Text keep_text(const std::string& v) {
    if (v == "max")
        return {"Pages you visit are saved on this computer, up to 5000 pages.", "Kept as long as there is room (5000 pages)."};
    const int d = days(v);
    if (d == 0) return {"Pages you visit are forgotten when you close PEROW.", "Forgotten when you close PEROW."};
    const std::string span = d == 365 ? std::string("1 year") : std::to_string(d) + " days";
    return {"Pages you visit are saved on this computer for " + span + ".", "Kept for " + span + "."};
}

// The setting as config.ini says now; session when the file or the line is missing.
inline std::string stored_setting(const std::filesystem::path& config_path) {
    std::ifstream in(config_path, std::ios::binary);
    std::string value = "session", line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("history_keep=", 0) != 0) continue;
        const std::string v = line.substr(13);
        value = valid(v) ? v : "session";
    }
    return value;
}

// What a window shows: its own value while that was changed here and not yet saved, else the file, which another window
// may have changed since.
inline std::string shown(const std::string& own, const std::string& last_synced, const std::filesystem::path& config_path) {
    std::error_code ec;
    if (own != last_synced || !std::filesystem::exists(config_path, ec)) return own;
    return stored_setting(config_path);
}

// ==================== ENTRIES ====================
struct Entry {
    std::string url;
    int64_t time = 0;  // unix seconds (UTC), 0 = unknown
    bool operator==(const Entry&) const = default;
};

// An address that fits on one line of the files.
inline bool writable(const std::string& url) {
    if (url.empty()) return false;
    for (char c : url)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) return false;
    return true;
}

// Older than the chosen time. Exactly at the limit is not older; an unknown time never is.
inline bool expired(int64_t time, int64_t now, const std::string& value) {
    const int d = days(value);
    return d > 0 && time > 0 && time < now - static_cast<int64_t>(d) * 86400;
}

// Without the expired entries, and at most cap of them: the oldest (first) go first.
inline std::vector<Entry> prune(std::vector<Entry> entries, int64_t now, const std::string& value, size_t cap = kMaxEntries) {
    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const Entry& e) { return expired(e.time, now, value); }),
                  entries.end());
    if (entries.size() > cap) entries.erase(entries.begin(), entries.end() - static_cast<std::ptrdiff_t>(cap));
    return entries;
}

template <class Predicate>
inline std::vector<Entry> without(std::vector<Entry> entries, Predicate drop) {
    entries.erase(std::remove_if(entries.begin(), entries.end(), drop), entries.end());
    return entries;
}

// ==================== FILES ====================
using platform::FolderLock;  // one window at a time between reading and writing

inline bool saved(const std::filesystem::path& dir) {
    std::error_code ec;
    return std::filesystem::exists(dir / "history.txt", ec) || std::filesystem::exists(dir / "history_times.txt", ec);
}

// A damaged line loses only that line. Times are matched to addresses from the newest backwards, because the entries
// without a time (imported, or from an older build) are the old ones.
inline std::vector<Entry> read(const std::filesystem::path& dir) {
    std::vector<Entry> out;
    std::string line;
    std::ifstream in(dir / "history.txt", std::ios::binary);
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (writable(line)) out.push_back({migrate_legacy_scheme(line), 0});
    }
    std::map<std::string, std::deque<int64_t>> times;
    std::ifstream tin(dir / "history_times.txt", std::ios::binary);
    while (std::getline(tin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0 || tab > 18) continue;
        int64_t t = 0;
        size_t i = 0;
        for (; i < tab && line[i] >= '0' && line[i] <= '9'; ++i) t = t * 10 + (line[i] - '0');
        if (i == tab) times[migrate_legacy_scheme(line.substr(tab + 1))].push_back(t);
    }
    for (auto it = out.rbegin(); it != out.rend(); ++it) {
        const auto found = times.find(it->url);
        if (found == times.end() || found->second.empty()) continue;
        it->time = found->second.back();
        found->second.pop_back();
    }
    return out;
}

// history_times.txt names an address that history.txt does not have: what a removal leaves behind when its second write
// failed. False while history.txt is there but cannot be read: that never means "everything removed".
inline bool stray_times(const std::filesystem::path& dir) {
    std::error_code ec;
    std::ifstream in(dir / "history.txt", std::ios::binary);
    if (!in && (std::filesystem::exists(dir / "history.txt", ec) || ec)) return false;
    std::set<std::string> there;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        there.insert(migrate_legacy_scheme(line));
    }
    if (platform::read_failed(in, dir / "history.txt")) return false;
    std::ifstream tin(dir / "history_times.txt", std::ios::binary);
    while (std::getline(tin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const size_t tab = line.find('\t');  // a damaged line without one counts as a whole
        if (!there.count(migrate_legacy_scheme(line.substr(tab == std::string::npos ? 0 : tab + 1)))) return true;
    }
    return false;
}

inline std::string url_lines(const std::vector<Entry>& entries) {
    std::string out;
    for (const Entry& e : entries)
        if (writable(e.url)) out += e.url + "\n";
    return out;
}

inline std::string time_lines(const std::vector<Entry>& entries) {
    std::string out;
    for (const Entry& e : entries)
        if (e.time > 0 && writable(e.url)) out += std::to_string(e.time) + "\t" + e.url + "\n";
    return out;
}

// Adds whole lines in one write. A last line cut off by a crash is closed first, so it cannot take the new one with it.
inline bool add_lines(const std::filesystem::path& file, const std::string& lines) {
    if (lines.empty()) return true;
    std::string text = lines;
    {
        std::ifstream in(file, std::ios::binary);
        char last = '\n';
        if (in && in.seekg(-1, std::ios::end) && in.get(last) && last != '\n') text.insert(text.begin(), '\n');
    }
#if defined(_WIN32)
    std::ofstream out(file, std::ios::binary | std::ios::app);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    return static_cast<bool>(out);
#else
    const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    bool ok = ::fchmod(fd, 0600) == 0;
    if (ok) ok = ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    if (::close(fd) != 0) ok = false;
    return ok;
#endif
}

// Replaces a file through a temporary one.
inline bool replace_file(const std::filesystem::path& target, const std::string& content) {
#if defined(_WIN32)
    std::filesystem::path tmp = target;
    tmp += ".tmp";
    std::error_code ec, ignored;
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
    if (out) platform::atomic_replace_file(tmp, target, ec);
    if (!out || ec) { std::filesystem::remove(tmp, ignored); return false; }
    return true;
#else
    return platform::write_private_file(target, content);
#endif
}

// A missing file counts as gone. False: something is still there.
inline bool unlink_files(const std::filesystem::path& dir) {
    bool gone = true;
    for (const char* name : {"history.txt", "history_times.txt", "history.txt.tmp", "history_times.txt.tmp"}) {
        std::error_code ec;
        std::filesystem::remove(dir / name, ec);
        if (ec) gone = false;
    }
    return gone;
}

// The name of these files in save_later.
inline std::string store_of(const std::filesystem::path& dir) { return "history:" + dir.string(); }

// A removal that waited has nobody left who reads its answer: when it fails, the user is told by the queue.
inline std::optional<bool> told(const std::filesystem::path& dir, std::optional<bool> done) {
    if (done && *done) save_later::note_success(store_of(dir));
    else if (done && save_later::in_queue()) save_later::note_failure(store_of(dir));
    return done;
}

// Deletes the files, at once or when the other window is done. False: something could not be deleted.
inline bool remove_files(const std::filesystem::path& dir) {
    return save_later::write<bool>(store_of(dir), "", [dir]() -> std::optional<bool> {
        const FolderLock lock(dir);  // not between another window's read of the setting and its write
        if (save_later::must_wait(lock)) return std::nullopt;
        return told(dir, unlink_files(dir));
    }, true, nullptr, true);
}

// Adds entries at the end. still_wanted is asked under the lock; false writes nothing. The times go first: a time
// without its address is ignored, an address without its time would never expire. std::nullopt: another window has
// the folder, nothing was written.
inline std::optional<bool> try_append(const std::filesystem::path& dir, const std::vector<Entry>& entries,
                                      const std::function<bool()>& still_wanted = {}) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const FolderLock lock(dir);
    if (save_later::must_wait(lock)) return std::nullopt;
    if (still_wanted && !still_wanted()) return false;
    return add_lines(dir / "history_times.txt", time_lines(entries)) && add_lines(dir / "history.txt", url_lines(entries));
}

// False also when another window has the folder: the caller still has the entries and tries again.
inline bool append(const std::filesystem::path& dir, const std::vector<Entry>& entries,
                   const std::function<bool()>& still_wanted = {}) {
    return try_append(dir, entries, still_wanted).value_or(false);
}

// Lock, read, change, write. Nothing is written (and no folder made) when the change leaves the entries as they are and
// no time is left over; an empty result removes the files. history.txt is written first: an address without its time
// would never expire. False: not everything could be written; a time left over is taken out by the next rewrite.
// std::nullopt: another window has the folder, nothing was done.
inline std::optional<bool> try_rewrite(const std::filesystem::path& dir,
                                       const std::function<std::vector<Entry>(std::vector<Entry>)>& change) {
    const FolderLock lock(dir);
    if (save_later::must_wait(lock)) return std::nullopt;
    const std::vector<Entry> before = read(dir);
    const std::vector<Entry> after = change(before);
    if (after == before && !stray_times(dir)) return true;
    if (after.empty()) return unlink_files(dir);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return replace_file(dir / "history.txt", url_lines(after)) && replace_file(dir / "history_times.txt", time_lines(after));
}

// try_rewrite, kept for later while the folder is busy (true then). `change` may run later: it must own what it uses.
inline bool rewrite(const std::filesystem::path& dir, const std::function<std::vector<Entry>(std::vector<Entry>)>& change,
                    bool deletion = false) {
    return save_later::write<bool>(store_of(dir), "", [dir, change, deletion]() {
        std::optional<bool> done = try_rewrite(dir, change);
        return deletion ? told(dir, done) : done;
    }, true, nullptr,
                                   deletion);
}

// The choice was just made in this window: forget the files, or drop what is now too old.
inline void apply(const std::filesystem::path& dir, const std::string& value, int64_t now) {
    if (!keeps(value)) {
        remove_files(dir);
        return;
    }
    rewrite(dir, [value, now](std::vector<Entry> entries) { return prune(std::move(entries), now, value); }, true);
}

}  // namespace horeyeus::history_keep
