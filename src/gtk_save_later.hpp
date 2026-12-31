#pragma once
// The one GLib timer that runs what save_later.hpp keeps: every 250 ms while something waits, off otherwise.

#include "gtk_webkit_abi.hpp"
#include "save_later.hpp"

namespace horeyeus::gtk_save_later {

inline guint timer = 0;

inline void start() {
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
