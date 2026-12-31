#pragma once
// The one GLib timer that runs what save_later.hpp keeps: every 250 ms while something waits, off otherwise. And the
// message for a write that failed.

#include "app_alive.hpp"
#include "gtk_webkit_abi.hpp"
#include "save_later.hpp"

#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace horeyeus::gtk_save_later {

inline guint timer = 0;

struct Told {
    std::shared_ptr<std::atomic<bool>> alive;  // of the window that shows it
    std::function<void(const std::string&)> toast;
    std::string text;
};

// The toast is shown from the main loop, never from inside the save that failed: that one may hold a folder lock, and
// showing a message must not lead back into it. Without a window nothing is shown.
inline void post(const std::function<void(const std::string&)>& toast, const std::string& text) {
    if (text.empty() || !app_alive_flag()) return;
    g_idle_add(+[](gpointer d) -> gboolean {
        const std::unique_ptr<Told> told(static_cast<Told*>(d));
        if (told->alive->load()) told->toast(told->text);
        return 0;
    }, new Told{app_alive_flag(), toast, text});
}

inline void tell_with(std::function<void(const std::string&)> toast) {
    save_later::queue().said = [toast](const std::string& text) { post(toast, text); };
    save_later::queue().failed = [toast = std::move(toast)](const std::string& store) {
        post(toast, save_later::failure_text(store));
    };
}

// `toast` is given by the window, once it is there.
inline void start(std::function<void(const std::string&)> toast = {}) {
    if (toast) tell_with(std::move(toast));
    save_later::start([]() {
        if (timer) return;
        timer = g_timeout_add(250, +[](gpointer) -> gboolean {
            if (!save_later::run()) return 1;
            timer = 0;
            return 0;
        }, nullptr);
    });
}

}  // namespace horeyeus::gtk_save_later
