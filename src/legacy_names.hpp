// The names earlier releases used (the product was renamed twice) and how their addresses are carried forward.
// Standard library only, so every part of the program can include it.
#pragma once

#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

namespace horeyeus {

// ==================== INTERNAL ADDRESS SCHEME ====================
// Only kScheme is ever registered with a web view, so only a document of that scheme can hold the bridge privilege.
// An address with an older scheme is rewritten before it is loaded; stored files are not rewritten in bulk.
inline constexpr const char* kScheme = "perow://";
inline constexpr const char* kLegacyScheme = "prowseir://";
inline constexpr const char* kLegacySchemes[] = {"horeyeus://", kLegacyScheme};

// An address of an older internal scheme (in any letter case) in the current one; anything else unchanged.
inline std::string migrate_legacy_scheme(std::string v) {
    for (const char* old : kLegacySchemes) {
        const std::size_t n = std::char_traits<char>::length(old);
        if (v.size() < n) continue;
        std::size_t i = 0;
        while (i < n && std::tolower(static_cast<unsigned char>(v[i])) == old[i]) ++i;
        if (i == n) return kScheme + v.substr(n);
    }
    return v;
}

inline bool has_legacy_scheme(const std::string& v) { return migrate_legacy_scheme(v) != v; }

// ==================== PROGRAM NAMES ====================
// The new name first, then the one earlier releases ship: an update package from the public channel, or an installed
// copy, may still use it.
#if defined(_WIN32)
inline constexpr const char* kBrowserNames[] = {"perow.exe", "horeyeus-base.exe"};
inline constexpr const char* kLauncherNames[] = {"perow-launcher.exe", "horeyeus-launcher.exe"};
#else
inline constexpr const char* kBrowserNames[] = {"perow", "horeyeus-base"};
inline constexpr const char* kLauncherNames[] = {"perow-launcher", "horeyeus-launcher"};
#endif

// The first of `names` that is a file in `dir`; an empty path when none is.
inline std::filesystem::path find_program(const std::filesystem::path& dir, const char* const (&names)[2]) {
    std::error_code ec;
    for (const char* name : names)
        if (std::filesystem::is_regular_file(dir / name, ec)) return dir / name;
    return {};
}

// The folder a running browser finds its files and programs in; exe_dir is where it was started from. An update renames
// app/ to app.backup/ and deletes it while the browser still runs from it: the files are then in the new app/ beside it.
// Every other folder, and one without the new app/ and its launcher, is returned unchanged.
inline std::filesystem::path live_app_dir(const std::filesystem::path& exe_dir) {
    std::error_code ec;
    if (exe_dir.filename() == "app.backup" && !std::filesystem::exists(exe_dir, ec)) {
        const std::filesystem::path app = exe_dir.parent_path() / "app";
        if (!find_program(app, kLauncherNames).empty()) return app;
    }
    return exe_dir;
}

// The running browser's program, to start another window from. link is what /proc/self/exe names. A program the update
// left no replacement for stays as it is, so starting it fails.
inline std::filesystem::path live_program(std::string link) {
    const std::string deleted = " (deleted)";  // the binary was replaced by an update while running
    if (link.size() > deleted.size() && link.compare(link.size() - deleted.size(), deleted.size(), deleted) == 0)
        link.resize(link.size() - deleted.size());
    const std::filesystem::path exe(link);
    const std::filesystem::path dir = live_app_dir(exe.parent_path());
    if (dir == exe.parent_path()) return exe;
    std::error_code ec;
    if (std::filesystem::is_regular_file(dir / exe.filename(), ec)) return dir / exe.filename();
    const std::filesystem::path renamed = find_program(dir, kBrowserNames);  // the update carries the other name only
    return renamed.empty() ? exe : renamed;
}

// Session folders in the temp directory, "<prefix><pid>-<token>": leftovers of either name are swept.
inline constexpr const char* kSessionDirPrefixes[] = {"perow-session-", "horeyeus-base-session-"};

// ==================== USER AGENT ====================
// The browser's own part of the user agent. "Horeyeus/<version>" stays beside it: the account, forum and sync
// services recognise the browser by that token.
inline std::string user_agent_product(const std::string& version) { return "PEROW/" + version + " Horeyeus/" + version; }

// ==================== ENVIRONMENT VARIABLES ====================
// Every HOREYEUS_<name> the program or a helper it starts reads can be given as PEROW_<name>; the new one wins.
inline constexpr const char* kEnvNames[] = {"DEV", "LAUNCHED", "UDP_RELAY", "UDP_DIAL", "UDP_RELAY_INFO", "REDUCE_MOTION",
                                            "OPEN_MENU_AT_START", "PASSKEY_EVAL_REPLY", "VOTE_ORIGIN"};
inline void apply_env_aliases() {
    for (const char* name : kEnvNames) {
        const std::string now = std::string("PEROW_") + name;
        const char* value = std::getenv(now.c_str());
        if (!value || !*value) continue;
        const std::string old = std::string("HOREYEUS_") + name;
        const std::string copy = value;
#if defined(_WIN32)
        ::_putenv_s(old.c_str(), copy.c_str());
#else
        ::setenv(old.c_str(), copy.c_str(), 1);
#endif
    }
}

// ==================== STORED IDS ====================
// The AI research board's id inside notes_boards.json was renamed with the product: migrated when the file is read.
inline std::string migrate_legacy_board_ids(std::string notes_json) {
    const std::string old = "brd-prowseir-ai", now = "brd-perow-ai";
    for (std::size_t at = notes_json.find(old); at != std::string::npos; at = notes_json.find(old, at + now.size()))
        notes_json.replace(at, old.size(), now);
    return notes_json;
}

}  // namespace horeyeus
