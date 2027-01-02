// Program entry of the browser: parses the command line, loads config and privacy state, then runs BrowserApp.
// Shared by all platforms; the Linux branches set GTK/WebKit environment variables first.
#include "bookmarks.hpp"
#include "browser_ui.hpp"
#include "config.hpp"
#include "make_filter.hpp"
#include "platform.hpp"
#include "privacy_manager.hpp"
#include "profiles.hpp"
#include "session_dirs.hpp"
#include "start_url.hpp"
#if defined(__linux__)
  #include "app_window.hpp"
  #include "gtk_a11y_guard.hpp"
  #include "gtk_save_later.hpp"
  #include "gtk_webkit_abi.hpp"
  #include "passkeys_libsecret.hpp"
#elif defined(_WIN32)
  #include "app_window.hpp"
  #include "win_session_data.hpp"
  #include "win_shortcuts.hpp"
#elif defined(__APPLE__)
  #include "app_window.hpp"
  #include "mac_app_bundle.hpp"
#endif

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>
#if !defined(_WIN32)
  #include "updater.hpp"
  #include <signal.h>
  #include <sys/stat.h>
  #include <sys/types.h>
  #include <unistd.h>
#endif

// ==================== SHUTDOWN FLAG, SIGNALS AND HELP ====================
namespace horeyeus {
volatile std::sig_atomic_t g_shutdown_requested = 0;
}

namespace {

horeyeus::PrivacyManager* g_privacy = nullptr;

void cleanup_on_exit() {
    if (g_privacy) g_privacy->shutdown_and_delete_cache();
}

void signal_handler(int) {
    horeyeus::g_shutdown_requested = 1;
}

// A start that cannot go on says why. A Windows window program has no console: it would vanish without a word.
void start_failed(const std::string& why) {
    std::cerr << why << "\n";
#if defined(_WIN32)
    wchar_t text[1024] = L"";
    MultiByteToWideChar(CP_UTF8, 0, why.c_str(), -1, text, 1023);
    MessageBoxW(nullptr, text, L"PEROW", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
#endif
}

#if defined(__linux__)
// Only when the desktop says "light"; without an answer a new profile is dark.
bool desktop_asks_light() {
    FILE* in = ::popen("gsettings get org.gnome.desktop.interface color-scheme 2>/dev/null", "r");
    if (!in) return false;
    char answer[64] = {};
    const bool read = std::fgets(answer, sizeof(answer), in) != nullptr;
    ::pclose(in);
    return read && std::string(answer).find("prefer-light") != std::string::npos;
}
#endif

void print_help(const char* prog) {
    std::cout
        << "PEROW — Free Lightweight High-Contrast No-AI C++ Browser (by roman a. s. arco)\n"
        << "Copyright (c) 2026 Roman A. S. Arco. All Rights Reserved (Freeware License — see LICENSE file).\n"
        << "Platform: " << horeyeus::platform::os_name() << "\n\n"
        << "Usage:\n"
        << "  " << prog << " [URL]\n"
        << "  " << prog << " --help    Show this help message\n"
        << "  " << prog << " --profile=<id>  Open a browser profile (see perow://profiles)\n\n"
        << "All features are accessible directly from the top toolbar ('⋮' menu & '⚙' Settings).\n"
        << "  --help       Show CLI options\n\n"
        << "Highlights:\n"
        << "  - Auto-deletes browser cache on close; per-site data saving & full session save in Settings\n"
        << "  - Built-in Downloads Manager (Ctrl+J), History (Ctrl+H), Unified Project Account\n"
        << "  - Share Link (Copy URL), Bookmark (Ctrl+D), Mute Tab (Ctrl+M), Print/PDF (Ctrl+P)\n"
        << "  - Smooth inline media playback (manual F11 / player fullscreen; auto-fullscreen OFF by default)\n"
        << "  - Opt-in Privacy Controls (Tab Isolation, Tor routing, JS Blocker, Window Scale 75-200%)\n"
        << "  - 7 Themes, 5 Search Engines, Detective Notes, .pext Extensions, Settings (Ctrl+,)\n\n"
        << "Shortcuts:\n"
        << "  Ctrl+T New tab | Ctrl+W Close tab | Ctrl+Shift+T Reopen closed tab | Ctrl+Tab Next tab\n"
        << "  Ctrl+L Focus URL bar | Ctrl+F Find in page | Ctrl+D Bookmark | Ctrl+J Downloads | Ctrl+H History\n"
        << "  Ctrl+M Mute tab | Ctrl+P Print/PDF | Ctrl+, Settings | F11 Fullscreen | F12 DevTools | Alt+Left/Right History\n";
}

// ==================== TEMPORARY SESSION DIRECTORY SWEEP ====================
// The browser keeps all WebKit data and cache of a run (and of isolated and Tor tabs, which use their own
// in-memory contexts but share the session cache folder) in <temp>/perow-session-<pid>-<token>.
// PrivacyManager deletes it at exit, but WebKit's network process can write to it again afterwards
// (HSTS, resource-load statistics and storage files contain the visited host names), and a killed
// browser never deletes it. On Windows the engine still holds the files then (win_session_data.hpp).
// Only directories with exactly this name pattern (session_dirs.hpp) are ever touched.
using horeyeus::session_dirs::session_dir_pid;

#if defined(__linux__) || defined(__APPLE__)
void sweep_stale_session_dirs() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = horeyeus::platform::temp_root_dir();
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        const long long pid = session_dir_pid(name);
        if (pid <= 0) continue;
        std::error_code sec;
        const fs::file_status st = it->symlink_status(sec);
        if (sec || st.type() != fs::file_type::directory) continue;  // never follow a link
        struct stat sb;
        if (::lstat(it->path().c_str(), &sb) != 0 || sb.st_uid != ::geteuid()) continue;  // only our own
        if (::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM) continue;  // that browser still runs
        fs::remove_all(it->path(), sec);
    }
}

void final_session_sweep(const std::string& session_dir) {
    namespace fs = std::filesystem;
    if (session_dir.empty()) return;
    if (session_dir_pid(fs::path(session_dir).filename().string()) < 0) return;
    std::error_code ec;
    int stable = 0;
    for (int round = 0; round < 6 && stable < 2; ++round) {
        if (fs::exists(session_dir, ec)) { fs::remove_all(session_dir, ec); stable = 0; }
        else ++stable;
        ::usleep(120 * 1000);  // give WebKit's helper processes time to finish their last write
    }
    if (fs::exists(session_dir, ec)) fs::remove_all(session_dir, ec);
}
#elif defined(_WIN32)
void sweep_stale_session_dirs() { horeyeus::win_session::start_sweep(); }  // does not wait: a thread of its own
void final_session_sweep(const std::string& session_dir) { horeyeus::win_session::remove_session(session_dir); }
#else
void sweep_stale_session_dirs() {}
void final_session_sweep(const std::string&) {}
#endif

// ==================== HAND-OVER TO THE LAUNCHER ====================
// Started directly with perow-launcher next to it: the launcher checks for an update and starts the
// newest installed browser, with the same arguments. Windows shortcuts start the launcher themselves.
void hand_over_to_launcher(int argc, char** argv, std::string profile_option, const std::string& handed) {
#if !defined(_WIN32)
    const char* marker = horeyeus::updater::kLaunchedMarker;
    if (std::getenv(marker)) {
        ::unsetenv(marker);  // one hop only: a browser started from this one checks again
        ::unsetenv("PEROW_LAUNCHED");
        return;
    }
    const std::string launcher = horeyeus::find_program(horeyeus::platform::executable_dir(), horeyeus::kLauncherNames).string();
    if (launcher.empty() || ::access(launcher.c_str(), X_OK) != 0) return;
    std::vector<char*> args{const_cast<char*>(launcher.c_str()), const_cast<char*>("--")};
    args.insert(args.end(), argv + 1, argv + argc);
    if (!profile_option.empty()) args.push_back(profile_option.data());  // it did not come on the command line
    args.push_back(nullptr);
    ::setenv(marker, "1", 1);  // also for a launcher too old to set it
    horeyeus::start_url::set_env(handed);  // the address goes on as it came, never onto a command line
    ::execv(launcher.c_str(), args.data());
    horeyeus::start_url::set_env("");
    ::unsetenv(marker);  // could not start it: run this browser
#endif
}

} // namespace

// ==================== PROGRAM ENTRY ====================
int main(int argc, char** argv) {
    horeyeus::apply_env_aliases();  // PEROW_* variables, before anything reads the environment
    // Before any thread or other program exists: no program started from this window may inherit the profile.
    const std::string inherited = horeyeus::profiles::take_env_profile();
    const std::string handed = horeyeus::start_url::take_env();  // the address another window of PEROW opens here
    std::string initial_url;
    std::optional<std::string> asked_profile;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_help(argv[0]);
            return 0;
#if defined(__linux__)
        } else if (arg == horeyeus::make_filter::kFlag) {  // compiles block lists: no profile, no window
            return horeyeus::make_filter::run(argc - i - 1, argv + i + 1);
#endif
        } else if (arg == "--profile" || arg.rfind("--profile=", 0) == 0) {
            asked_profile = arg.size() > 10 ? arg.substr(10) : std::string();  // without an id: refused below
        } else if (arg.rfind("--", 0) != 0) {
            initial_url = arg;
        }
    }

    // The browser profile: the command line, else PEROW_PROFILE_ID. One that is not there
    // starts nothing; it never becomes Main.
    const std::string profile = asked_profile ? *asked_profile
                                : !inherited.empty() ? inherited : std::string(horeyeus::profiles::kMainId);
    if (!horeyeus::profiles::exists(horeyeus::profiles::base_root(), profile)) {
        start_failed("PEROW: there is no such profile" + (horeyeus::profiles::valid_id(profile) ? ": " + profile : std::string()));
        return 2;
    }

    hand_over_to_launcher(argc, argv, asked_profile ? std::string() : horeyeus::profiles::profile_option(profile), handed);
    initial_url = horeyeus::start_url::first_address(initial_url, handed);

    horeyeus::migrate_legacy_data_dir();  // no-op unless a pre-rename data dir exists and the new one doesn't
    // Only now: before the migration, old data would move into the new profile.
    if (const std::string error = horeyeus::profiles::activate(horeyeus::profiles::base_root(), profile); !error.empty()) {
        start_failed("PEROW: " + error);
        return 2;
    }
#if defined(__linux__)
    static horeyeus::passkeys::LibsecretOsSecretStore keyring;  // for deleting what a profile stored there
    horeyeus::profiles::keyring_erase() = [](const std::string& id) { return keyring.erase(id); };
    horeyeus::profiles::apps_erase() = [](const std::string& id, const std::filesystem::path& dir) {
        return horeyeus::site_apps::remove_profile(horeyeus::site_apps::applications_dir(), dir, id);
    };
#elif defined(_WIN32)
    horeyeus::profiles::apps_erase() = [](const std::string& id, const std::filesystem::path& dir) {
        const std::filesystem::path apps = horeyeus::site_apps::applications_dir();
        for (const auto& app : horeyeus::site_apps::list_in(apps, id)) horeyeus::win_shortcuts::remove(apps, app.id);
        return horeyeus::site_apps::remove_profile(apps, dir, id);
    };
#elif defined(__APPLE__)
    horeyeus::profiles::apps_erase() = [](const std::string& id, const std::filesystem::path& dir) {
        const std::filesystem::path apps = horeyeus::site_apps::applications_dir();
        bool removed = true;
        for (const auto& app : horeyeus::site_apps::list_in(apps, id))
            removed = horeyeus::mac_app::remove_bundle(horeyeus::mac_app::apps_folder(std::getenv("HOME")), app.id, id) && removed;
        return horeyeus::site_apps::remove_profile(apps, dir, id) && removed;
    };
#endif
#if !defined(_WIN32)
    horeyeus::platform::ensure_private_dir(horeyeus::UserConfig::data_root_dir());  // profile root: owner-only (0700)
#endif
#if defined(__linux__)
    horeyeus::g_desktop_asks_light = desktop_asks_light;  // a new profile starts with the light theme then
#endif
    horeyeus::UserConfig config;
    config.load_at_start();
    config.reset_session_privacy_controls();  // only clamps ui_scale now; the privacy switches persist
    sweep_stale_session_dirs();  // browser sessions of earlier runs that were killed or crashed

#if defined(__linux__)
    std::error_code dri_ec;
    bool has_gpu_render_node = std::filesystem::exists("/dev/dri/renderD128", dri_ec) ||
                               std::filesystem::exists("/dev/dri/card0", dri_ec);
    if (!config.hardware_acceleration && (!config.smooth_media_playback || !has_gpu_render_node)) {
        horeyeus::platform::set_env_no_overwrite("WEBKIT_DISABLE_DMABUF_RENDERER", "1");
    }
    // Software AV1 decoding is costly. Without these, WebKit reports AV1 only when a
    // hardware decoder (va*) exists, so sites send VP9 or H.264 instead.
    horeyeus::platform::set_env_no_overwrite("GST_PLUGIN_FEATURE_RANK", "dav1ddec:NONE,avdec_av1:NONE,av1dec:NONE");
#endif

#if defined(__linux__)
    horeyeus::gtk_save_later::start();  // from here on a write waits while another window holds the folder
#endif

#if defined(__linux__)
    if (!horeyeus::app_window::start(argc, argv, initial_url)) return 2;  // "--app=<address>": a website in a window of its own
#elif defined(_WIN32) || defined(__APPLE__)
    if (const auto app = horeyeus::app_window::argument(argc, argv, initial_url); app.given) {  // the same, for a Start menu shortcut or a Mac app
        if (!app.valid) {
            start_failed("PEROW: --app= needs an address that starts with https:// or http://");
            return 2;
        }
        horeyeus::app_window::state().address = app.url;
        initial_url = app.url;
    }
#endif

    horeyeus::PrivacyManager privacy;
    if (!privacy.init_directories()) {
        start_failed("Error: cannot initialize private session directories.");
        return 1;
    }
    g_privacy = &privacy;
    std::atexit(cleanup_on_exit);
#ifdef SIGHUP
    std::signal(SIGHUP, signal_handler);
#endif
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    horeyeus::BookmarkManager bookmarks;
    bookmarks.init();

#if defined(__linux__)
    // On an X11 session GTK would still pick up a stray wayland-0 socket (e.g. a headless
    // compositor) and open its window where nobody can see it.
    if (std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY"))
        horeyeus::platform::set_env_no_overwrite("GDK_BACKEND", "x11");
    gtk_init(&argc, &argv);
    horeyeus::a11y_guard::install();  // a failed accessibility bridge must not crash the first page
#endif

    {
        horeyeus::BrowserApp app(privacy, bookmarks, config);
        app.init_ui(initial_url);
        app.run();
    }  // the web contexts are released here; WebKit's network process may write once more as it ends

    privacy.shutdown_and_delete_cache();
    final_session_sweep(privacy.session_dir());
    g_privacy = nullptr;
    return 0;
}
