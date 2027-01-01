#pragma once
// The temp folder of one run, "<temp>/perow-session-<pid>-<token>": its name, when the run that made it is gone, and
// how a leftover one is deleted without ever leaving it. Used by main.cpp, win_session_data.hpp and the tests.
#include "legacy_names.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#endif

namespace horeyeus::session_dirs {

// "perow-session-<pid>-<token>" (or the older prefix) -> pid, or -1 when the name is not one of ours.
inline long long session_dir_pid(const std::string& name) {
    size_t i = 0;
    for (const char* prefix : horeyeus::kSessionDirPrefixes)
        if (name.rfind(prefix, 0) == 0) { i = std::char_traits<char>::length(prefix); break; }
    if (i == 0 || name.size() <= i) return -1;
    long long pid = 0;
    size_t digits = 0;
    while (i < name.size() && name[i] >= '0' && name[i] <= '9' && digits < 10) { pid = pid * 10 + (name[i] - '0'); ++i; ++digits; }
    if (digits == 0 || i >= name.size() || name[i] != '-' || i + 1 >= name.size()) return -1;
    for (size_t k = i + 1; k < name.size(); ++k) {
        const char c = name[k];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return -1;
    }
    return pid;
}

// What the system says of the process whose number a folder carries. started: 0 when it cannot be known.
struct Owner {
    bool running = false;
    bool browser = true;  // its program is this browser
    unsigned long long started = 0;
};

// Whether the run that made the folder is over: no such process, another program under its number, or a process that
// started after the folder was made (the number was given out again). made and started are on one clock.
inline bool owner_gone(const Owner& owner, unsigned long long made, unsigned long long slack) {
    if (!owner.running || !owner.browser) return true;
    return owner.started != 0 && made != 0 && owner.started > made + slack;
}

// A link of any kind (symlink, junction, mount point). Never entered.
inline bool is_link(const std::filesystem::path& path) {
#if defined(_WIN32)
    const DWORD attributes = ::GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    std::error_code ec;
    return std::filesystem::is_symlink(std::filesystem::symlink_status(path, ec));
#endif
}

// Deletes all it can of `path`; what is locked stays for another try, and the rest still goes. A link is removed
// itself, nothing behind it is touched. True when `path` is gone.
inline bool remove_tree(const std::filesystem::path& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!is_link(path) && fs::symlink_status(path, ec).type() == fs::file_type::directory) {
        std::vector<fs::path> entries;  // listed first: deleting while listing can skip names
        for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) entries.push_back(it->path());
        for (const auto& entry : entries) remove_tree(entry);
    }
    fs::remove(path, ec);
    return fs::symlink_status(path, ec).type() == fs::file_type::not_found;
}

// The leftover folders of earlier runs, directly in `temp`: only the exact names, never a link, never one whose run
// still goes on. owner(pid) and made(folder) answer from the system. Returns how many are gone now.
inline int sweep(const std::filesystem::path& temp, const std::function<Owner(long long)>& owner,
                 const std::function<unsigned long long(const std::filesystem::path&)>& made, unsigned long long slack) {
    namespace fs = std::filesystem;
    std::vector<fs::path> gone;
    std::error_code ec;
    for (fs::directory_iterator it(temp, ec), end; !ec && it != end; it.increment(ec)) {
        std::string name;
        const fs::path last = it->path().filename();
        for (const auto c : last.native()) {
            if (static_cast<unsigned>(c) > 127) { name.clear(); break; }  // not one of ours
            name += static_cast<char>(c);
        }
        const long long pid = session_dir_pid(name);
        if (pid <= 0) continue;
        std::error_code sec;
        if (is_link(it->path()) || it->symlink_status(sec).type() != fs::file_type::directory) continue;
        if (owner_gone(owner(pid), made(it->path()), slack)) gone.push_back(it->path());
    }
    int removed = 0;
    for (const auto& folder : gone) removed += remove_tree(folder) ? 1 : 0;
    return removed;
}

} // namespace horeyeus::session_dirs
