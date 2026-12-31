#pragma once
// A download that can be paused: its states, the names of its part files and what is kept of it for a restart.
// Pure and portable: no GTK, no WebKit. The engine is gtk_download_resume.hpp.

#include "config.hpp"
#include "download_log.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace horeyeus::dl_pause {

// ==================== STATES ====================
// Reasons of a continued download that ended for good (DownloadItemInfo::status).
inline constexpr const char* kChanged = "failed: The file on the server changed.";
inline constexpr const char* kRefused = "failed: The website did not send the file. Sign in there and start again.";
inline constexpr const char* kGone = "failed: The part that was loaded is gone.";
inline constexpr const char* kNotJoined = "failed: The parts could not be put together.";
inline constexpr const char* kBlocked = "failed: The download could not be continued.";  // an address that may not be asked

enum class Phase {
    Running,   // data flows (the whole file, or the missing rest)
    Asking,    // Continue was pressed, the server has not answered yet
    Pausing,   // Pause was pressed, the part is not closed yet
    Paused,
    Breaking,  // the connection broke, the part is not closed yet
    Stopped,
    Joining,   // the rest is put behind the part
    Dead,      // cannot be continued; only "Start again" or removing it
    Done,
    Cancelled
};

enum class Event {
    Pause,
    Broke,        // the transfer ended without all data
    Kept,         // the part holds everything that arrived
    Continue,
    Answered,     // the server sends exactly the missing part
    Rejected,     // it sends something else
    NoAnswer,
    Complete,     // the whole file arrived in one piece
    Received,     // the missing part arrived
    Joined,
    NotJoined,
    Cancel,
    ContextGone,  // the tab of an isolated or Tor download was closed
    PartLost
};

struct State {
    Phase phase = Phase::Running;
    bool part = false;  // what was loaded is on the disk and can be continued
};

inline State step(State s, Event e) {
    const Phase p = s.phase;
    if (e == Event::Cancel) return p == Phase::Joining || p == Phase::Done ? s : State{Phase::Cancelled, false};
    switch (p) {
    case Phase::Running:
        if (e == Event::Pause && s.part) return {Phase::Pausing, true};
        if (e == Event::Broke) return {Phase::Breaking, s.part};
        if (e == Event::Complete) return {Phase::Done, false};
        if (e == Event::Received) return {Phase::Joining, s.part};
        if (e == Event::ContextGone) return {Phase::Running, false};
        break;
    case Phase::Asking:
        if (e == Event::Answered) return {Phase::Running, s.part};
        if (e == Event::Rejected) return {Phase::Dead, s.part};
        if (e == Event::NoAnswer) return {Phase::Stopped, s.part};
        if (e == Event::ContextGone) return {Phase::Stopped, false};
        break;
    case Phase::Pausing:
        if (e == Event::Kept) return {Phase::Paused, s.part};
        if (e == Event::Complete) return {Phase::Done, false};  // it finished before the cancel arrived
        if (e == Event::Received) return {Phase::Joining, s.part};
        if (e == Event::ContextGone) return {Phase::Stopped, false};
        break;
    case Phase::Breaking:
        if (e == Event::Kept) return {Phase::Stopped, s.part};
        if (e == Event::ContextGone) return {Phase::Stopped, false};
        break;
    case Phase::Paused:
    case Phase::Stopped:
        if (e == Event::Continue && s.part) return {Phase::Asking, true};
        if (e == Event::ContextGone) return {Phase::Stopped, false};
        if (e == Event::PartLost) return {Phase::Dead, false};
        break;
    case Phase::Joining:
        if (e == Event::Joined) return {Phase::Done, false};
        if (e == Event::NotJoined) return {Phase::Dead, s.part};
        break;
    default:
        break;
    }
    return s;
}

// The status word of a row; "" for Dead, where the engine sets one of the reasons above.
inline const char* status_of(Phase p) {
    switch (p) {
    case Phase::Running:
    case Phase::Asking: return "downloading";
    case Phase::Joining: return "finishing";
    case Phase::Pausing:
    case Phase::Paused: return "paused";
    case Phase::Breaking:
    case Phase::Stopped: return "stopped";
    case Phase::Done: return "completed";
    case Phase::Cancelled: return "canceled";
    default: return "";
    }
}

inline bool pausable(const State& s) { return s.phase == Phase::Running && s.part; }
inline bool resumable(const State& s) { return (s.phase == Phase::Paused || s.phase == Phase::Stopped) && s.part; }
// Cancel on a row that can only be started again is "Remove": the row goes.
inline bool cancel_removes_row(const State& s) { return s.phase == Phase::Dead || (s.phase == Phase::Stopped && !s.part); }

// ==================== THE LIST ====================
inline bool held_status(const std::string& status) { return status == "paused" || status == "stopped"; }

// A reason after which a download can only be started again or removed.
inline bool ended_status(const std::string& status) {
    return status == kChanged || status == kRefused || status == kGone || status == kNotJoined || status == kBlocked;
}

// What the list of "remember downloads" stores: a paused or stopped download as cancelled, one being put together as
// still running (it reads as interrupted if the browser ends first).
inline void as_logged(const std::vector<DownloadItemInfo>& list, std::vector<DownloadItemInfo>& out) {
    out = list;
    for (auto& d : out) {
        if (held_status(d.status)) d.status = "canceled";
        else if (d.status == "finishing") d.status = "downloading";
    }
}

// ==================== THE SERVER'S ANSWER ====================
// A later answer is about the same file and its bytes are the file's own bytes. `validator` is the first answer's ETag
// or Last-Modified (download_resume::facts_of).
inline bool same_file(const std::string& validator, const std::string& etag, const std::string& last_modified,
                      const std::string& content_encoding) {
    if (!content_encoding.empty() && content_encoding != "identity") return false;
    return !validator.empty() && (etag == validator || last_modified == validator);
}

// ==================== PRIVATE SESSIONS ====================
// How many views (the tab and its pop-ups) each private session still has. The pointer is only a key.
struct Views {
    std::map<const void*, int> open;
    void add(const void* ctx) {
        if (ctx) ++open[ctx];
    }
    bool remove(const void* ctx) {  // true: that was the last one
        const auto found = open.find(ctx);
        if (found == open.end() || --found->second > 0) return false;
        open.erase(found);
        return true;
    }
    bool alive(const void* ctx) const { return open.count(ctx) != 0; }
};

// ==================== THE ADDRESSES ASKED AGAIN ====================
inline constexpr int kMaxHops = 20;

inline bool starts_lower(const std::string& url, const char* head) {
    size_t i = 0;
    for (; head[i]; ++i)
        if (i >= url.size() || (url[i] >= 'A' && url[i] <= 'Z' ? static_cast<char>(url[i] - 'A' + 'a') : url[i]) != head[i]) return false;
    return true;
}

// Host and port of a web address: lower case, without a user name and without the usual port.
inline std::string server_of(const std::string& url) {
    const bool https = starts_lower(url, "https://");
    if (!https && !starts_lower(url, "http://")) return "";
    const size_t from = https ? 8 : 7, end = url.find_first_of("/?#\\", from);
    std::string out = url.substr(from, end == std::string::npos ? std::string::npos : end - from);
    out.erase(0, out.rfind('@') + 1);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    const std::string usual = https ? ":443" : ":80";
    if (out.size() > usual.size() && out.compare(out.size() - usual.size(), usual.size(), usual) == 0) out.resize(out.size() - usual.size());
    return out;
}

// The answer to "Start again" or "Try again" that becomes a download.
inline bool becomes_download(int status) { return status >= 200 && status <= 299; }

// Whether Continue may ask `next` after `from` ("" for the first address). secure_only: "Only secure connections" holds
// for `next`. Web addresses only, and never from https on to http.
inline bool hop_allowed(const std::string& from, const std::string& next, bool secure_only) {
    const bool https = starts_lower(next, "https://");
    if (server_of(next).empty()) return false;
    return https || (!secure_only && !starts_lower(from, "https://"));
}

// ==================== PART FILES ====================
// Only files the state file names are ever removed or cut; their names end like this.
inline const std::string kPartEnd = ".perow-part";

// "<target>.<8 hex>.perow-part". The random piece is this download's own: a late worker of a cancelled one never meets
// the files of a new one with the same target.
inline std::string part_name(const std::string& target, const std::string& tag) { return target + "." + tag + kPartEnd; }

inline std::string new_tag() {
    std::random_device random;
    uint32_t v = static_cast<uint32_t>(random());
    std::string out(8, '0');
    for (char& c : out) {
        c = "0123456789abcdef"[v & 15];
        v >>= 4;
    }
    return out;
}

// A file is cut only while it has this one name and is not the whole file of `total` bytes (0: unknown).
inline bool may_cut(const std::string& path, uint64_t total) {
    std::error_code ec;
    const auto names = std::filesystem::hard_link_count(path, ec);
    if (ec || names != 1) return false;
    const auto size = std::filesystem::file_size(path, ec);
    return !ec && (total == 0 || size != total);
}

inline bool is_part_name(const std::string& path) {
    return path.size() > kPartEnd.size() && path.compare(path.size() - kPartEnd.size(), kPartEnd.size(), kPartEnd) == 0;
}

// Where the missing part is loaded to, and the second name that keeps it when the transfer ends early.
inline std::string rest_name(const std::string& part) { return is_part_name(part) ? part.substr(0, part.size() - kPartEnd.size()) + ".perow-rest" : ""; }
inline std::string keep_name(const std::string& part) { return is_part_name(part) ? part.substr(0, part.size() - kPartEnd.size()) + ".perow-keep" : ""; }

// `target`, or "name (2).ext", "name (3).ext" ... while a file of that name is there. "" after 999.
inline std::string free_name(const std::string& target, const std::function<bool(const std::string&)>& taken) {
    if (!taken(target)) return target;
    const std::filesystem::path p(target);
    for (int n = 2; n < 1000; ++n) {
        const std::string other = (p.parent_path() / (p.stem().string() + " (" + std::to_string(n) + ")" + p.extension().string())).string();
        if (!taken(other)) return other;
    }
    return "";
}

// Puts `from` behind the first `have` bytes of `into`: `have` is the saved length, and anything after it is cut first, so
// a repeated call after a broken one is safe. A file that may not be cut (may_cut) stays as it is. False when something
// failed; `into` is then cut back to `have`.
inline bool append_file(const std::string& into, const std::string& from, uint64_t have, uint64_t total = 0) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(into, ec);
    if (ec || size < have) return false;
    if (size > have) {
        if (!may_cut(into, total)) return false;
        std::filesystem::resize_file(into, have, ec);
        if (ec) return false;
    }
    bool ok = false;
    {
        std::ifstream in(from, std::ios::binary);
        std::ofstream out(into, std::ios::binary | std::ios::app);
        if (in && out) {
            std::vector<char> buffer(1u << 16);
            while (in && out) {
                in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
                if (in.gcount() > 0) out.write(buffer.data(), in.gcount());
            }
            out.flush();
            ok = in.eof() && static_cast<bool>(out);
        }
    }
    if (!ok && may_cut(into, total)) std::filesystem::resize_file(into, have, ec);
    return ok;
}

// ==================== KEPT FOR A RESTART ====================
// Downloads of normal tabs only: address, validator, sizes and target. No cookies, no headers.
inline constexpr size_t kMaxSaved = 100;
inline constexpr size_t kMaxSavedBytes = 1u << 20;
inline constexpr int64_t kKeepSeconds = 30 * 24 * 3600;  // older parts are removed at start

// Every part has a line from before it is made until it is gone. status: "running" (the first transfer writes into it),
// "continued" (it holds `have` bytes while the rest is loaded), "paused", "stopped", "joining" (all bytes are there and
// `target` is the name it gets), "private" (isolated and Tor: only the process and the part, nothing about the download).
struct Saved {
    long long pid = 0;  // the window that holds it
    int64_t when = 0;   // seconds since 1970 of the last change
    std::string status;
    uint64_t have = 0, total = 0;
    std::string validator, url, target, part;
};

// A line of the file may have been damaged or edited: only a web address, our own part name beside an absolute target
// and a validator that can go into a request header are taken.
inline bool usable(const Saved& s) {
    if (s.part.size() > 4096 || !is_part_name(s.part) || !std::filesystem::path(s.part).is_absolute()) return false;
    if (s.status == "private") return true;
    if (s.status != "running" && s.status != "continued" && s.status != "paused" && s.status != "stopped" && s.status != "joining")
        return false;
    if (s.total == 0 || s.have > s.total) return false;
    if (s.validator.empty() || s.validator.size() > 512) return false;
    for (unsigned char c : s.validator)
        if (c < 0x20 || c == 0x7f) return false;
    if (s.url.empty() || download_log::clean_address(s.url) != s.url) return false;
    if (s.target.size() > 4096) return false;
    const std::filesystem::path target(s.target), part(s.part);
    return target.is_absolute() && target.parent_path() == part.parent_path();
}

inline std::string serialize(const std::vector<Saved>& list) {
    std::string out;
    size_t count = 0;
    for (const auto& s : list) {
        if (!usable(s) || count >= kMaxSaved) continue;
        const std::string line =
            s.status == "private"
                ? std::to_string(s.pid) + "\tprivate\t" + download_log::escape(s.part) + "\n"
                : std::to_string(s.pid) + "\t" + std::to_string(s.when) + "\t" + s.status + "\t" + std::to_string(s.have) + "\t" +
                      std::to_string(s.total) + "\t" + download_log::escape(s.validator) + "\t" + download_log::escape(s.url) + "\t" +
                      download_log::escape(s.target) + "\t" + download_log::escape(s.part) + "\n";
        if (out.size() + line.size() > kMaxSavedBytes) break;
        out += line;
        ++count;
    }
    return out;
}

inline std::vector<Saved> parse(const std::string& text) {
    std::vector<Saved> out;
    if (text.size() > kMaxSavedBytes) return out;
    size_t pos = 0;
    while (pos < text.size() && out.size() < kMaxSaved) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) break;  // a cut last line is not trusted
        const std::string line = text.substr(pos, eol - pos);
        pos = eol + 1;
        std::vector<std::string> f;
        for (size_t from = 0; f.size() < 10;) {
            const size_t tab = line.find('\t', from);
            f.push_back(line.substr(from, tab == std::string::npos ? std::string::npos : tab - from));
            if (tab == std::string::npos) break;
            from = tab + 1;
        }
        Saved s;
        uint64_t pid = 0, when = 0;
        if (f.size() == 3 && f[1] == "private" && download_log::parse_number(f[0], pid)) {
            s.pid = static_cast<long long>(pid);
            s.status = f[1];
            s.part = download_log::unescape(f[2]);
            if (usable(s)) out.push_back(std::move(s));
            continue;
        }
        if (f.size() != 9 || f[2] == "private") continue;
        if (!download_log::parse_number(f[0], pid) || !download_log::parse_number(f[1], when) || !download_log::parse_number(f[3], s.have) ||
            !download_log::parse_number(f[4], s.total))
            continue;
        s.pid = static_cast<long long>(pid);
        s.when = static_cast<int64_t>(when);
        s.status = f[2];
        s.validator = download_log::unescape(f[5]);
        s.url = download_log::unescape(f[6]);
        s.target = download_log::unescape(f[7]);
        s.part = download_log::unescape(f[8]);
        if (usable(s)) out.push_back(std::move(s));
    }
    return out;
}

// The new file of one window: what other windows hold stays, this window's lines are replaced by `mine`.
inline std::vector<Saved> merge(const std::vector<Saved>& from_file, const std::vector<Saved>& mine, long long self) {
    std::set<std::string> parts;
    for (const auto& s : mine) parts.insert(s.part);
    std::vector<Saved> out = mine;
    for (const auto& s : from_file)
        if (s.pid != self && !parts.count(s.part)) out.push_back(s);
    return out;
}

inline bool too_old(int64_t when, int64_t now) { return now - when > kKeepSeconds; }

}  // namespace horeyeus::dl_pause
