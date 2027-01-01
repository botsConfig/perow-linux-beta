#pragma once
// Small cross-platform OS helpers: data and temp dirs, atomic file writes, env vars, download saving.

#include <system_error>
#include <cstdint>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <string>

#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <process.h>
  #include <windows.h>
  #include <bcrypt.h>
  #pragma comment(lib, "bcrypt.lib")
#elif defined(__APPLE__)
  #include <fcntl.h>
  #include <mach-o/dyld.h>
  #include <sys/file.h>
  #include <sys/stat.h>
  #include <unistd.h>
#else
  #include <fcntl.h>
  #include <sys/file.h>
  #include <sys/random.h>
  #include <sys/stat.h>
  #include <unistd.h>
#endif

namespace horeyeus::platform {

// ==================== FILES AND PROCESS ====================
inline void atomic_replace_file(const std::filesystem::path& from, const std::filesystem::path& to, std::error_code& ec) {
#if defined(_WIN32)
    if (!MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        ec = std::error_code(static_cast<int>(GetLastError()), std::system_category());
    else ec.clear();
#else
    std::filesystem::rename(from, to, ec);
#endif
}

// Creates the directory if needed and, on Linux/macOS, makes it owner-only (0700), also tightening an older 0755 one.
// Only this one directory: nothing above or below it is touched. Windows keeps its per-user profile ACLs. Returns
// whether the directory exists afterwards.
inline bool ensure_private_dir(const std::filesystem::path& dir) {
    if (dir.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (!std::filesystem::is_directory(dir, ec)) return false;
#if !defined(_WIN32)
    ::chmod(dir.c_str(), 0700);  // fails harmlessly on a directory owned by someone else
#endif
    return true;
}

// Whether reading `file` through `in` ended in an error instead of at its end. libc++ (macOS) tells a failed read and the
// end of the file apart nowhere: both just set eof. There, an end before the last byte counts as an error as well, so
// that a file which could only be read in part never passes for a short or an empty one.
inline bool read_failed(std::ifstream& in, const std::filesystem::path& file) {
    if (in.bad()) return true;
#if defined(_LIBCPP_VERSION)
    std::error_code ec;
    if (!in.is_open() || !in.eof()) return false;
    if (!std::filesystem::is_regular_file(file, ec)) return std::filesystem::exists(file, ec);
    const std::uintmax_t size = std::filesystem::file_size(file, ec);
    if (ec) return true;
    const auto state = in.rdstate();
    in.clear();
    const std::streamoff at = in.tellg();
    in.clear(state);
    return at < 0 || static_cast<std::uintmax_t>(at) < size;
#else
    (void)file;
    return false;
#endif
}

// Writes the bytes to `target` so that no other user can ever read them. Linux/macOS: a sibling temp file created
// 0600 (never a looser mode, even briefly), written through the descriptor, then renamed over `target`; an old 0644
// file is replaced by a 0600 one and a crash mid-write leaves the previous file whole. durable: the temp file is also
// on the disk before the rename, so that a power cut cannot leave an empty file. It can take a while: for small settings
// files that are not written while the user types. Windows: a sibling temp file as well, then renamed over `target`; the
// profile folder's access list keeps it from other users.
inline bool write_private_file(const std::filesystem::path& target, const std::string& content, bool durable = false) {
#if defined(_WIN32)
    std::error_code ec;
    std::filesystem::path tmp = target;
    tmp += L".tmp";
    std::filesystem::remove(tmp, ec);
    const HANDLE file = ::CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    const char* p = content.data();
    size_t left = content.size();
    while (ok && left > 0) {
        DWORD n = 0;
        ok = ::WriteFile(file, p, static_cast<DWORD>(left < (1u << 30) ? left : (1u << 30)), &n, nullptr) && n > 0;
        p += n;
        left -= n;
    }
    if (ok && durable) ok = ::FlushFileBuffers(file) != 0;
    if (!::CloseHandle(file)) ok = false;
    if (ok) {
        // Another window or a virus scanner may have the old file open for a moment: the rename is tried for a while.
        for (int i = 0;; ++i) {
            atomic_replace_file(tmp, target, ec);
            if (i == 100 || (ec.value() != ERROR_ACCESS_DENIED && ec.value() != ERROR_SHARING_VIOLATION)) break;
            ::Sleep(2);
        }
        ok = !ec;
    }
    if (!ok) std::filesystem::remove(tmp, ec);
    return ok;
#else
    std::error_code ec;
    const std::filesystem::path tmp = target.string() + ".tmp";
    std::filesystem::remove(tmp, ec);
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    bool ok = ::fchmod(fd, 0600) == 0;
    const char* p = content.data();
    size_t left = content.size();
    while (ok && left > 0) {
        const ssize_t n = ::write(fd, p, left);
        if (n < 0) { if (errno == EINTR) continue; ok = false; break; }
        p += n;
        left -= static_cast<size_t>(n);
    }
    if (ok && durable && ::fsync(fd) != 0) ok = false;
    if (::close(fd) != 0) ok = false;
    if (ok) {
        atomic_replace_file(tmp, target, ec);
        ok = !ec;
    }
    if (!ok) std::filesystem::remove(tmp, ec);
    return ok;
#endif
}

// Says that a file is another one than before, without reading it. Settings files are written by renaming, so the file's
// number changes with every write; the times cover a change in place. All zero: there is no file.
struct FileStamp {
    unsigned long long number = 0, size = 0;
    long long modified = 0, changed = 0;
    bool operator==(const FileStamp&) const = default;
};
inline FileStamp file_stamp(const std::filesystem::path& file) {
    FileStamp s;
#if defined(_WIN32)
    std::error_code ec;
    const auto size = std::filesystem::file_size(file, ec);
    if (ec) return s;
    const auto written = std::filesystem::last_write_time(file, ec);
    if (ec) return s;
    s.number = 1;
    s.size = size;
    s.modified = static_cast<long long>(written.time_since_epoch().count());
#else
    struct stat st {};
    if (::stat(file.c_str(), &st) != 0) return s;
  #if defined(__APPLE__)
    const struct timespec modified = st.st_mtimespec, changed = st.st_ctimespec;
  #else
    const struct timespec modified = st.st_mtim, changed = st.st_ctim;
  #endif
    s.number = static_cast<unsigned long long>(st.st_ino);
    s.size = static_cast<unsigned long long>(st.st_size);
    s.modified = static_cast<long long>(modified.tv_sec) * 1000000000 + modified.tv_nsec;
    s.changed = static_cast<long long>(changed.tv_sec) * 1000000000 + changed.tv_nsec;
#endif
    return s;
}

// Until when a FolderLock waits for another window. Unset: 100 ms from now. A closing window sets one time for all.
inline std::optional<std::chrono::steady_clock::time_point>& lock_deadline() {
    static thread_local std::optional<std::chrono::steady_clock::time_point> until;
    return until;
}

// Every browser window is its own process. Hold this between reading a shared file and writing it again: a lock on the
// folder itself (Windows: a lock named after it), no extra file. The wait is short, so a window never hangs. When busy() is true, another window has the
// folder: nothing may be written then (save_later.hpp keeps the change). Not re-entrant.
struct FolderLock {
    // None: no lock is possible here (the folder cannot be opened, or a file system without flock).
    enum class State { Held, Busy, None };
    State state = State::None;
    bool busy() const { return state == State::Busy; }
#if !defined(_WIN32)
    int fd = -1;
    explicit FolderLock(const std::filesystem::path& dir) : fd(::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)) {
        if (fd < 0) return;
        const auto until = lock_deadline().value_or(std::chrono::steady_clock::now() + std::chrono::milliseconds(100));
        while (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
            if (errno != EWOULDBLOCK && errno != EINTR) return;
            if (std::chrono::steady_clock::now() >= until) {
                state = State::Busy;
                return;
            }
            ::usleep(2000);
        }
        state = State::Held;
    }
    ~FolderLock() { if (fd >= 0) ::close(fd); }
#else
    // Windows: a named mutex for the folder, so that the other windows (processes of their own) wait their turn. A
    // window that dies gives it up. A thread may take its own mutex twice; taken() says no to that, as flock does.
    HANDLE mutex = nullptr;
    std::wstring name;
    static std::set<std::wstring>& taken() {
        static thread_local std::set<std::wstring> names;
        return names;
    }
    // One name for one folder, however its path is written: FNV-1a of the full path in lower case.
    static std::wstring name_of(const std::filesystem::path& dir) {
        std::error_code ec;
        std::wstring full = std::filesystem::weakly_canonical(dir, ec).wstring();
        if (ec || full.empty()) full = dir.wstring();
        while (!full.empty() && (full.back() == L'\\' || full.back() == L'/')) full.pop_back();
        if (!full.empty()) ::CharLowerBuffW(full.data(), static_cast<DWORD>(full.size()));
        unsigned long long hash = 14695981039346656037ull;
        for (const wchar_t c : full) hash = (hash ^ static_cast<unsigned long long>(c)) * 1099511628211ull;
        return L"Local\\perow-folder-" + std::to_wstring(hash);
    }
    explicit FolderLock(const std::filesystem::path& dir) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) return;
        name = name_of(dir);
        mutex = ::CreateMutexW(nullptr, FALSE, name.c_str());
        if (!mutex) return;
        const auto until = lock_deadline().value_or(std::chrono::steady_clock::now() + std::chrono::milliseconds(100));
        for (;;) {
            if (!taken().count(name)) {
                const DWORD got = ::WaitForSingleObject(mutex, 0);
                if (got == WAIT_OBJECT_0 || got == WAIT_ABANDONED) break;
                if (got != WAIT_TIMEOUT) return;
            }
            if (std::chrono::steady_clock::now() >= until) {
                state = State::Busy;
                return;
            }
            ::Sleep(2);
        }
        taken().insert(name);
        state = State::Held;
    }
    ~FolderLock() {
        if (state == State::Held) {
            taken().erase(name);
            ::ReleaseMutex(mutex);
        }
        if (mutex) ::CloseHandle(mutex);
    }
#endif
    FolderLock(const FolderLock&) = delete;
    FolderLock& operator=(const FolderLock&) = delete;
};

inline long long current_pid() {
#if defined(_WIN32)
    return static_cast<long long>(_getpid());
#else
    return static_cast<long long>(getpid());
#endif
}

inline std::filesystem::path temp_root_dir() {
    std::error_code ec;
    auto p = std::filesystem::temp_directory_path(ec);
    if (!ec && !p.empty()) return p;
#if defined(_WIN32)
    const char* t = std::getenv("TEMP");
    if (t && *t) return std::filesystem::path(t);
    return std::filesystem::path("C:\\Temp");
#else
    return std::filesystem::path("/tmp");
#endif
}

// ==================== DATA AND TEMP DIRECTORIES ====================
// The data folder of the active browser profile (profiles.hpp). Empty: the main one. Linux and Windows read it.
inline std::string& data_dir_override() {
    static std::string dir;
    return dir;
}

inline std::string user_data_dir(const std::string& app_name) {
#if defined(_WIN32)
    if (app_name == "perow" && !data_dir_override().empty()) return data_dir_override();
    const char* local_app = std::getenv("LOCALAPPDATA");
    if (local_app && *local_app) {
        return (std::filesystem::path(local_app) / app_name).string();
    }
    const char* profile = std::getenv("USERPROFILE");
    if (profile && *profile) {
        return (std::filesystem::path(profile) / ("." + app_name)).string();
    }
    return (temp_root_dir() / (app_name + "-data")).string();
#elif defined(__APPLE__)
    if (app_name == "perow" && !data_dir_override().empty()) return data_dir_override();
    const char* home = std::getenv("HOME");
    if (home && *home) {
        return (std::filesystem::path(home) / "Library" / "Application Support" / app_name).string();
    }
    return (temp_root_dir() / (app_name + "-data")).string();
#else
    if (app_name == "perow" && !data_dir_override().empty()) return data_dir_override();
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && *xdg) {
        return (std::filesystem::path(xdg) / app_name).string();
    }
    const char* home = std::getenv("HOME");
    if (home && *home) {
        return (std::filesystem::path(home) / ".local" / "share" / app_name).string();
    }
    return (temp_root_dir() / (app_name + "-data")).string();
#endif
}

inline std::filesystem::path executable_dir() {
#if defined(_WIN32)
    char buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameA(nullptr, buf, static_cast<DWORD>(sizeof(buf)));
    if (n > 0 && n < sizeof(buf)) {
        return std::filesystem::path(buf).parent_path();
    }
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t sz = static_cast<uint32_t>(sizeof(buf));
    if (_NSGetExecutablePath(buf, &sz) == 0) {
        std::error_code ec;
        auto canon = std::filesystem::weakly_canonical(buf, ec);
        return (!ec ? canon : std::filesystem::path(buf)).parent_path();
    }
#else
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return std::filesystem::path(buf).parent_path();
    }
#endif
    std::error_code ec;
    return std::filesystem::current_path(ec);
}

// ==================== TIME AND ENVIRONMENT ====================
inline void local_time_safe(std::time_t t, std::tm& out) {
#if defined(_WIN32)
    localtime_s(&out, &t);
#else
    localtime_r(&t, &out);
#endif
}

// UTC counterpart of local_time_safe. Returns false if the time cannot be converted.
inline bool utc_time_safe(std::time_t t, std::tm& out) {
#if defined(_WIN32)
    return gmtime_s(&out, &t) == 0;
#else
    return gmtime_r(&t, &out) != nullptr;
#endif
}

// ==================== SECURE RANDOM ====================
// Fills `out` with n bytes from the operating system's CSPRNG (Linux getrandom, macOS arc4random_buf, Windows
// BCryptGenRandom). Returns false only if the system source fails; callers must then not use the buffer.
inline bool secure_random_bytes(void* out, size_t n) {
    if (n == 0) return true;
    if (!out) return false;
#if defined(_WIN32)
    return BCryptGenRandom(nullptr, static_cast<PUCHAR>(out), static_cast<ULONG>(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
#elif defined(__APPLE__)
    arc4random_buf(out, n);
    return true;
#else
    unsigned char* p = static_cast<unsigned char*>(out);
    size_t left = n;
    while (left > 0) {
        const ssize_t got = ::getrandom(p, left, 0);
        if (got < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        p += got;
        left -= static_cast<size_t>(got);
    }
    return true;
#endif
}

inline void set_env_no_overwrite(const char* name, const char* value) {
#if defined(_WIN32)
    if (!std::getenv(name)) {
        _putenv_s(name, value);
    }
#else
    setenv(name, value, 0);
#endif
}

inline const char* os_name() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#else
    return "Linux";
#endif
}

// ==================== DOWNLOADS AND ENCODING ====================
inline std::filesystem::path downloads_dir() {
#if defined(_WIN32)
    const char* profile = std::getenv("USERPROFILE");
    if (profile && *profile) {
        return std::filesystem::path(profile) / "Downloads";
    }
    return temp_root_dir();
#else
    const char* home = std::getenv("HOME");
    if (home && *home) {
        return std::filesystem::path(home) / "Downloads";
    }
    return temp_root_dir();
#endif
}

inline std::string sanitize_filename(const std::string& raw, const std::string& fallback = "perow-note.html") {
    size_t slash = raw.find_last_of("/\\");
    std::string base = (slash == std::string::npos) ? raw : raw.substr(slash + 1);
    std::string out;
    out.reserve(base.size());
    for (unsigned char c : base) {
        if (std::isalnum(c) || c == '.' || c == '-' || c == '_') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('-');
        }
    }
    // Strip leading dots and collapse ".." to avoid hidden files or traversal
    while (!out.empty() && (out.front() == '.' || out.front() == '-')) {
        out.erase(out.begin());
    }
    size_t pos = 0;
    while ((pos = out.find("..")) != std::string::npos) {
        out.replace(pos, 2, ".");
    }
    if (out.empty()) return fallback;
    if (out.size() > 120) out.resize(120);
    return out;
}

inline std::string base64_decode(const std::string& input) {
    static const int kRev[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-2,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };
    std::string out;
    out.reserve((input.size() * 3) / 4);
    int val = 0;
    int bits = -8;
    for (unsigned char c : input) {
        int d = kRev[c];
        if (d == -1) continue;
        if (d == -2) break; // '=' padding
        val = (val << 6) | d;
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<char>((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

inline std::string save_download_file(const std::string& raw_filename,
                                      const std::string& payload,
                                      bool is_base64,
                                      const std::filesystem::path& override_dir = {}) {
    std::filesystem::path dir = override_dir.empty() ? downloads_dir() : override_dir;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::string safe = sanitize_filename(raw_filename);
    std::filesystem::path target = dir / safe;
    std::string bytes = is_base64 ? base64_decode(payload) : payload;
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out) return {};
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) return {};
    return target.string();
}

} // namespace horeyeus::platform
