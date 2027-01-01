#pragma once
// What "Stay signed in" keeps beside the cookies, and the copies that earlier Windows versions made of the whole
// engine profile (by roman a. s. arco). Files only, no engine: the Windows side is win_kept.hpp.

#include "kept_cookies.hpp"
#include "session_dirs.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace horeyeus::kept_storage {

namespace fs = std::filesystem;

// ==================== SITE STORAGE ====================
// saved_data/sites/<host>/local_storage.json, as PrivacyManager writes it.
inline fs::path storage_file(const std::string& saved_dir, const std::string& host) {
    return fs::path(saved_dir) / "sites" / host / "local_storage.json";
}

// A host as it may name a folder: nothing that leaves the "sites" folder.
inline bool plain_host(const std::string& host) {
    if (host.empty() || host.size() > 253 || host.front() == '.' || host.find("..") != std::string::npos) return false;
    return std::all_of(host.begin(), host.end(), [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '-'; });
}

// The stored text of one host, "" when none or nothing in it.
inline std::string read_storage(const std::string& saved_dir, const std::string& host) {
    if (saved_dir.empty() || !plain_host(host)) return {};
    const auto text = kept_cookies::read_text(storage_file(saved_dir, host));
    return !text || *text == "{}" || text->size() > 512 * 1024 ? std::string() : *text;
}

// What the site holds now replaces the copy; a site that holds nothing any more (signed out) loses it.
inline void update_storage(const std::string& saved_dir, const std::string& host, const std::string& json) {
    if (saved_dir.empty() || !plain_host(host) || json.empty()) return;  // "": not read, the copy stays
    std::error_code ec;
    const fs::path file = storage_file(saved_dir, host);
    if (json == "{}") { fs::remove(file, ec); return; }
    if (json.size() > 512 * 1024 || !fs::is_directory(file.parent_path(), ec)) return;  // only a copy that was asked for
    platform::write_private_file(file, json);
}

// Deletes the copies of every host under the site; with `site` "" the copies of all hosts.
inline void remove_storage(const std::string& saved_dir, const std::string& site) {
    if (saved_dir.empty()) return;
    std::error_code ec;
    std::vector<fs::path> gone;
    for (fs::directory_iterator it(fs::path(saved_dir) / "sites", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string host = it->path().filename().string();
        if (site.empty() || !kept_cookies::site_for(host, {site}).empty()) gone.push_back(it->path());
    }
    for (const fs::path& dir : gone) session_dirs::remove_tree(dir);
}

// ==================== OLDER COPIES ====================
// Earlier Windows versions copied the whole engine profile to saved_data/webkit_data for "Always save data". With a
// tabs.txt it is a session saved with "Save all session data" instead, which keeps its own promise.
enum class Copy { None, Session, Old };

inline fs::path copy_dir(const std::string& saved_dir) { return fs::path(saved_dir) / "webkit_data"; }

inline Copy copy_kind(const std::string& saved_dir) {
    std::error_code ec;
    if (saved_dir.empty() || !fs::is_directory(copy_dir(saved_dir), ec)) return Copy::None;
    return fs::exists(fs::path(saved_dir) / "tabs.txt", ec) ? Copy::Session : Copy::Old;
}

// Where the engine keeps its cookies inside its profile folder, newest layout first.
inline std::vector<fs::path> engine_cookie_files() {
    const fs::path base = fs::path("EBWebView") / "Default";
    return {base / "Network" / "Cookies", base / "Cookies"};
}

// An older copy reaches the new run's engine only with its cookies and the key that opens them: the history, the
// cache and the sign-in databases of the copy are never read. False when the copy holds no cookies.
inline bool seed_cookies(const std::string& saved_dir, const std::string& data_dir) {
    if (copy_kind(saved_dir) != Copy::Old || data_dir.empty()) return false;
    const fs::path from = copy_dir(saved_dir), to(data_dir);
    std::error_code ec;
    bool found = false;
    for (const fs::path& name : engine_cookie_files()) {
        if (!fs::is_regular_file(from / name, ec)) continue;
        fs::create_directories((to / name).parent_path(), ec);
        if (!fs::copy_file(from / name, to / name, fs::copy_options::overwrite_existing, ec)) continue;
        for (const char* tail : {"-journal", "-wal", "-shm"}) {
            const fs::path side = fs::path(name.string() + tail);
            if (fs::is_regular_file(from / side, ec)) fs::copy_file(from / side, to / side, fs::copy_options::overwrite_existing, ec);
        }
        found = true;
        break;
    }
    if (!found) return false;
    const fs::path key = fs::path("EBWebView") / "Local State";
    if (fs::is_regular_file(from / key, ec)) fs::copy_file(from / key, to / key, fs::copy_options::overwrite_existing, ec);
    return true;
}

// Whether a copied profile holds page storage naming one of the sites.
inline bool storage_names(const std::string& saved_dir, const std::vector<std::string>& sites) {
    std::error_code ec;
    const fs::path base = copy_dir(saved_dir) / "EBWebView" / "Default";
    for (const char* kind : {"Local Storage", "IndexedDB"}) {
        for (fs::recursive_directory_iterator it(base / kind, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            std::string text;
            if (it->is_regular_file(ec) && it->file_size(ec) <= 8u * 1024 * 1024) {
                std::ifstream in(it->path(), std::ios::binary);
                text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            }
            for (const std::string& site : sites)
                for (const std::string& mark : {"://" + site, "." + site, "_" + site + "_"})
                    if (text.find(mark) != std::string::npos || name.find(mark) != std::string::npos) return true;
        }
        ec.clear();
    }
    return false;
}

// An older copy cannot be taken apart site by site: a sign-in kept in the storage of a chosen site is lost with it.
inline bool copy_holds_storage_of(const std::string& saved_dir, const std::vector<std::string>& sites) {
    return !sites.empty() && copy_kind(saved_dir) == Copy::Old && storage_names(saved_dir, sites);
}

inline bool remove_copy(const std::string& saved_dir) {
    std::error_code ec;
    if (saved_dir.empty() || !fs::exists(copy_dir(saved_dir), ec)) return true;
    return session_dirs::remove_tree(copy_dir(saved_dir));
}

// ==================== A SAVED SESSION'S COOKIES ====================
// The engine keeps its cookie file locked while it runs, so "Save all session data" writes the cookies it lists.
inline constexpr const char* kSessionCookies = "session_cookies.tsv";

inline fs::path session_cookie_file(const std::string& saved_dir) { return copy_dir(saved_dir) / kSessionCookies; }

inline bool write_session_cookies(const std::string& saved_dir, const std::vector<kept_cookies::Cookie>& cookies) {
    if (saved_dir.empty()) return false;
    std::error_code ec;
    fs::create_directories(copy_dir(saved_dir), ec);
    kept_cookies::Store store;
    for (const kept_cookies::Cookie& c : cookies) {
        const std::string site = site_modes::base_domain(c.domain.rfind('.', 0) == 0 ? c.domain.substr(1) : c.domain);
        if (!site.empty()) kept_cookies::put(store.sites[site], c);
    }
    return platform::write_private_file(session_cookie_file(saved_dir), kept_cookies::serialize(store));
}

inline std::vector<kept_cookies::Cookie> read_session_cookies(const std::string& saved_dir, int64_t now) {
    std::vector<kept_cookies::Cookie> out;
    if (copy_kind(saved_dir) != Copy::Session) return out;
    const auto text = kept_cookies::read_text(session_cookie_file(saved_dir));
    if (!text) return out;
    for (auto& [site, cookies] : kept_cookies::without_expired(kept_cookies::parse(*text), now).sites)
        out.insert(out.end(), cookies.begin(), cookies.end());
    return out;
}

// The folders of a profile that hold nothing to keep: every cache.
inline bool cache_folder(const std::string& name) {
    for (const char* cache : {"Cache", "cache", "Code Cache", "GPUCache", "DawnCache", "DawnGraphiteCache", "DawnWebGPUCache",
                              "GraphiteDawnCache", "GrShaderCache", "ShaderCache", "CacheStorage", "ScriptCache"})
        if (name == cache) return true;
    return false;
}

// The copy of a profile for a saved session: everything but the caches. A file the engine holds locked is left out.
// `cookies` false: the engine's cookie files stay out too (they are written from the cookie manager instead).
inline void copy_profile(const fs::path& from, const fs::path& to, bool cookies = true) {
    std::error_code ec;
    fs::create_directories(to, ec);
    for (fs::recursive_directory_iterator it(from, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::error_code one;
        const fs::path target = to / it->path().lexically_relative(from);
        if (it->is_directory(one)) {
            if (cache_folder(it->path().filename().string())) it.disable_recursion_pending();
            else fs::create_directories(target, one);
        } else if (it->is_regular_file(one)) {
            if (!cookies && it->path().filename().string().rfind("Cookies", 0) == 0) continue;
            fs::create_directories(target.parent_path(), one);
            fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing, one);
        }
    }
}

// "Clear all cookies" and "Delete browsing data" also reach a saved session: its cookies and, with `storage`, what
// its pages stored.
inline void clear_session(const std::string& saved_dir, bool storage) {
    if (saved_dir.empty()) return;
    std::error_code ec;
    fs::remove(session_cookie_file(saved_dir), ec);
    const fs::path dir = copy_dir(saved_dir), base = dir / "EBWebView" / "Default";
    for (const fs::path& name : engine_cookie_files()) {
        fs::remove(dir / name, ec);
        fs::remove(dir / fs::path(name.string() + "-journal"), ec);
    }
    if (!storage) return;
    for (const char* kind : {"Local Storage", "Session Storage", "IndexedDB", "Service Worker", "databases"})
        if (fs::exists(base / kind, ec)) session_dirs::remove_tree(base / kind);
}

// "Forget this site" reaches a saved session: its cookies and, when the site stored something there, what the
// session's pages stored (the engine keeps that in files that cannot be split by site).
inline void forget_in_session(const std::string& saved_dir, const std::string& site) {
    if (site.empty() || copy_kind(saved_dir) != Copy::Session) return;
    std::error_code ec;
    if (fs::exists(session_cookie_file(saved_dir), ec)) {
        std::vector<kept_cookies::Cookie> keep;
        for (const kept_cookies::Cookie& c : read_session_cookies(saved_dir, 0))
            if (kept_cookies::site_for(c.domain, {site}).empty()) keep.push_back(c);
        write_session_cookies(saved_dir, keep);
    }
    if (!storage_names(saved_dir, {site})) return;
    const fs::path base = copy_dir(saved_dir) / "EBWebView" / "Default";
    for (const char* kind : {"Local Storage", "Session Storage", "IndexedDB", "Service Worker", "databases"})
        if (fs::exists(base / kind, ec)) session_dirs::remove_tree(base / kind);
}

} // namespace horeyeus::kept_storage
