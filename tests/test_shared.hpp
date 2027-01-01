#pragma once
// Helpers that more than one test file uses. A file that uses one includes this header; nothing here depends on the
// order of the test files.
#include "test_common.hpp"
#include "../src/favicon_fetch.hpp"
#include "../src/feed_fetch.hpp"
#include "../src/highlights_api.hpp"
#include "../src/save_later.hpp"

#if !defined(_WIN32)
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>

// ---- A source file of the program as text (fix 01 of 2.9.0 and later fixes) ----
inline std::string fix_01_source(const char* name) {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// ---- The lists of translated texts (item n1_10b) ----
// One quoted string starting at line[at]; only \" and \\ are escapes, no control characters.
inline bool n1_10b_string(const std::string& line, size_t& at, std::string& out) {
    out.clear();
    if (at >= line.size() || line[at] != '"') return false;
    for (++at; at < line.size(); ++at) {
        char c = line[at];
        if (c == '"') { ++at; return true; }
        if (static_cast<unsigned char>(c) < 0x20) return false;
        if (c == '\\') {
            if (++at >= line.size() || (line[at] != '"' && line[at] != '\\')) return false;
            c = line[at];
        }
        out += c;
    }
    return false;
}

// A page pattern's value at s[at] ({1} carried over, {t1} looked up itself): where it ends, or 0 when there is none.
inline size_t n1_10b_value(const std::string& s, size_t at) {
    if (at >= s.size() || s[at] != '{') return 0;
    size_t j = at + 1;
    if (j < s.size() && s[j] == 't') ++j;
    const size_t digits = j;
    while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
    return j > digits && j < s.size() && s[j] == '}' ? j + 1 : 0;
}

// The placeholders of a text, sorted. False when they are not well nested or a '<' is not a placeholder.
inline bool n1_10b_marks(const std::string& s, std::vector<std::string>& out) {
    out.clear();
    std::vector<std::string> open;
    for (size_t i = s.find('<'); i != std::string::npos; i = s.find('<', i + 1)) {
        size_t j = i + 1;
        const bool close = j < s.size() && s[j] == '/';
        if (close) ++j;
        const size_t digits = j;
        while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
        if (j == digits) return false;
        const std::string id = s.substr(digits, j - digits);
        const bool self = !close && j < s.size() && s[j] == '/';
        if (self) ++j;
        if (j >= s.size() || s[j] != '>') return false;
        out.push_back(s.substr(i, j + 1 - i));
        if (close) {
            if (open.empty() || open.back() != id) return false;
            open.pop_back();
        } else if (!self) open.push_back(id);
    }
    for (size_t i = s.find('{'); i != std::string::npos; i = s.find('{', i + 1))
        if (const size_t end = n1_10b_value(s, i)) out.push_back(s.substr(i, end - i));
    std::sort(out.begin(), out.end());
    return open.empty();
}

// Reads the lines of one array against its list: a listed text once, not empty, with the same placeholders.
// Returns what is wrong with the first bad line ("" when all are right); done receives the texts.
inline std::string n1_10b_entries(const std::string& joined, const std::set<std::string>& listed, bool values_only, std::set<std::string>& done) {
    std::istringstream lines(joined);
    for (std::string line; std::getline(lines, line);) {
        if (line.empty()) continue;
        std::string en, tr;
        std::vector<std::string> in_en, in_tr;
        size_t at = 0;
        const bool shape = n1_10b_string(line, at, en) && at < line.size() && line[at] == ':' && n1_10b_string(line, ++at, tr) &&
                           line.compare(at, std::string::npos, ",") == 0;
        if (!shape) return "not \"English\":\"text\", -> " + line;
        if (!listed.count(en)) return "not a listed text -> " + en;
        if (!done.insert(en).second) return "twice -> " + en;
        if (tr.find_first_not_of(' ') == std::string::npos) return "empty -> " + en;
        if (!n1_10b_marks(en, in_en) || !n1_10b_marks(tr, in_tr) || in_en != in_tr) return "other placeholders -> " + line;
        if (tr.find("</script") != std::string::npos) return "ends the script -> " + line;
        // A page pattern: its values never touch.
        for (size_t i = en.find('{'); i != std::string::npos; i = en.find('{', i + 1))
            if (const size_t end = n1_10b_value(en, i); end && n1_10b_value(en, end)) return "two values touch -> " + line;
        // A text the browser draws: every placeholder is a value (<n/>), and two never touch.
        if (values_only && en.find("/><") != std::string::npos) return "two values touch -> " + line;
        for (const auto& mark : in_en)
            if (values_only && mark.compare(mark.size() - 2, 2, "/>") != 0) return "not a value placeholder -> " + line;
    }
    return "";
}

// ---- A highlight (fix 09 of 2.9.0) ----
inline horeyeus::highlights::Mark f09_mark(const std::string& id, const std::string& url) {
    horeyeus::highlights::Mark m;
    m.id = id;
    m.url = url;
    m.text = "some words";
    m.color = "yellow";
    m.at = 1;
    return m;
}

// ---- Files and another window holding a folder (fix 14 of 2.9.0) ----
inline std::string f14_read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
inline void f14_write(const fs::path& file, const std::string& text) { std::ofstream(file, std::ios::binary | std::ios::trunc) << text; }
inline void f14_add(const fs::path& file, const std::string& lines) { std::ofstream(file, std::ios::binary | std::ios::app) << lines; }
inline bool f14_has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
inline fs::path f14_dir(const char* name) {
    const fs::path dir = test_tmp_path(name);
    fs::create_directories(dir);
    return dir;
}

// Another window: it has the folder until release().
#if !defined(_WIN32)
struct F14Held {
    int fd;
    explicit F14Held(const fs::path& dir) : fd(::open(dir.c_str(), O_RDONLY | O_DIRECTORY)) { ::flock(fd, LOCK_EX); }
    void release() {
        if (fd >= 0) ::close(fd);
        fd = -1;
    }
    ~F14Held() { release(); }
    F14Held(const F14Held&) = delete;
};
#else
struct F14Held {
    std::optional<horeyeus::platform::FolderLock> lock;
    explicit F14Held(const fs::path& dir) { lock.emplace(dir); }
    void release() { lock.reset(); }
};
#endif

// A queue without a timer for one test. Every lock is tried once, so that a busy one costs no time. Declared after the
// objects that write, so that it is stopped before they go.
struct F14Queue {
    F14Queue() {
        horeyeus::save_later::start([] {});
        horeyeus::platform::lock_deadline() = std::chrono::steady_clock::time_point::min();
    }
    ~F14Queue() {
        horeyeus::save_later::stop(std::chrono::milliseconds(0));
        horeyeus::platform::lock_deadline().reset();
    }
};

// ---- A write that fails (fix2_05) ----
// A folder where the file is written first: the file can be read, but not replaced.
inline void f05_block(const fs::path& file) { fs::create_directories(fs::path(file.string() + ".tmp") / "full"); }
inline void f05_unblock(const fs::path& file) { fs::remove_all(fs::path(file.string() + ".tmp")); }

// ---- Source files and pieces of them (fix2_13, used by fix2_25 too) ----
namespace test_fix2_13_detail {

inline std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
inline void put(const fs::path& file, const std::string& text) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}
inline std::string source(const char* file) { return slurp(fs::path(__FILE__).parent_path().parent_path() / "src" / file); }
// The text of one function: from its first line to the closing brace at the start of a line.
inline std::string body(const std::string& text, const std::string& head) {
    const std::size_t a = text.find(head);
    if (a == std::string::npos) return "";
    return text.substr(a, text.find("\n}\n", a) - a);
}
inline std::size_t count(const std::string& text, const std::string& part) {
    std::size_t n = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}

}  // namespace test_fix2_13_detail

// ---- The system's look-up and curl, stood in for (fix2_02, used by fix2_11 too) ----
namespace fix2_02 {

// Stands in for the system's look-up. Each name has its answers in order; the last one repeats. Unknown names fail.
struct Names {
    std::map<std::string, std::vector<std::vector<std::string>>> answers;
    std::vector<std::string> asked;
    horeyeus::ai::LookupFn before = horeyeus::ai::lookup_fn();
    Names() {
        horeyeus::ai::lookup_fn() = [this](const std::string& host, std::vector<std::string>& out) {
            const size_t n = static_cast<size_t>(std::count(asked.begin(), asked.end(), host));
            asked.push_back(host);
            const auto it = answers.find(host);
            out = it == answers.end() ? std::vector<std::string>() : it->second[std::min(n, it->second.size() - 1)];
            return !out.empty();
        };
    }
    ~Names() { horeyeus::ai::lookup_fn() = before; }
    void reset() { answers.clear(); asked.clear(); }
};

// Stands in for curl.
struct Curl {
    std::vector<std::string> answers;
    std::vector<std::vector<std::string>> calls;
    std::function<void(const std::vector<std::string>&, std::string&, int&)> run = [this](const std::vector<std::string>& args,
                                                                                         std::string& out, int& code) {
        calls.push_back(args);
        out = calls.size() <= answers.size() ? answers[calls.size() - 1] : std::string();
        code = 0;
    };
    void reset(std::vector<std::string> with) { calls.clear(); answers = std::move(with); }
    // The value after --resolve of one call, "" when it has none.
    std::string pin(size_t call) const {
        if (call >= calls.size()) return "no such call";
        const auto at = std::find(calls[call].begin(), calls[call].end(), "--resolve");
        return at == calls[call].end() || at + 1 == calls[call].end() ? std::string() : *(at + 1);
    }
};

}  // namespace fix2_02
