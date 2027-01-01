#pragma once
// Browser profiles (by roman a. s. arco). Main is the data folder as it always was; every other profile is a folder of
// its own below <base>/profiles/<id>/. The folders say which profiles exist, <base>/profiles/names.tsv only how they are
// called. A process holds a shared lock on <profile>/in-use.lock while it lives, so an open profile is never deleted.
// No GTK; every function takes the base folder (the data folder of Main).

#include "bookmark_backups.hpp"
#include "passkeys.hpp"  // PasskeyStore: which keyring entry the passkey PIN of a profile uses
#include "platform.hpp"
#include "profiles_api.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace horeyeus::profiles {

inline constexpr const char* kMainId = "main";
inline constexpr const char* kMainName = "Main";
inline constexpr size_t kMaxProfiles = 20;  // Main included
inline constexpr size_t kMaxNameChars = 40;
inline constexpr size_t kMaxIdChars = 64;

// ==================== RULES AND PATHS ====================
inline bool valid_id(const std::string& id) {
    if (id.empty() || id.size() > kMaxIdChars) return false;
    for (const char c : id)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    return true;
}

inline std::string trimmed_name(const std::string& name) {
    const size_t from = name.find_first_not_of(' ');
    return from == std::string::npos ? std::string() : name.substr(from, name.find_last_not_of(' ') - from + 1);
}

// "" for a name that can be given to a profile, else the sentence for the user. Expects a trimmed name.
inline std::string name_error(const std::string& name) {
    static const char* const kControl = "A name cannot contain control characters.";
    if (name.empty()) return "Enter a name.";
    size_t chars = 0;
    for (size_t i = 0; i < name.size(); ++chars) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        const size_t n = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        if (!n || i + n > name.size()) return kControl;  // not UTF-8
        unsigned long code = n == 1 ? c : c & (0x7Fu >> n);
        for (size_t k = 1; k < n; ++k) {
            const unsigned char d = static_cast<unsigned char>(name[i + k]);
            if ((d & 0xC0) != 0x80) return kControl;
            code = (code << 6) | (d & 0x3Fu);
        }
        // Control characters, and the ones that break a line or turn the writing direction of what follows.
        if (code < 0x20 || (code >= 0x7F && code <= 0x9F) || turns_text(code)) return kControl;
        i += n;
    }
    return chars > kMaxNameChars ? "This name is too long." : "";
}

inline std::filesystem::path profiles_dir(const std::string& base_root) { return std::filesystem::path(base_root) / "profiles"; }
inline std::filesystem::path dir_of(const std::string& base_root, const std::string& id) {
    return id == kMainId ? std::filesystem::path(base_root) : profiles_dir(base_root) / id;
}
inline std::filesystem::path names_file(const std::string& base_root) { return profiles_dir(base_root) / "names.tsv"; }

// Main always is; another one when its folder is there. Creates nothing. Other profiles are for Linux and Windows.
inline bool exists(const std::string& base_root, const std::string& id) {
    if (id == kMainId) return true;
#if defined(__linux__) || defined(_WIN32)
    std::error_code ec;
    return valid_id(id) && std::filesystem::is_directory(dir_of(base_root, id), ec);
#else
    (void)base_root;
    return false;
#endif
}

// ==================== THE SYSTEM KEYRING ====================
// The keyring entry of one secret of the AI companion. Main keeps the name it always had.
inline std::string keyring_id(const std::string& profile, const std::string& name) {
    return profile == kMainId ? "hyai-" + name : "hyai-" + profile + "-" + name;
}
inline constexpr const char* kKeyringMark = "in-keyring-";  // <profile>/in-keyring-<name>: stored there (not for Main)

// Set by the program at start: removes one entry, false when nothing was removed. Unset: there is no keyring.
inline std::function<bool(const std::string&)>& keyring_erase() {
    static std::function<bool(const std::string&)> erase;
    return erase;
}

// ==================== THE PROGRAM MENU ====================
// Set by the program at start: takes the website apps of a deleted profile, whose folder is now `dir`, out of the program
// menu; false when one stayed. Unset: there is nothing to do.
inline std::function<bool(const std::string&, const std::filesystem::path&)>& apps_erase() {
    static std::function<bool(const std::string&, const std::filesystem::path&)> erase;
    return erase;
}

// ==================== THE ACTIVE PROFILE ====================
namespace detail {

struct State {
    std::string id = kMainId;
    std::string base;  // set by activate()
    int lock = -1;     // the shared lock on in-use.lock
#if defined(_WIN32)
    HANDLE hold = INVALID_HANDLE_VALUE;  // the open in-use.lock
#endif
};
inline State& state() {
    static State s;
    return s;
}

inline std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

using Names = std::vector<std::pair<std::string, std::string>>;  // id, name

// false: the file is there and cannot be read. Lines that are not "id<tab>name" are skipped and set `damaged`.
inline bool read_names(const std::string& base_root, Names& out, std::string* text = nullptr, bool* damaged = nullptr) {
    std::string stored;
    const auto read = bookmark_backups::read_file(names_file(base_root), stored);
    if (read == bookmark_backups::Read::Failed) return false;
    for (size_t at = 0; at < stored.size();) {
        size_t end = stored.find('\n', at);
        if (end == std::string::npos) end = stored.size();
        const std::string line = stored.substr(at, end - at);
        at = end + 1;
        const size_t tab = line.find('\t');
        const std::string id = line.substr(0, tab);
        // A name stored before with a direction mark is shown without it, not dropped.
        const std::string name = tab == std::string::npos ? std::string() : without_turning(line.substr(tab + 1));
        if (valid_id(id) && name_error(name).empty()) out.push_back({id, name});
        else if (damaged && !line.empty()) *damaged = true;
    }
    if (text) *text = std::move(stored);
    return true;
}

inline std::string name_in(const Names& names, const std::string& id) {
    for (const auto& [i, n] : names)
        if (i == id) return n;
    return id == kMainId ? std::string(kMainName) : id;
}

// The folders below profiles/ that are profiles.
inline std::vector<std::string> folder_ids(const std::string& base_root) {
    std::vector<std::string> out;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(profiles_dir(base_root), ec), end; !ec && it != end; it.increment(ec)) {
        const std::string id = it->path().filename().string();
        std::error_code is_ec;
        if (id != kMainId && valid_id(id) && it->is_directory(is_ec)) out.push_back(id);
    }
    return out;
}

// Under the folder lock: replaces `id`'s line (an empty name removes it). A file with lines nobody can read is kept aside.
inline bool write_name(const std::string& base_root, const std::string& id, const std::string& name) {
    Names names;
    std::string before;
    bool damaged = false;
    if (!read_names(base_root, names, &before, &damaged)) return false;
    if (damaged) {
        std::filesystem::path aside = names_file(base_root);
        aside += ".damaged";
        std::error_code ec;
        if (!std::filesystem::exists(aside, ec)) bookmark_backups::write_whole(aside, before);
    }
    std::string text;
    for (const auto& [i, n] : names)
        if (i != id) text += i + "\t" + n + "\n";
    if (!name.empty()) text += id + "\t" + name + "\n";
    return platform::write_private_file(names_file(base_root), text, true);
}

#if !defined(_WIN32)
inline int open_lock(const std::filesystem::path& dir) {
    return ::open((dir / "in-use.lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
}
#endif

#if defined(_WIN32)
// in-use.lock: every window of a profile keeps it open and lets others read it only, so whoever can open it without
// sharing anything knows that no window has the profile. Windows closes it when the process ends, however it ends.
inline HANDLE open_use(const std::filesystem::path& dir, DWORD share, DWORD how) {
    return CreateFileW((dir / "in-use.lock").c_str(), GENERIC_READ, share, nullptr, how, FILE_ATTRIBUTE_NORMAL, nullptr);
}
#endif

// True when some process holds the profile in `dir`.
inline bool held(const std::filesystem::path& dir) {
#if defined(_WIN32)
    const HANDLE h = open_use(dir, 0, OPEN_EXISTING);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_SHARING_VIOLATION;
    CloseHandle(h);
    return false;
#else
    const int fd = ::open((dir / "in-use.lock").c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    const bool busy = ::flock(fd, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    ::close(fd);
    return busy;
#endif
}

inline const char* other_window() { return "Another window is changing the profiles. Try again."; }
inline const char* gone() { return "This profile no longer exists."; }
inline const char* not_saved() { return "The profile could not be saved."; }
inline const char* twice() { return "There is already a profile with this name."; }

inline bool name_taken(const std::string& base_root, const Names& names, const std::string& name, const std::string& except) {
    const std::string wanted = lower(name);
    std::vector<std::string> ids = folder_ids(base_root);
    ids.push_back(kMainId);
    for (const std::string& id : ids)
        if (id != except && lower(name_in(names, id)) == wanted) return true;
    return false;
}

// True when Main or a profile in the list protects its passkeys with this entry.
inline bool passkey_secret_used(const std::string& base_root, const std::string& secret) {
    std::vector<std::string> ids = folder_ids(base_root);
    ids.push_back(kMainId);
    for (const std::string& id : ids) {
        passkeys::PasskeyStoreData data;
        if (passkeys::PasskeyStore(dir_of(base_root, id) / passkeys::kStoreFileName).load(data) && data.os_secret_id == secret) return true;
    }
    return false;
}

// What the profile `id`, whose folder is now `dir`, put into the system keyring: the entries of the AI companion and the
// secret behind its passkey PIN. Never one that Main or another profile uses. false: one that was there may have stayed.
inline bool forget_keyring(const std::string& base_root, const std::string& id, const std::filesystem::path& dir) {
    std::map<std::string, bool> entries;  // keyring id -> known to be stored there
    for (const char* name : {"byok_key", "gateway_token"}) entries[keyring_id(id, name)] = false;
    const std::string mark = kKeyringMark;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string file = it->path().filename().string();
        if (file.rfind(mark, 0) != 0) continue;
        const std::string name = file.substr(mark.size());
        if (valid_id(name) && name.find('-') == std::string::npos) entries[keyring_id(id, name)] = true;  // no '-': no other profile's
    }
    bool all = true;
    passkeys::PasskeyStoreData data;
    if (!passkeys::PasskeyStore(dir / passkeys::kStoreFileName).load(data)) all = false;  // which entry it used cannot be told
    else if (!data.os_secret_id.empty() && data.os_secret_id.rfind("hyai-", 0) != 0 && !passkey_secret_used(base_root, data.os_secret_id))
        entries[data.os_secret_id] = true;
    for (const auto& [entry, known] : entries)
        if (!(keyring_erase() && keyring_erase()(entry)) && known) all = false;
    return all;
}

}  // namespace detail

inline std::string active_id() { return detail::state().id; }

// ==================== STARTING PROGRAMS ====================
// The profile a starting browser was told to use, taken out of the environment: nothing it starts may inherit it, so
// that a link from another program opens in Main.
inline std::string take_env_profile() {
    const char* value = std::getenv("PEROW_PROFILE_ID");
    const std::string id = value ? value : "";
#if defined(_WIN32)
    ::_putenv_s("PEROW_PROFILE_ID", "");
#else
    ::unsetenv("PEROW_PROFILE_ID");
#endif
    return id;
}
// The option that makes a browser started by this one use the profile `id`; "" for Main.
inline std::string profile_option(const std::string& id) { return id == kMainId ? std::string() : "--profile=" + id; }
// The command line of another window of this profile. The address it opens is never on it (start_url.hpp).
inline std::vector<std::string> window_args(const std::string& exe) {
    std::vector<std::string> args{exe};
    if (active_id() != kMainId) args.push_back(profile_option(active_id()));
    return args;
}
// The engine keeps remembered HTTP sign-ins in the system keyring by server name, one entry for all. Only Main uses it.
inline bool keyring_sign_ins_allowed() { return active_id() == kMainId; }

// The data folder of Main, also while another profile is active.
inline std::string base_root() {
    const std::string& base = detail::state().base;
    return base.empty() ? platform::user_data_dir("perow") : base;
}

inline std::string active_name() {
    detail::Names names;
    detail::read_names(base_root(), names);
    return detail::name_in(names, active_id());
}

// Releases the lock and makes Main the active profile again.
inline void deactivate() {
    detail::State& s = detail::state();
#if !defined(_WIN32)
    if (s.lock >= 0) ::close(s.lock);
#else
    if (s.hold != INVALID_HANDLE_VALUE) CloseHandle(s.hold);
#endif
    platform::data_dir_override().clear();
    s = detail::State{};
}

// Makes `id` the profile of this process: the data folder moves there and the folder is marked as in use. "" or what is
// wrong; then nothing has changed. It never creates the folder of another profile.
inline std::string activate(const std::string& base_root, const std::string& id) {
    if (!exists(base_root, id)) return detail::gone();
    const std::filesystem::path dir = dir_of(base_root, id);
    int fd = -1;
#if !defined(_WIN32)
    if (id == kMainId) platform::ensure_private_dir(dir);
    fd = detail::open_lock(dir);
    if (fd >= 0) {
        bool busy = false;
        // A window that looks whether the profile is open holds the lock for a moment; one that deletes it, longer.
        for (int i = 0; i < 500; ++i) {
            busy = ::flock(fd, LOCK_SH | LOCK_NB) != 0 && errno == EWOULDBLOCK;
            if (!busy) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        struct stat st {};
        if (id != kMainId && (busy || ::fstat(fd, &st) != 0 || st.st_nlink == 0 || !exists(base_root, id))) {
            ::close(fd);
            return detail::gone();
        }
    } else if (id != kMainId) {
        return "This profile cannot be opened.";
    }
#else
    if (id == kMainId) platform::ensure_private_dir(dir);
    HANDLE hold = INVALID_HANDLE_VALUE;
    // A window that looks whether the profile is open has the file to itself for a moment.
    for (int i = 0; i < 500; ++i) {
        hold = detail::open_use(dir, FILE_SHARE_READ, OPEN_ALWAYS);
        if (hold != INVALID_HANDLE_VALUE || GetLastError() != ERROR_SHARING_VIOLATION) break;
        Sleep(2);
    }
    if (id != kMainId && (hold == INVALID_HANDLE_VALUE || !exists(base_root, id))) {
        if (hold != INVALID_HANDLE_VALUE) CloseHandle(hold);
        return hold == INVALID_HANDLE_VALUE ? "This profile cannot be opened." : detail::gone();
    }
#endif
    deactivate();
    detail::State& s = detail::state();
    s.id = id;
    s.base = base_root;
    s.lock = fd;
#if defined(_WIN32)
    s.hold = hold;
#endif
    if (id != kMainId) platform::data_dir_override() = dir.string();
    return "";
}

// ==================== LIST, CREATE, RENAME, REMOVE ====================
// Main first, then by name.
inline std::vector<Profile> list(const std::string& base_root) {
    detail::Names names;
    detail::read_names(base_root, names);  // unreadable: the profiles are listed under their ids
    std::vector<Profile> out;
    for (const std::string& id : detail::folder_ids(base_root)) out.push_back({id, detail::name_in(names, id), false, false});
    std::sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) {
        const std::string x = detail::lower(a.name), y = detail::lower(b.name);
        return x != y ? x < y : a.id < b.id;
    });
    out.insert(out.begin(), Profile{kMainId, detail::name_in(names, kMainId), false, false});
    for (Profile& p : out) {
        p.active = p.id == active_id();
        p.in_use = detail::held(dir_of(base_root, p.id));
    }
    return out;
}

inline std::string create(const std::string& base_root, const std::string& name, std::string& id_out) {
    id_out.clear();
    const std::string wanted = trimmed_name(name);
    if (const std::string error = name_error(wanted); !error.empty()) return error;
    const std::filesystem::path root = profiles_dir(base_root);
    if (!platform::ensure_private_dir(root)) return detail::not_saved();
    const platform::FolderLock lock(root);
    if (lock.busy()) return detail::other_window();
    detail::Names names;
    if (!detail::read_names(base_root, names)) return detail::not_saved();
    if (detail::folder_ids(base_root).size() + 1 >= kMaxProfiles) return "You have 20 profiles. Delete one to add another.";
    if (detail::name_taken(base_root, names, wanted, "")) return detail::twice();

    // Random, so that a new profile never gets the id (and with it the keyring entries) of a deleted one.
    std::string id;
    std::error_code ec;
    for (int attempt = 0; attempt < 8 && id.empty(); ++attempt) {
        unsigned char bytes[5];
        if (!platform::secure_random_bytes(bytes, sizeof bytes)) return detail::not_saved();
        std::string made = "p";
        for (const unsigned char b : bytes) {
            made.push_back("0123456789abcdef"[b >> 4]);
            made.push_back("0123456789abcdef"[b & 15]);
        }
        if (std::filesystem::create_directory(root / made, ec)) id = made;
    }
    if (id.empty() || !platform::ensure_private_dir(root / id) || !detail::write_name(base_root, id, wanted)) {
        if (!id.empty()) std::filesystem::remove(root / id, ec);
        return detail::not_saved();
    }
    id_out = id;
    return "";
}

inline std::string rename(const std::string& base_root, const std::string& id, const std::string& name) {
    if (id == kMainId) return "The main profile cannot be renamed.";
    const std::string wanted = trimmed_name(name);
    if (const std::string error = name_error(wanted); !error.empty()) return error;
    std::error_code ec;
    if (!valid_id(id) || !std::filesystem::is_directory(dir_of(base_root, id), ec)) return detail::gone();
    const platform::FolderLock lock(profiles_dir(base_root));
    if (lock.busy()) return detail::other_window();
    detail::Names names;
    if (!detail::read_names(base_root, names)) return detail::not_saved();
    if (detail::name_taken(base_root, names, wanted, id)) return detail::twice();
    return detail::write_name(base_root, id, wanted) ? "" : detail::not_saved();
}

inline std::string remove(const std::string& base_root, const std::string& id) {
    static const char* const kFailed = "This profile could not be deleted.";
    if (id == kMainId) return "Your first profile. It cannot be deleted.";
    std::error_code ec;
    if (!valid_id(id) || !std::filesystem::is_directory(dir_of(base_root, id), ec)) return detail::gone();
    if (id == active_id()) return "Close this window to delete this profile from another one.";
    const std::filesystem::path root = profiles_dir(base_root);
    const platform::FolderLock lock(root);
    if (lock.busy()) return detail::other_window();
#if !defined(_WIN32)
    const int fd = detail::open_lock(dir_of(base_root, id));
    if (fd < 0) return kFailed;
    struct Close {
        int fd;
        ~Close() { ::close(fd); }
    } close_at_end{fd};
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) return errno == EWOULDBLOCK ? "This profile is open in another window." : kFailed;
#else
    if (detail::held(dir_of(base_root, id))) return "This profile is open in another window.";
#endif
    // Out of the list in one step: a folder that is only half removed is never shown or opened again.
    std::filesystem::rename(root / id, root / (".deleted-" + id), ec);
    if (ec) return kFailed;
    detail::write_name(base_root, id, "");
    bool all = true, keys = true, menu = true;
    std::vector<std::filesystem::path> dead;  // with what an earlier, interrupted removal left
    for (std::filesystem::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename().string().rfind(".deleted-", 0) == 0) dead.push_back(it->path());
    for (const auto& path : dead) {
        const std::string was = path.filename().string().substr(9);  // ".deleted-"
        // Never for "main" and never for a profile that is there: those entries are in use.
        if (valid_id(was) && !exists(base_root, was)) {
            if (!detail::forget_keyring(base_root, was, path)) keys = false;
            if (apps_erase() && !apps_erase()(was, path)) menu = false;
        }
        std::filesystem::remove_all(path, ec);
        if (ec) all = false;
    }
    if (!all || (!keys && !menu)) return "Not everything of this profile could be deleted.";
    if (!keys) return "The profile was deleted, but its key could not be removed from the system keyring.";
    return menu ? "" : "The profile was deleted, but its apps are still in the program menu.";
}

}  // namespace horeyeus::profiles
