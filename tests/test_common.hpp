#pragma once
// What every translation unit of the test suite shares: the headers the test files were written against, the CHECK macro,
// the count of passed checks and the per-process scratch paths. The count and the list of paths are one per program, so
// they are inline, never static.
#include "../src/ai_bridge.hpp"
#include "../src/ai_agent.hpp"
#include "../src/ai_core.hpp"
#include "../src/ai_secrets.hpp"
#include "../src/ai_service.hpp"
#include "../src/bookmarks.hpp"
#include "../src/builtin_extra_pages.hpp"
#include "../src/builtin_pages.hpp"
#include "../src/community_pages.hpp"
#include "../src/config.hpp"
#include "../src/debug_log.hpp"
#include "../src/extensions_manager.hpp"
#include "../src/js_payloads.hpp"
#include "../src/navigation.hpp"
#include "../src/go_udp_core.hpp"
#include "../src/history_suggest.hpp"
#include "../src/passkeys.hpp"
#if defined(__linux__)
#include "../src/passkeys_openssl.hpp"
#endif
#include "../src/privacy_manager.hpp"
#include "../src/reading_list.hpp"
#include "../src/reskin_runtime.hpp"
#include "../src/ui_i18n.hpp"
#include "../src/corner_style.hpp"
#include "../src/chrome_layout.hpp"
#include "../src/page_finish.hpp"
#include "../src/gtk_icons.hpp"
#include "../src/page_actions.hpp"
#include "../src/page_messages.hpp"
#include "../src/favicon_cache.hpp"
#include "../src/port_common.hpp"
#include "../src/community_pages.hpp"
#include "../src/command_palette.hpp"
#include "../src/keybinds.hpp"
#include "../src/ai_panel.hpp"
#include "../src/site_modes.hpp"
#include "../src/tab_drag.hpp"
#include "../src/tab_colors.hpp"
#include "../src/updater.hpp"
#include "../src/vault.hpp"
#include "../src/data_import.hpp"
#include "../src/web_suggest.hpp"
#include "../src/tools_pages.hpp"
#include "../src/content_scripts.hpp"
#include "../src/notes_page.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>
// Headers the test files use and used to get from a file included before them.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <memory>
#include <thread>

#if !defined(_WIN32)
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

// ==================== TEST HELPERS ====================
namespace fs = std::filesystem;

inline int g_passed = 0;
inline fs::path g_tmp_root;                // the run's own scratch folder, made by main()
inline std::string g_saved_horeyeus_dev;   // HOREYEUS_DEV as main() found it

// The test functions of all units by name. main() runs them in its own order (test_suite.cpp).
inline std::map<std::string, int (*)()>& test_files() {
    static std::map<std::string, int (*)()> files;
    return files;
}
#define TEST_FILE(run) static const bool test_file_##run = test_files().emplace(#run, &run).second;

// PEROW_TESTS_ALL=1: a failed check is counted and the run goes on, so one run on a far-away system names every failure.
inline int g_failed = 0;
inline bool test_keep_going() {
    static const bool on = std::getenv("PEROW_TESTS_ALL") != nullptr;
    return on;
}

#define CHECK(cond, msg)                                                                       \
    do {                                                                                       \
        if (!(cond)) {                                                                         \
            std::cerr << "[FAIL] " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n";     \
            ++g_failed;                                                                        \
            if (!test_keep_going()) return 1;                                                  \
            break;                                                                             \
        }                                                                                      \
        ++g_passed;                                                                            \
    } while (0)

// A page script run by node, where there is one. cmd.exe (Windows) calls /dev/null "nul" and knows no single quotes.
inline bool test_has_node() {
#if defined(_WIN32)
    return std::system("node --version >nul 2>&1") == 0;
#else
    return std::system("node --version >/dev/null 2>&1") == 0;
#endif
}
inline int test_run(std::string command) {  // `command` quotes its paths with ' as sh does
#if defined(_WIN32)
    std::replace(command.begin(), command.end(), '\'', '"');
#endif
    return std::system(command.c_str());
}

// Per-process scratch paths. Several test processes may run on one machine at once (CI shards, two coders), so a test
// never uses a fixed name under temp_root_dir(): test_tmp_path("name") gives "<name>-<pid>-<random>" (the extension, if
// any, stays last) and every path handed out is removed again when the process exits.
inline std::vector<fs::path>& test_tmp_registry() {
    static std::vector<fs::path> v;
    return v;
}
inline void test_tmp_cleanup() {
    std::error_code ec;
    for (const fs::path& p : test_tmp_registry()) fs::remove_all(p, ec);
}
inline fs::path test_tmp_path(const std::string& name) {
    static const std::string tag = [] {
        std::random_device rd;
        std::ostringstream o;
        o << horeyeus::platform::current_pid() << "-" << std::hex << rd() << rd();
        test_tmp_registry();  // construct the list first, so it is destroyed after the exit sweep has used it
        std::atexit(test_tmp_cleanup);
        return o.str();
    }();
    const fs::path n(name);
    const fs::path p = horeyeus::platform::temp_root_dir() / (n.stem().string() + "-" + tag + n.extension().string());
    test_tmp_registry().push_back(p);
    return p;
}
