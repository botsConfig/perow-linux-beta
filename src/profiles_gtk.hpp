#pragma once
// Browser profiles (by roman a. s. arco): the window side. The title suffix, the profile's name in the thin row,
// a new window of another profile and what the buttons of perow://profiles do.

#include "profiles_api.hpp"

#include <string>
#include <vector>

#if defined(__linux__)
#include "gtk_webkit_abi.hpp"
#include "legacy_names.hpp"
#include "ui_i18n.hpp"

#include <dlfcn.h>
#include <sys/wait.h>
#include <unistd.h>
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

// The command line of a new window of a profile. A profile that is not open starts as its own settings say (reopened
// tabs, start pages, first start); one that is open already gets a window with the start page, so no tab comes twice.
inline std::vector<std::string> child_args(const std::string& exe, const std::string& id, bool in_use) {
    std::vector<std::string> args{exe, "--profile=" + id};
    if (in_use) args.emplace_back("perow://home/");
    return args;
}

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
// Detached like spawn_browser_window (double fork). Only async-signal-safe calls run between the forks.
inline bool open_window(const std::string& id, bool in_use) {
    char buf[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return false;
    const std::string exe = live_program(std::string(buf, static_cast<size_t>(n))).string();  // an update may have replaced it
    if (::access(exe.c_str(), X_OK) != 0) return false;
    std::vector<std::string> args = child_args(exe, id, in_use);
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
}

// ==================== THE PAGE'S BUTTONS ====================
struct Reply {
    std::string toast;    // "" = none
    bool reload = false;  // the page shows the list again
};

// verb: profile-create, profile-rename, profile-delete or profile-open. id and name come from the page: the calls of
// profiles.hpp check them, and only an id that is in the list ever reaches a command line.
inline Reply handle(const std::string& verb, const std::string& id, const std::string& name) {
    const std::string root = profiles::base_root();
    profiles::Profile found;
    auto find = [&](const std::string& wanted) {
        for (const profiles::Profile& p : profiles::list(root))
            if (p.id == wanted) { found = p; return true; }
        return false;
    };
    if (verb == "profile-create") {
        std::string made;
        const std::string error = profiles::create(root, name, made);
        if (!error.empty()) return {error, false};
        return {"Profile " + (find(made) ? found.name : name) + " created.", true};
    }
    if (verb == "profile-rename") {
        const std::string error = profiles::rename(root, id, name);
        return {error, error.empty()};
    }
    if (verb == "profile-delete") {
        const std::string was = find(id) ? found.name : id;
        const std::string error = profiles::remove(root, id);
        // Reloaded after a refusal too: the row then says why (opened in another window meanwhile).
        return {error.empty() ? "Profile " + was + " deleted." : error, true};
    }
    if (verb == "profile-open") {
        if (!find(id)) return {std::string(), true};  // deleted in another window
        if (!open_window(found.id, found.in_use)) return {"Could not open a new window.", false};
    }
    return {};
}
#endif

}  // namespace horeyeus::profiles_gtk
