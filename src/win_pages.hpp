// Windows port: start page cards, feeds, profiles, website apps, user scripts, history, downloads and the list of open
// tabs. This header holds the includes; the member functions live in win_pages.inc, which browser_ui_windows.cpp
// includes inside BrowserApp::Impl, and the pure helpers in builtin_answers.hpp.
#pragma once

#include <string>

#include "bookmarks_bulk.hpp"
#include "builtin_answers.hpp"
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
