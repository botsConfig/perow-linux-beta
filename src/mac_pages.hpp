#pragma once
// macOS port of the start page's day cards, feeds, "All open tabs", bulk bookmarks, user scripts, profiles and website
// apps (by roman a. s. arco). What these do is the shared code of the other ports; the bodies here are the macOS side:
// mac_pages.inc, included by browser_ui_macos.mm after its part 3. Objective-C++ only.

#include "app_window.hpp"
#include "bookmarks_bulk.hpp"
#include "builtin_answers.hpp"
#include "feed_fetch.hpp"
#include "gtk_user_scripts.hpp"
#include "home_day.hpp"
#include "kept_cookies.hpp"
#include "mac_app_bundle.hpp"
#include "profiles_gtk.hpp"
#include "tabs_page.hpp"

#include <functional>
#include <string>

@class HoreyeusBaseMacController;
@class HoreyeusBaseSchemeHandler;

namespace horeyeus::mp {

// ---- start and page traffic ----
void start(HoreyeusBaseMacController* c);                 // in init_ui, before the first tabs
void stop();                                              // the program ends: running feed loads end with it
NSArray<NSString*>* window_args(NSString* url);           // for another window of this profile
void window_setup(NSWindow* window);                      // a profile's title; an app window's own size and place
// A message of a built-in page that this part handles. The caller has checked main frame, origin and token.
bool message(HoreyeusBaseMacController* c, WKWebView* wv, const std::string& msg, const std::string& source);
bool serve(HoreyeusBaseSchemeHandler* h, WKWebView* wv, id<WKURLSchemeTask> task, const std::string& host);
void on_finish(HoreyeusBaseMacController* c, WKWebView* wv);
bool run_action(HoreyeusBaseMacController* c, const std::string& action);
// fresh: the list is being opened, so the scripts are read again.
void palette_rows(HoreyeusBaseMacController* c, bool fresh, const std::function<void(const std::string&, const std::string&)>& add);

// ---- user scripts ----
void add_user_scripts(WKUserContentController* ucc, const UserConfig& config, bool isolated, bool tor_tab);
void before_load(HoreyeusBaseMacController* c);           // before a page loads: another window may have changed them

// ---- menu ----
NSString* menu_text(const char* text);                    // in the language of the window
NSString* profiles_menu_text();
bool can_make_app(HoreyeusBaseMacController* c);

// ---- a website in a window of its own ("--app=") ----
bool app();
bool app_open(HoreyeusBaseMacController* c);              // instead of the start tabs; false in a normal window
bool app_close_popup(HoreyeusBaseMacController* c);       // the close button closes a pop-up first
bool app_takes_tab(HoreyeusBaseMacController* c, const std::string& url, bool wants_private);  // true: a normal window
bool app_last_tab(HoreyeusBaseMacController* c, NSInteger index);  // true: the app's page closed, so did the window
bool app_link_leaves(HoreyeusBaseMacController* c, WKWebView* wv, WKNavigationAction* action);
void app_refresh(HoreyeusBaseMacController* c);

}  // namespace horeyeus::mp
