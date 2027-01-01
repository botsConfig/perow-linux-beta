#pragma once
// The to-do list of the start page (by roman a. s. arco): <data root>/todo.tsv, one line per entry, newest first:
// id, state (0 open, 1 done), time, text with \\ \t \n \r escaped. Owner-only, written new, synced and renamed under
// a lock on the folder, and read again under that lock before every change, so two windows never lose an entry.
// A damaged file is kept as todo.tsv.bad and the list starts empty. A file that cannot be read is never written over.

#include "passkeys.hpp"  // sanitize_utf8
#include "platform.hpp"
#include "text_util.hpp"

#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace horeyeus::todo {

constexpr size_t kMaxEntries = 100;
constexpr size_t kMaxChars = 200;                  // characters of one text
constexpr std::uintmax_t kMaxFileBytes = 256 * 1024;

struct Entry {
    std::string id;  // 8 to 32 of 0-9a-f
    bool done = false;
    std::int64_t time = 0;
    std::string text;
};

// The stored list after a call, and what went wrong: "" nothing, "full", "save". `changed`: the call did its work.
struct Result {
    std::vector<Entry> list;
    std::string error;
    bool changed = false;
};

inline std::filesystem::path file_of(const std::string& data_root) { return std::filesystem::path(data_root) / "todo.tsv"; }

namespace detail {

inline size_t characters(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

inline bool valid_id(const std::string& id) {
    return id.size() >= 8 && id.size() <= 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

// The text as it is stored: clean UTF-8 without control characters (line breaks and tabs stay), trimmed.
// "" when there is nothing left or it is longer than kMaxChars.
inline std::string clean_text(const std::string& raw) {
    if (raw.size() > kMaxChars * 8) return std::string();
    std::string s;
    for (char c : passkeys::sanitize_utf8(raw))
        if ((static_cast<unsigned char>(c) >= 0x20 && c != 0x7f) || c == '\n' || c == '\t' || c == '\r') s.push_back(c);
    s = trim_space(s);
    return characters(s) > kMaxChars ? std::string() : s;
}

inline std::string escaped(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\t') out += "\\t";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    return out;
}

inline bool unescaped(const std::string& s, std::string& out) {
    out.clear();
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\') { out.push_back(s[i]); continue; }
        if (++i == s.size()) return false;
        if (s[i] == '\\') out.push_back('\\');
        else if (s[i] == 't') out.push_back('\t');
        else if (s[i] == 'n') out.push_back('\n');
        else if (s[i] == 'r') out.push_back('\r');
        else return false;
    }
    return true;
}

inline bool parse_line(const std::string& line, Entry& e) {
    const size_t a = line.find('\t');
    const size_t b = a == std::string::npos ? a : line.find('\t', a + 1);
    const size_t c = b == std::string::npos ? b : line.find('\t', b + 1);
    if (c == std::string::npos || line.find('\t', c + 1) != std::string::npos) return false;
    e.id = line.substr(0, a);
    const std::string state = line.substr(a + 1, b - a - 1), when = line.substr(b + 1, c - b - 1);
    const auto r = std::from_chars(when.data(), when.data() + when.size(), e.time);
    if (!valid_id(e.id) || (state != "0" && state != "1") || when.empty() || r.ec != std::errc() || r.ptr != when.data() + when.size()) return false;
    e.done = state == "1";
    std::string text;
    if (!unescaped(line.substr(c + 1), text) || characters(text) > kMaxChars) return false;
    e.text = passkeys::sanitize_utf8(text);
    return !e.text.empty();
}

// False when the file is there but cannot be read. A damaged one is put aside (only with `may_move`: under the lock).
inline bool read(const std::string& data_root, std::vector<Entry>& out, bool may_move) {
    namespace fs = std::filesystem;
    out.clear();
    const fs::path file = file_of(data_root);
    std::error_code ec;
    const fs::file_status st = fs::status(file, ec);
    if (st.type() == fs::file_type::not_found) return true;
    if (ec || st.type() != fs::file_type::regular) return false;
    const std::uintmax_t size = fs::file_size(file, ec);
    if (ec) return false;
    bool damaged = size > kMaxFileBytes;
    if (!damaged) {
        std::ifstream in(file, std::ios::binary);
        if (!in) return false;
        std::set<std::string> ids;
        for (std::string line; !damaged && std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            Entry e;
            damaged = out.size() == kMaxEntries || !parse_line(line, e) || !ids.insert(e.id).second;
            if (!damaged) out.push_back(std::move(e));
        }
        if (platform::read_failed(in, file)) return false;
    }
    if (!damaged) return true;
    out.clear();
    if (!may_move) return true;
    fs::rename(file, fs::path(file.string() + ".bad"), ec);
    return !ec;
}

inline std::string new_id() {
    unsigned char raw[8];
    if (!platform::secure_random_bytes(raw, sizeof raw)) return std::string();
    std::string id;
    for (unsigned char c : raw) {
        id.push_back("0123456789abcdef"[c >> 4]);
        id.push_back("0123456789abcdef"[c & 15]);
    }
    return id;
}

// Reads under the lock, lets `edit` change the list (it returns "" to save, "-" to leave the file alone, else the
// error) and writes it. The result always holds what is stored.
template <class Edit>
Result change(const std::string& data_root, Edit edit) {
    Result r;
    if (data_root.empty()) { r.error = "save"; return r; }
    std::error_code ec;
    std::filesystem::create_directories(data_root, ec);
    const platform::FolderLock lock(data_root);
    const bool readable = read(data_root, r.list, !lock.busy());
    if (!readable || lock.busy()) { r.error = "save"; return r; }
    std::vector<Entry> next = r.list;
    const std::string error = edit(next);
    if (!error.empty()) {
        if (error != "-") r.error = error;
        return r;
    }
    std::string text;
    for (const Entry& e : next) text += e.id + '\t' + (e.done ? "1" : "0") + '\t' + std::to_string(e.time) + '\t' + escaped(e.text) + '\n';
    if (!platform::write_private_file(file_of(data_root), text, true)) { r.error = "save"; return r; }
    r.list = std::move(next);
    r.changed = true;
    return r;
}

}  // namespace detail

// The entries, newest first.
inline std::vector<Entry> load(const std::string& data_root) {
    std::vector<Entry> out;
    if (data_root.empty()) return out;
    const platform::FolderLock lock(data_root);
    detail::read(data_root, out, !lock.busy());
    return out;
}

// A new entry goes to the front. An empty or too long text changes nothing and is no error: the field stops it.
inline Result restore(const std::string& data_root, const std::string& text, bool done, std::int64_t now) {
    return detail::change(data_root, [&](std::vector<Entry>& list) -> std::string {
        const std::string clean = detail::clean_text(text);
        if (clean.empty()) return "-";
        if (list.size() >= kMaxEntries) return "full";
        const std::string id = detail::new_id();
        if (id.empty()) return "save";
        list.insert(list.begin(), Entry{id, done, now, clean});
        return std::string();
    });
}

inline Result add(const std::string& data_root, const std::string& text, std::int64_t now) { return restore(data_root, text, false, now); }

inline Result set_done(const std::string& data_root, const std::string& id, bool done) {
    return detail::change(data_root, [&](std::vector<Entry>& list) -> std::string {
        for (Entry& e : list)
            if (e.id == id) {
                e.done = done;
                return std::string();
            }
        return "-";
    });
}

inline Result remove(const std::string& data_root, const std::string& id) {
    return detail::change(data_root, [&](std::vector<Entry>& list) -> std::string {
        for (auto it = list.begin(); it != list.end(); ++it)
            if (it->id == id) {
                list.erase(it);
                return std::string();
            }
        return "-";
    });
}

inline Result clear_done(const std::string& data_root) {
    return detail::change(data_root, [&](std::vector<Entry>& list) -> std::string {
        const size_t before = list.size();
        std::erase_if(list, [](const Entry& e) { return e.done; });
        return list.size() == before ? "-" : std::string();
    });
}

}  // namespace horeyeus::todo
