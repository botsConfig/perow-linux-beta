#pragma once
// The system's low-memory warning (GMemoryMonitor) and the memory caches, on Linux. Included by browser_ui.cpp only.

#include "gtk_webkit_abi.hpp"
#include "memory_order.hpp"

#include <cstddef>
#include <cstdlib>
#include <dlfcn.h>
#include <functional>
#include <vector>

namespace horeyeus::gtk_low_memory {

using Warn = std::function<void(int level)>;

// Calls `warn` at every warning for as long as the program runs; without the monitor nothing happens. The caller guards
// what `warn` touches.
inline void watch(Warn warn) {
    static Warn handler;
    handler = std::move(warn);
    static const auto dup = reinterpret_cast<gpointer (*)()>(dlsym(RTLD_DEFAULT, "g_memory_monitor_dup_default"));
    static gpointer monitor = nullptr;  // one for the whole run
    if (!monitor && dup && (monitor = dup()))
        g_signal_connect_data(monitor, "low-memory-warning",
                              reinterpret_cast<GCallback>(+[](gpointer, int level, gpointer) { if (handler) handler(level); }),
                              nullptr, nullptr, 0);
    unsigned seconds = 0;
    static int test_level = 0;
    const char* test = std::getenv("PEROW_TEST_LOW_MEMORY");  // test help: one warning of this level after that time
    if (test && memory_order::parse_test(test, seconds, test_level))
        g_timeout_add_seconds(seconds, +[](gpointer) -> gboolean { if (handler) handler(test_level); return 0; }, nullptr);
}

// Memory this process has freed goes back to the system (about a fifth of its own memory after the start).
inline void trim() {
    static const auto give_back = reinterpret_cast<int (*)(size_t)>(dlsym(RTLD_DEFAULT, "malloc_trim"));
    if (give_back) give_back(0);
}

// Only what lives in memory: nothing on disk, no cookies and no sessions.
inline void drop_caches(const std::vector<WebKitWebsiteDataManager*>& managers) {
    for (WebKitWebsiteDataManager* m : managers)
        if (m) webkit_website_data_manager_clear(m, WEBKIT_WEBSITE_DATA_MEMORY_CACHE, 0, nullptr, nullptr, nullptr);
    trim();
}

}  // namespace horeyeus::gtk_low_memory
