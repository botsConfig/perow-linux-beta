#pragma once
// Browser profiles (by roman a. s. arco): the window side. The title suffix, the profile's name in the thin row,
// a new window of another profile and what the buttons of perow://profiles do.

#include "profiles_api.hpp"

#include <string>
#include <vector>

#if defined(__linux__)
#include "gtk_webkit_abi.hpp"
#include "legacy_names.hpp"
#include "start_url.hpp"
#include "ui_i18n.hpp"

#include <dlfcn.h>
#include <unistd.h>
#elif defined(_WIN32)
#include "start_url.hpp"

#include <windows.h>
#elif defined(__APPLE__)
#include "platform.hpp"
#include "start_url.hpp"

#include <filesystem>
#endif

namespace horeyeus::profiles_gtk {

// ==================== TEXTS AND ARGUMENTS ====================
// Main looks as before: no suffix, no name in the row, the plain menu entry.
inline bool is_main(const std::string& id) { return id.empty() || id == "main"; }

inline std::string titled(const std::string& title, const std::string& id, const std::string& name) {
    if (is_main(id) || name.empty()) return title;
    return title + " (" + name + ")";
}

inline std::string menu_label_for(const std::string& id, const std::string& name) {
    if (is_main(id) || name.empty()) return "Profiles";
    return "Profiles (" + name + ")";
}

// The command line of a new window of a profile, and the address it is handed (start_url.hpp: never on the command
// line). A profile that is not open starts as its own settings say (reopened tabs, start pages, first start); one that
// is open already gets a window with the start page, so no tab comes twice.
inline std::vector<std::string> child_args(const std::string& exe, const std::string& id) { return {exe, "--profile=" + id}; }
inline std::string child_url(bool in_use) { return in_use ? "perow://home/" : ""; }

#if defined(__linux__)
// ==================== THIS WINDOW ====================
inline GtkWidget*& row_label() {
    static GtkWidget* label = nullptr;
    return label;
}

// The name itself is the user's text and is never translated; "Profile: <name>" is.
inline void name_row_label(const std::string& name) {
    GtkWidget* label = row_label();
    if (!label) return;
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(label), name.c_str());
    const std::string about = ui_i18n::say("Profile: " + name);
    gtk_widget_set_tooltip_text(label, about.c_str());
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto set_name = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (accessible && set_name)
        if (gpointer a = accessible(label)) set_name(a, about.c_str());
}

// At the right end of the thin row above the tabs: the window has no title bar, so the title alone does not show it.
inline void add_row_label(GtkWidget* row) {
    if (is_main(profiles::active_id())) return;
    GtkWidget* label = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "menu-key");
    gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(label), 3);  // cut at the end
    gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(label), 40);
    gtk_box_pack_end(reinterpret_cast<GtkBox*>(row), label, 0, 0, 0);
    row_label() = label;
    name_row_label(profiles::active_name());
}

// What the window is titled. The name is read each time, so a rename shows in the title and in the row.
inline std::string window_title(std::string title) {
    const std::string id = profiles::active_id();
    if (is_main(id)) return title;
    const std::string name = profiles::active_name();
    name_row_label(name);
    return titled(title, id, name);
}

inline std::string menu_label() {
    const std::string id = profiles::active_id();
    return menu_label_for(id, is_main(id) ? std::string() : profiles::active_name());
}

// ==================== ANOTHER PROFILE'S WINDOW ====================
// Detached like spawn_browser_window.
inline bool open_window(const std::string& id, bool in_use) {
    char buf[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return false;
    const std::string exe = live_program(std::string(buf, static_cast<size_t>(n))).string();  // an update may have replaced it
    return start_url::spawn_detached(exe, child_args(exe, id), child_url(in_use));
}
#elif defined(_WIN32)
// ==================== ANOTHER PROFILE'S WINDOW (Windows) ====================
// The same program with the profile on its command line; the address goes through the environment (start_url.hpp).
inline bool open_window(const std::string& id, bool in_use) {
    wchar_t exe[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH || !profiles::valid_id(id)) return false;
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --profile=" + std::wstring(id.begin(), id.end());  // an id is ASCII
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    start_url::set_env(child_url(in_use));
    const BOOL ok = CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    start_url::set_env("");
    if (!ok) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
#elif defined(__APPLE__)
// ==================== ANOTHER PROFILE'S WINDOW (macOS) ====================
// A new process of the same program, detached; the address goes through the environment (start_url.hpp).
inline bool open_window(const std::string& id, bool in_use) {
    if (!profiles::valid_id(id)) return false;
    const std::string exe = (std::filesystem::path(platform::executable_dir()) / "perow").string();
    return start_url::spawn_detached(exe, child_args(exe, id), child_url(in_use));
}
#endif

#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
// ==================== THE PAGE'S BUTTONS ====================
// verb: "profile-create:", "profile-rename:", "profile-delete:" or "profile-open:". id and name come from the page: the calls of
// profiles.hpp check them, and only an id that is in the list ever reaches a command line. Returns the toast ("" =
// none). The page loads itself again after each of its messages, so nothing is reloaded from here.
inline std::string handle(const std::string& verb, const std::string& id, const std::string& name) {
    const std::string root = profiles::base_root();
    profiles::Profile found;
    auto find = [&](const std::string& wanted) {
        for (const profiles::Profile& p : profiles::list(root))
            if (p.id == wanted) { found = p; return true; }
        return false;
    };
    if (verb == "profile-create:") {
        std::string made;
        const std::string error = profiles::create(root, name, made);
        if (!error.empty()) return error;
        return "Profile " + (find(made) ? found.name : name) + " created.";
    }
    if (verb == "profile-rename:") return profiles::rename(root, id, name);
    if (verb == "profile-delete:") {
        const std::string was = find(id) ? found.name : id;
        const std::string error = profiles::remove(root, id);
        return error.empty() ? "Profile " + was + " deleted." : error;
    }
    if (verb == "profile-open:" && find(id) && !open_window(found.id, found.in_use)) return "Could not open a new window.";
    return {};
}
#endif

}  // namespace horeyeus::profiles_gtk
