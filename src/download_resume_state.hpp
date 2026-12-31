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
    case Phase::Asking:
    case Phase::Joining: return "downloading";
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

// "Clear list": running, paused and stopped rows stay. The ids of the removed rows.
inline std::vector<uint64_t> drop_finished(std::vector<DownloadItemInfo>& list) {
    std::vector<uint64_t> gone;
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](const DownloadItemInfo& d) {
                                  if (d.status == "downloading" || held_status(d.status)) return false;
                                  gone.push_back(d.id);
                                  return true;
                              }),
               list.end());
    return gone;
}

// What the list of "remember downloads" stores: a paused or stopped download as cancelled.
inline void as_logged(const std::vector<DownloadItemInfo>& list, std::vector<DownloadItemInfo>& out) {
    out = list;
    for (auto& d : out)
        if (held_status(d.status)) d.status = "canceled";
}

// ==================== THE SERVER'S ANSWER ====================
// An ETag that is not weak, else Last-Modified; "" when neither can be used.
inline std::string strong_validator(const std::string& etag, const std::string& last_modified) {
    if (!etag.empty() && etag.rfind("W/", 0) != 0) return etag;
    return last_modified;
}

// A later answer is about the same file and its bytes are the file's own bytes.
inline bool same_file(const std::string& validator, const std::string& etag, const std::string& last_modified,
                      const std::string& content_encoding) {
    if (!content_encoding.empty() && content_encoding != "identity") return false;
    return !validator.empty() && (etag == validator || last_modified == validator);
}

// ==================== PART FILES ====================
// Only files with these endings are ever removed or cut.
inline const std::string kPartEnd = ".perow-part";

// "<target>.perow-part", then "<target>.2.perow-part" while another download holds the name.
inline std::string part_name(const std::string& target, int n) { return target + (n > 1 ? "." + std::to_string(n) : "") + kPartEnd; }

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

// Puts `from` behind the first `have` bytes of `into` (anything after them is cut first, so a repeated call after a
// broken one is safe). False when something failed; `into` is then cut back to `have`.
inline bool append_file(const std::string& into, const std::string& from, uint64_t have) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(into, ec);
    if (ec || size < have) return false;
    std::filesystem::resize_file(into, have, ec);
    if (ec) return false;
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
    if (!ok) std::filesystem::resize_file(into, have, ec);
    return ok;
}

// ==================== KEPT FOR A RESTART ====================
// Downloads of normal tabs only: address, validator, sizes and target. No cookies, no headers.
inline constexpr size_t kMaxSaved = 100;
inline constexpr size_t kMaxSavedBytes = 1u << 20;
inline constexpr int64_t kKeepSeconds = 30 * 24 * 3600;  // older parts are removed at start

struct Saved {
    long long pid = 0;  // the window that holds it
    int64_t when = 0;   // seconds since 1970 of the last change
    std::string status;  // "paused" or "stopped"
    uint64_t have = 0, total = 0;
    std::string validator, url, target, part;
};

// A line of the file may have been damaged or edited: only a web address, our own part name beside an absolute target
// and a validator that can go into a request header are taken.
inline bool usable(const Saved& s) {
    if (s.status != "paused" && s.status != "stopped") return false;
    if (s.total == 0 || s.have > s.total) return false;
    if (s.validator.empty() || s.validator.size() > 512) return false;
    for (unsigned char c : s.validator)
        if (c < 0x20 || c == 0x7f) return false;
    if (s.url.empty() || download_log::clean_address(s.url) != s.url) return false;
    if (s.target.size() > 4096 || s.part.size() > 4096 || !is_part_name(s.part)) return false;
    const std::filesystem::path target(s.target), part(s.part);
    return target.is_absolute() && part.is_absolute() && target.parent_path() == part.parent_path();
}

inline std::string serialize(const std::vector<Saved>& list) {
    std::string out;
    size_t count = 0;
    for (const auto& s : list) {
        if (!usable(s) || count >= kMaxSaved) continue;
        const std::string line = std::to_string(s.pid) + "\t" + std::to_string(s.when) + "\t" + s.status + "\t" + std::to_string(s.have) + "\t" +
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
        if (f.size() != 9) continue;
        Saved s;
        uint64_t pid = 0, when = 0;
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
