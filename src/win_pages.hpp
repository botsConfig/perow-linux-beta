// Windows port: start page cards, feeds, profiles, website apps, user scripts, history, downloads and the list of open
// tabs. This header holds the includes and the pure helpers (no Win32, so the tests run them everywhere); the member
// functions live in win_pages.inc, which browser_ui_windows.cpp includes inside BrowserApp::Impl.
#pragma once

#include <string>

#include "bookmarks_bulk.hpp"
#include "builtin_pages.hpp"
#include "content_scripts.hpp"
#include "feed_fetch.hpp"
#include "gtk_user_scripts.hpp"  // the parts of it that both systems share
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

// One user script as WebView2 gets it: only in the top frame of a website it is for, and when the page is read unless
// it asks for the start. guard_js() brings the closing bracket of its "if(" with it.
inline std::string injected_script(const gtk_user_scripts::Ready& r) {
    return std::string("(function(){\nif(window!==window.top||(location.protocol!=='http:'&&location.protocol!=='https:'))return;\n") +
           "if(!" + user_scripts::detail::guard_js(r.allow, r.block) + "return;\nvar run=function(){\n" + r.source + "\n};\n" +
           (r.at_start ? "run();" : "if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',run,{once:true});else run();") +
           "\n})();";
}

}  // namespace horeyeus::winpages
