// Windows port: start page cards, feeds, profiles, website apps, user scripts, history, downloads and the list of open
// tabs. This header holds the includes and the pure helpers (no Win32, so the tests run them everywhere); the member
// functions live in win_pages.inc, which browser_ui_windows.cpp includes inside BrowserApp::Impl.
#pragma once

#include <string>

#include "bookmarks_bulk.hpp"
#include "builtin_pages.hpp"
#include "content_scripts.hpp"
#include "feed_fetch.hpp"
#include "history_select.hpp"
#include "app_window.hpp"  // the parts of it that both systems share
#include "home_day_api.hpp"
#include "profiles_gtk.hpp"  // the parts of it that both systems share
#include "tabs_page.hpp"
#include "win_shortcuts.hpp"

namespace horeyeus::winpages {

// ==================== ANSWERS TO BUILT-IN PAGES ====================
// A built-in page is loaded from a string, so its document says "about:". An answer that holds something of the user
// runs only there: never in a website that has taken the page's place in the meantime.
inline std::string only_builtin(const std::string& code) { return "if(location.protocol==='about:'){" + code + "}"; }

}  // namespace horeyeus::winpages
