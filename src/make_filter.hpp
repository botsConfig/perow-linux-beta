#pragma once
// `perow --make-filter <list file> [<list file>...] <store folder> <name>` (by roman a. s. arco): turns block lists into
// one compiled WebKit filter in a short-lived process of its own, so that the browser only has to load it. Runs without a
// display and without gtk_init. Writes <store folder>/<name>.hosts before the filter is saved, then prints one line
// "ok <rules> <left_out> <unsupported>" and exits 0; otherwise one line on stderr and exit 1. The arguments and the line
// are pure and unit-tested; the rest is Linux only.

#include "filter_hosts.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace horeyeus::make_filter {

inline constexpr const char* kFlag = "--make-filter";
inline constexpr size_t kMaxListBytes = 20u * 1024u * 1024u;  // each list file
inline constexpr size_t kMaxTotalBytes = 2 * kMaxListBytes;   // all of them together
inline constexpr int kMaxSeconds = 300;

struct Request {
    std::vector<std::string> lists;
    std::string store, name;
};

// The name becomes a file name: [a-z0-9-] only.
inline bool valid_name(const std::string& name) {
    if (name.empty() || name.size() > 100) return false;
    for (char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    return true;
}

// The argument list of the process that does the work.
inline std::vector<std::string> args(const std::string& program, const Request& request) {
    std::vector<std::string> out = {program, kFlag};
    out.insert(out.end(), request.lists.begin(), request.lists.end());
    out.push_back(request.store);
    out.push_back(request.name);
    return out;
}

// What stands after the flag.
inline bool parse_request(const std::vector<std::string>& rest, Request& out) {
    if (rest.size() < 3 || !valid_name(rest.back()) || rest[rest.size() - 2].empty()) return false;
    out.lists.assign(rest.begin(), rest.end() - 2);
    out.store = rest[rest.size() - 2];
    out.name = rest.back();
    return true;
}

struct Result {
    size_t rules = 0, left_out = 0, unsupported = 0;
};

inline std::string ok_line(const Result& r) {
    return "ok " + std::to_string(r.rules) + " " + std::to_string(r.left_out) + " " + std::to_string(r.unsupported);
}

// Reads the first line of what the process printed; anything but a whole "ok ..." line is a failure.
inline bool parse_ok(const std::string& output, Result& out) {
    const std::string line = output.substr(0, output.find('\n'));
    if (line.rfind("ok ", 0) != 0) return false;
    size_t at = 3, values[3] = {};
    for (int i = 0; i < 3; ++i) {
        if (i && (at >= line.size() || line[at++] != ' ')) return false;
        size_t digits = 0;
        while (at < line.size() && line[at] >= '0' && line[at] <= '9' && digits < 9)
            values[i] = values[i] * 10 + static_cast<size_t>(line[at++] - '0'), ++digits;
        if (!digits) return false;
    }
    if (at != line.size()) return false;
    out = {values[0], values[1], values[2]};
    return true;
}

}  // namespace horeyeus::make_filter

#if defined(__linux__)

#include "gtk_webkit_abi.hpp"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace horeyeus::make_filter {

// args() with this program's own path. After an update replaced the file, the link still starts the running one.
inline std::vector<std::string> command(const Request& request) {
    std::error_code ec;
    std::string program = std::filesystem::read_symlink("/proc/self/exe", ec).string();
    if (ec || !std::filesystem::exists(program, ec)) program = "/proc/self/exe";
    return args(program, request);
}

namespace detail {

inline int fail(const std::string& why) {
    std::cerr << "make-filter: " << why << "\n";
    return 1;
}

inline void too_long(int) {
    static const char text[] = "make-filter: took too long\n";
    [[maybe_unused]] const auto n = write(2, text, sizeof(text) - 1);
    _exit(1);
}

// Appends the file to `text`; only a regular file within both limits.
inline bool read_list(const std::string& path, std::string& text) {
    struct stat st{};
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || static_cast<size_t>(st.st_size) > kMaxListBytes)
        return false;
    std::ifstream in(path, std::ios::binary);
    std::string part(static_cast<size_t>(st.st_size), '\0');
    if (!in || !in.read(part.data(), static_cast<std::streamsize>(part.size()))) return false;
    if (text.size() + part.size() > kMaxTotalBytes) return false;
    text += part;
    text.push_back('\n');
    return true;
}

// Temporary file, fsync, rename.
inline bool write_file(const std::string& path, const std::string& data) {
    const std::string tmp = path + ".tmp";
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < data.size()) {
        const auto n = write(fd, data.data() + done, data.size() - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        done += static_cast<size_t>(n);
    }
    const bool ok = done == data.size() && fsync(fd) == 0;
    if (close(fd) != 0 || !ok || std::rename(tmp.c_str(), path.c_str()) != 0) {
        unlink(tmp.c_str());
        return false;
    }
    return true;
}

struct Saved {
    WebKitUserContentFilterStore* store = nullptr;
    bool done = false, ok = false;
    std::string error;
};

inline void on_saved(GObject*, GAsyncResult* result, gpointer data) {
    auto* s = static_cast<Saved*>(data);
    GError* err = nullptr;
    WebKitUserContentFilter* filter = webkit_user_content_filter_store_save_finish(s->store, result, &err);
    if (err) {
        if (err->message) s->error = err->message;
        g_error_free(err);
    }
    if (filter) webkit_user_content_filter_unref(filter);
    s->ok = filter != nullptr;
    s->done = true;
}

}  // namespace detail

// The whole process; `argv` holds what stands after the flag.
inline int run(int argc, char** argv) {
    using detail::fail;
    Request request;
    if (!parse_request(std::vector<std::string>(argv, argv + argc), request))
        return fail("expected <list file>... <store folder> <name>");
    std::signal(SIGALRM, detail::too_long);
    alarm(kMaxSeconds);
    [[maybe_unused]] const int priority = nice(10);

    std::string text;
    for (const auto& path : request.lists)
        if (!detail::read_list(path, text)) return fail("a list file could not be read or is too large");

    Result result;
    size_t skipped = 0, blocks_taken = 0;
    const std::string json = abp_to_content_rules_json(text, kWebKitMaxRules, &skipped, &blocks_taken, &result.left_out);
    result.unsupported = skipped - result.left_out;
    result.rules = count_rules(json);
    if (result.rules == 0) return fail("the list holds no rules this browser can use");

    std::error_code ec;
    std::filesystem::create_directories(request.store, ec);
    const std::string hosts = (std::filesystem::path(request.store) / (request.name + ".hosts")).string();
    if (!detail::write_file(hosts, HostIndex::from_list(text, blocks_taken).serialized()))
        return fail("the store folder could not be written");

    detail::Saved saved;
    saved.store = webkit_user_content_filter_store_new(request.store.c_str());
    GBytes* bytes = g_bytes_new(json.data(), json.size());
    webkit_user_content_filter_store_save(saved.store, request.name.c_str(), bytes, nullptr, detail::on_saved, &saved);
    g_bytes_unref(bytes);
    while (!saved.done) g_main_context_iteration(nullptr, 1);
    g_object_unref(saved.store);
    alarm(0);
    if (!saved.ok) return fail("the filter was refused: " + saved.error);
    std::cout << ok_line(result) << std::endl;
    return 0;
}

}  // namespace horeyeus::make_filter

#endif
