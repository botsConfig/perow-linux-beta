#pragma once
// Process, file and dialog helpers of the Linux port. Included by browser_ui.cpp only.

#include "gtk_webkit_abi.hpp"
#include "legacy_names.hpp"
#include "profiles.hpp"
#include "ui_i18n.hpp"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace horeyeus {

// ==================== WINDOW SPAWN AND ALIVE FLAG ====================
// Starts another window of this browser: the same binary with `url`, detached (double fork, so nothing is
// left to reap and the new window outlives this one). Only async-signal-safe calls run between the forks.
inline bool spawn_browser_window(const std::string& url) {
#if defined(_WIN32)
    (void)url;
    return false;
#else
    char buf[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return false;
    std::string exe = live_program(std::string(buf, static_cast<size_t>(n))).string();  // an update may have replaced it
    if (::access(exe.c_str(), X_OK) != 0) return false;
    std::string arg = (url.empty() || url[0] == '-') ? std::string("perow://home/") : url;
    std::vector<std::string> args = profiles::window_args(exe, arg);  // names the profile of this window
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    const pid_t child = ::fork();
    if (child < 0) return false;
    if (child == 0) {
        ::setsid();
        const pid_t grand = ::fork();
        if (grand != 0) ::_exit(grand < 0 ? 1 : 0);
        ::execv(exe.c_str(), argv.data());
        ::_exit(127);
    }
    int status = 0;
    if (::waitpid(child, &status, 0) < 0) return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

// Runs xdg-open on a path or address, detached (same double fork as the AI folder button).
static void open_path_detached(const std::string& path) {
#if !defined(_WIN32)
    const pid_t child = ::fork();
    if (child == 0) {
        ::setsid();
        if (::fork() != 0) ::_exit(0);
        char* argv[] = {const_cast<char*>("xdg-open"), const_cast<char*>(path.c_str()), nullptr};
        ::execvp("xdg-open", argv);
        ::_exit(127);
    } else if (child > 0) {
        int st = 0;
        ::waitpid(child, &st, 0);
    }
#else
    (void)path;
#endif
}

// A save or open dialog; "" when cancelled. `html_filter` limits the open dialog to .html/.htm files.
inline std::string choose_file_path(GtkWidget* window, const char* title, bool save, const std::string& suggested, bool html_filter) {
    GtkFileChooserNative* dlg = gtk_file_chooser_native_new(horeyeus::ui_i18n::say(title).c_str(), reinterpret_cast<GtkWindow*>(window), save ? 1 : 0, horeyeus::ui_i18n::say(save ? "_Save" : "_Open").c_str(), horeyeus::ui_i18n::say("_Cancel").c_str());
    auto* chooser = reinterpret_cast<GtkFileChooser*>(dlg);
    if (save) {
        gtk_file_chooser_set_do_overwrite_confirmation(chooser, 1);
        gtk_file_chooser_set_current_name(chooser, suggested.c_str());
    } else if (html_filter) {
        GtkFileFilter* filter = gtk_file_filter_new();
        gtk_file_filter_set_name(filter, horeyeus::ui_i18n::say("Bookmark files (*.html)").c_str());
        gtk_file_filter_add_pattern(filter, "*.[hH][tT][mM][lL]");
        gtk_file_filter_add_pattern(filter, "*.[hH][tT][mM]");
        gtk_file_chooser_add_filter(chooser, filter);
    }
    std::string picked;
    if (gtk_native_dialog_run(reinterpret_cast<GtkNativeDialog*>(dlg)) == -3 /* GTK_RESPONSE_ACCEPT */) {
        if (gchar* n = gtk_file_chooser_get_filename(chooser)) { picked = n; g_free(n); }
    }
    g_object_unref(dlg);
    return picked;
}

// Runs a program with a fixed argument list (no shell) and returns its standard output, at most `cap` bytes; false when it
// could not start, did not finish in `timeout_ms` or failed.
inline bool run_capture(const std::vector<std::string>& args, std::string& out, int timeout_ms, size_t cap = 4096) {
    out.clear();
    if (args.empty()) return false;
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) return false;
    const pid_t pid = ::fork();
    if (pid < 0) { ::close(fds[0]); ::close(fds[1]); return false; }
    if (pid == 0) {
        const int devnull = ::open("/dev/null", O_RDWR);
        if (devnull >= 0) { ::dup2(devnull, 0); ::dup2(devnull, 2); }
        ::dup2(fds[1], 1);
        std::vector<char*> argv;
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        ::execvp(argv[0], argv.data());
        ::_exit(127);
    }
    ::close(fds[1]);
    const gint64 deadline = g_get_monotonic_time() + static_cast<gint64>(timeout_ms) * 1000;
    ::fcntl(fds[0], F_SETFL, ::fcntl(fds[0], F_GETFL) | O_NONBLOCK);
    int status = 0;
    bool done = false;
    char buf[512];
    while (g_get_monotonic_time() < deadline) {
        const ssize_t n = ::read(fds[0], buf, sizeof(buf));
        if (n > 0 && out.size() < cap) out.append(buf, static_cast<size_t>(n));
        if (::waitpid(pid, &status, WNOHANG) == pid) { done = true; break; }
        if (n <= 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (!done) { ::kill(pid, SIGKILL); ::waitpid(pid, &status, 0); }
    else for (ssize_t n; (n = ::read(fds[0], buf, sizeof(buf))) > 0 && out.size() < cap;) out.append(buf, static_cast<size_t>(n));
    ::close(fds[0]);
    return done && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

// The desktop file of this installation ("" when none is installed): the system launcher entry, or a user entry whose
// Exec line starts with this very program.
inline std::string installed_desktop_id() {
    char buf[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    const std::string self = n > 0 ? live_program(std::string(buf, static_cast<size_t>(n))).string() : std::string();
    std::vector<std::string> dirs = {"/usr/local/share/applications", "/usr/share/applications"};
    if (const char* home = std::getenv("HOME"); home && *home) dirs.insert(dirs.begin(), std::string(home) + "/.local/share/applications");
    for (const char* id : {"perow-experimental.desktop", "perow.desktop", "horeyeus-base.desktop"}) {
        for (const auto& d : dirs) {
            std::ifstream in(d + "/" + id);
            if (!in) continue;
            std::string line, exec;
            for (int i = 0; i < 80 && std::getline(in, line); ++i)
                if (line.rfind("Exec=", 0) == 0) { exec = line.substr(5); break; }
            const std::string first = exec.substr(0, exec.find(' '));
            const std::string name = id;
            if (name == "perow.desktop" ? first == "perow-launcher"
                : name == "horeyeus-base.desktop" ? first == "horeyeus-launcher" : (!self.empty() && first == self)) return id;
        }
    }
    return "";
}

// Removes an offline reading copy, only when it is a regular .mhtml file directly inside the offline folder.
static void delete_offline_copy(const std::string& dir, const std::string& path) {
    if (path.empty() || dir.empty()) return;
    std::error_code ec;
    const fs::path p = fs::path(path).lexically_normal();
    if (p.parent_path() != fs::path(dir).lexically_normal() || p.extension() != ".mhtml") return;
    if (fs::is_regular_file(fs::symlink_status(p, ec)) && !ec) fs::remove(p, ec);
}

}  // namespace horeyeus
