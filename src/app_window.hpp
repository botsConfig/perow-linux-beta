#pragma once
// A website in a window of its own (by roman a. s. arco): the start argument "--app=<address>", which links stay in the
// window, the address line and the window's own size.
//
// An app window has no address bar. As soon as the page is not the app's website, PEROW draws a line above the page that
// names the page really shown. The rules of that line:
//  * it is a bar of the browser, never part of the page, and nothing hides it: not full screen, not a setting;
//  * it follows the address the view committed to (popup_address.hpp), never one that was only asked for;
//  * the end of the host is never cut away.
// The first half of this file is plain logic and unit-tested; the second half is the GTK side of the Linux port.

#include "config.hpp"
#include "page_facts.hpp"
#include "popup_address.hpp"
#include "site_apps_api.hpp"
#include "start_url.hpp"
#include "text_util.hpp"

#include <functional>
#include <map>
#include <string>

namespace horeyeus::app_window {

// ==================== ADDRESSES ====================
struct Web {
    bool ok = false;        // an http or https address with a host
    std::string scheme;     // "http" or "https"
    std::string authority;  // "host" or "host:port" as the engine wrote it, without user name and password
    std::string host;       // small letters
    std::string port;       // "" = the usual port of the scheme
};

inline Web web(const std::string& url) {
    Web w;
    size_t from = 0;
    if (page_facts::detail::starts(url, "https://")) { w.scheme = "https"; from = 8; }
    else if (page_facts::detail::starts(url, "http://")) { w.scheme = "http"; from = 7; }
    else return w;
    const size_t end = url.find_first_of("/?#\\", from);
    std::string auth = url.substr(from, end == std::string::npos ? std::string::npos : end - from);
    const size_t at = auth.rfind('@');
    if (at != std::string::npos) auth.erase(0, at + 1);
    if (auth.empty()) return w;
    w.authority = auth;
    size_t colon = std::string::npos;
    if (auth[0] == '[') {
        const size_t close = auth.find(']');
        if (close != std::string::npos) colon = auth.find(':', close);
    } else {
        colon = auth.find(':');
    }
    w.host = auth.substr(0, colon);
    for (char& c : w.host) c = page_facts::detail::lower(c);
    if (colon != std::string::npos) w.port = auth.substr(colon + 1);
    if (w.port == (w.scheme == "https" ? "443" : "80")) w.port.clear();
    w.ok = !w.host.empty();
    return w;
}

inline std::string bare_host(const std::string& host) { return host.rfind("www.", 0) == 0 ? host.substr(4) : host; }
inline bool local_host(const std::string& host) { return host == "127.0.0.1" || host == "[::1]" || host == "localhost"; }

// The app's website: the same host (with or without "www.") and the same port. http and https both count.
inline bool own_site(const std::string& app_url, const std::string& url) {
    const Web a = web(app_url), u = web(url);
    return a.ok && u.ok && bare_host(a.host) == bare_host(u.host) && a.port == u.port;
}

// A link that stays in the window: the app's website, or a subdomain of it (which the address line still calls another one).
inline bool in_window(const std::string& app_url, const std::string& url) {
    const Web a = web(app_url), u = web(url);
    if (!a.ok || !u.ok || a.port != u.port) return false;
    const std::string mine = bare_host(a.host), theirs = bare_host(u.host);
    if (theirs == mine) return true;
    return theirs.size() > mine.size() + 1 && theirs.compare(theirs.size() - mine.size() - 1, std::string::npos, "." + mine) == 0;
}

// An address "--app=" takes: http or https with a host, no control characters.
inline bool valid_address(const std::string& url) {
    if (url.size() > 2048) return false;
    for (const char c : url)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) return false;
    const Web w = web(url);
    return w.ok && w.host.find(' ') == std::string::npos;
}

// Text of a page on a line of the browser: no control characters and nothing that turns the reading direction around.
inline std::string printable(const std::string& s) {
    std::string out = s;
    for (char& c : out)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) c = ' ';
    return without_turning(out);
}

// ==================== ONE WINDOW FOR EACH CLICK ====================
constexpr long long kAgainMs = 5000;  // longer than the engine lets a click stand for one
struct Opened {
    unsigned long input = 0;       // the click or key press that was used
    long long at_ms = -kAgainMs;  // and when
};

// May a page open a window now? Only when the engine says a user's act is behind it (`gesture`), and one for each act:
// `input` counts clicks, touches and key presses on the page. Without a new one (a screen reader activates without any)
// the next window comes `kAgainMs` later at the earliest.
inline bool page_may_open(Opened& last, bool gesture, unsigned long input, long long now_ms) {
    if (!gesture || (input == last.input && now_ms - last.at_ms < kAgainMs)) return false;
    last = Opened{input, now_ms};
    return true;
}

// ==================== THIS PROCESS ====================
struct State {
    std::string address;               // of "--app="; "" = a normal window
    long long last_opened_ms = -1000;  // the last normal window opened from here
    unsigned long input = 0;           // clicks, touches and key presses on the page
    Opened opened;
};
inline State& state() {
    static State s;
    return s;
}
inline bool active() { return !state().address.empty(); }

struct Argument {
    bool given = false, valid = false;
    std::string url;
};
// "--app=<address>" (the entry in the program menu), or "--app" alone: then the address is `opened`, which another
// window handed over in the environment (start_url.hpp). "--app" alone without one is a normal window.
inline Argument argument(int argc, const char* const* argv, const std::string& opened = "") {
    Argument a;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i] ? argv[i] : "";
        if (arg.rfind("--app=", 0) == 0) a.url = arg.substr(6);
        else if (arg == "--app" && !opened.empty()) a.url = opened;
        else continue;
        a.given = true;
        a.valid = valid_address(a.url);
    }
    return a;
}

// ==================== LINKS ====================
enum class Nav { Link, Form, Redirect, Other };  // Link: a link the user followed

// True when a navigation of the app window belongs into a normal window. Only links do: redirects, sent forms and what
// scripts start stay, so that signing in works; the address line then says where the window is. A link on a page of
// another website stays while it stays on that website (the pages of a sign-in).
inline bool leaves(const std::string& app_url, const std::string& shown, const std::string& target, Nav nav, bool new_window) {
    if (nav != Nav::Link) return false;
    if (target.rfind("perow://", 0) == 0) return target.rfind("perow://act", 0) != 0;
    if (target.rfind("go://", 0) == 0 || target.rfind("goudp://", 0) == 0) return true;
    const Web to = web(target);
    if (!to.ok) return false;
    if (new_window) return true;
    if (in_window(app_url, target)) return false;
    const Web now = web(shown);
    if (now.ok && !own_site(app_url, shown) && now.host == to.host && now.port == to.port) return false;
    return true;
}

// ==================== A LINK ON ITS WAY ====================
// At the navigation WebKitGTK does not tell whether a frame or the page moves. An http(s) link that leaves is noted and
// goes on: the response, or the failure of the load, tells.
struct OnWay {
    std::string url;       // the address that was clicked; "" = none
    bool latest = false;   // no other navigation has been asked for since
    bool started = false;  // the page itself, not a frame, is loading it
};

// False: it goes out at once (a new window, a Ctrl or middle click, an address of PEROW).
inline bool waits(const std::string& target, bool new_window, bool other_tab_click) {
    return !new_window && !other_tab_click && web(target).ok;
}

// Another navigation was asked for, of the page or of a frame.
inline void other_asked(OnWay& n) { n.latest = false; }

// The page (never a frame) starts a load. WebKitGTK still names the page shown then, so the order decides: it is the noted
// link when nothing else was asked for in between. Any other load clears the note.
inline void page_started(OnWay& n) {
    if (n.url.empty()) return;
    if (!n.started && n.latest) n.started = true;
    else n = OnWay{};
}
inline void page_finished(OnWay& n) {
    if (n.started) n = OnWay{};
}

// A response. Returns the address a normal window is to open: the one that was clicked, when the page itself is still on
// its way out. "" = the response stays here (a frame, back in the app's website, or a download).
inline std::string answered(OnWay& n, bool main_frame, bool can_show, const std::string& app_url, const std::string& shown,
                            const std::string& response_url) {
    if (!n.started || !main_frame) return "";
    const std::string clicked = n.url;
    n = OnWay{};
    return can_show && leaves(app_url, shown, response_url, Nav::Link, false) ? clicked : std::string();
}

// The load of the page failed. Returns the address a normal window is to open instead of an error page ("" = none).
inline std::string failed(OnWay& n) {
    if (!n.started) return "";
    const std::string clicked = n.url;
    n = OnWay{};
    return clicked;
}

// ==================== THE ADDRESS LINE ====================
struct Facts {
    bool show = false;
    bool not_secure = false;  // the sign "Not secure" instead of the globe
    std::string host;         // first line; "" = no web address
    std::string words;        // "", "Another website" or "Did not load"
    std::string address;      // second line, after the words
};

// What the line says about the page at `shown` ("" = no page has arrived). `failed`: it is the error page of a failed
// load. A pop-up of an app window always shows its line.
inline Facts facts(const std::string& app_url, const std::string& shown, bool failed, bool popup) {
    Facts f;
    f.show = popup;
    if (shown.empty()) return f;
    f.address = printable(page_facts::cut_text(page_facts::shown_address(shown), 200));
    const Web page = web(shown);
    if (!page.ok) {
        // A page of PEROW is named. No website can show one (perow_access.hpp), so none can borrow the name.
        if (page_facts::detail::starts(shown, "perow://")) f.host = "PEROW";
        f.show = true;
        return f;
    }
    f.host = printable(page.authority);
    const bool own = own_site(app_url, shown);
    f.not_secure = page.scheme == "http" && !(own && local_host(page.host));
    if (failed) f.words = "Did not load";
    else if (!own) f.words = "Another website";
    f.show = popup || !own || (!failed && f.not_secure);
    return f;
}

// The accessible name of the line: the words before the host ("" = the host alone).
inline std::string spoken_lead(const std::string& app_url, const std::string& shown) {
    const Web page = web(shown);
    if (!page.ok) return "";
    const bool own = own_site(app_url, shown);
    const bool insecure = page.scheme == "http" && !(own && local_host(page.host));
    if (!own) return insecure ? "Another website, not secure: " : "Another website: ";
    return insecure ? "Not secure: " : "";
}

// "<page title>, <app name>"; in front of it the host whenever the page is not the app's website.
inline std::string title(const std::string& app_url, const std::string& app_name, const std::string& shown,
                         const std::string& page_title, const std::string& unknown) {
    const std::string page = page_facts::cut_text(printable(page_title), 200);
    std::string lead;
    if (!shown.empty() && !own_site(app_url, shown)) {
        const Web w = web(shown);
        lead = (w.ok ? printable(w.authority) : page_facts::detail::starts(shown, "perow://") ? std::string("PEROW") : unknown) + ": ";
    }
    return lead + (page.empty() ? app_name : page + ", " + app_name);
}

// ==================== ENTRY POINTS ====================
// Where "Make this website an app" leads; "" when it is not offered. `private_tab`: isolated, Tor or a go udp app.
inline std::string add_address(const std::string& url, const std::string& page_title, bool private_tab) {
    if (active() || private_tab || !valid_address(url)) return "";
    std::string out = "perow://apps/?add=" + url_encode(page_facts::shown_address(url));
    std::string name = page_title == "New Tab" ? std::string() : printable(page_title);
    size_t chars = 0;
    for (size_t i = 0; i < name.size(); ++i) {
        if ((static_cast<unsigned char>(name[i]) & 0xC0) == 0x80) continue;
        if (chars++ == 40) { name.resize(i); break; }
    }
    if (!name.empty()) out += "&name=" + url_encode(name);
    return out;
}

// ==================== NO TOR AND NO ISOLATED SWITCH ====================
// A link out of an app window is a normal window, which follows the stored settings, not this window's state. So an app
// window has no such switch, and nothing leaves it into a window that is less private.
constexpr const char* kNoSwitch = "Not available in an app window.";

// A link that is not followed, because the window it would open is less private.
constexpr const char* kLinkStays = "Not opened in a normal window: it would be less private than this app.";

// An address of PEROW that says nothing about the app's website: a page by its name alone (settings: also a section of
// it). Any other query, path or host could carry an address, so it is not one.
inline bool shared_page(const std::string& url) {
    static const char* const kHosts[] = {"home", "history", "downloads", "bookmarks", "settings", "reading", "notes", "extensions",
                                         "market", "forum", "passkeys", "passwords", "account", "profiles", "feeds", "scripts",
                                         "apps", "import", "onboarding", "reskins", "sessions", "shortcuts", "about", "ai",
                                         "site-settings", "cookies", "privacy-report", "recently-closed", "clear-data"};
    if (!page_facts::detail::starts(url, "perow://")) return false;
    const size_t end = url.find_first_of("/?#", 8);
    const std::string host = url.substr(8, end == std::string::npos ? std::string::npos : end - 8);
    bool known = false;
    for (const char* name : kHosts) known = known || host == name;
    if (!known) return false;
    std::string rest = end == std::string::npos ? std::string() : url.substr(end);
    if (!rest.empty() && rest[0] == '/') rest.erase(0, 1);
    if (rest.empty()) return true;
    if (host != "settings" || rest.rfind("?tab=", 0) != 0) return false;
    const auto word = [](const std::string& s) {
        return !s.empty() && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz-") == std::string::npos;
    };
    const size_t mark = rest.find('#');
    return word(rest.substr(5, mark == std::string::npos ? std::string::npos : mark - 5)) &&
           (mark == std::string::npos || word(rest.substr(mark + 1)));
}

// A page that shows what this window's process holds (the source, the facts of a page, a code for its address, the list
// of tabs). Another window is another process and would show it empty.
inline bool only_here(const std::string& url) {
    if (!page_facts::detail::starts(url, "perow://")) return false;
    const size_t end = url.find_first_of("/?#", 8);
    const std::string host = url.substr(8, end == std::string::npos ? std::string::npos : end - 8);
    return host == "source" || host == "page-info" || host == "qr" || host == "tabs";
}

// True: the normal window would be less private than what the tab is or was asked to be. `stored_*`: the settings the new
// window reads.
inline bool would_lose_privacy(bool tor_tab, bool isolated_tab, bool tor_everywhere, bool stored_tor, bool stored_isolate) {
    if (stored_tor) return false;  // every tab there is a Tor tab in a container of its own
    if (tor_tab || tor_everywhere) return true;
    return isolated_tab && !stored_isolate;
}

// What an app window does instead of opening a tab: a normal window. Returns the sentence for the user ("" = nothing).
// `wants_private`: an isolated or Tor tab was asked for, which a new window would not be: it is refused.
inline std::string open_outside(const std::string& url, bool wants_private, const std::function<bool(const std::string&)>& spawn,
                                long long now_ms) {
    if (wants_private) return "Isolated and Tor tabs cannot be opened from an app window.";
    if (url.rfind("perow://act", 0) == 0) return "";  // carries what a page of PEROW sent: never on a command line
    if (now_ms - state().last_opened_ms < 500) return "";  // a page must not start one window after the other
    state().last_opened_ms = now_ms;
    return spawn(url) ? "Opened in a PEROW window." : "Could not open a new window.";
}

// ==================== THE PAGE perow://apps/ ====================
struct PageStep {
    std::string toast;     // for the user ("" = nothing)
    std::string open_url;  // app-open: start it now; app-create: offered with "Open"
    std::string keep_url;  // the website to stay signed in on
    bool created = false;
    bool reload = false;   // the list changed: perow://apps/ is loaded again, without the query
};

// "app-create:" (fields name, url, keep), "app-open:<id>" and "app-remove:<id>".
inline PageStep page_message(const std::string& msg, std::map<std::string, std::string> fields, const std::string& icon) {
    PageStep step;
    std::string id;
    if (msg.rfind("app-create:", 0) == 0) {
        bool updated = false;
        step.toast = site_apps::create(fields["name"], fields["url"], icon, id, &updated);
        if (!step.toast.empty()) return step;
        step.created = step.reload = true;
        std::string name = fields["name"];
        for (const site_apps::App& a : site_apps::list())
            if (a.id == id) { name = a.name; step.open_url = a.url; }
        step.toast = updated ? "Updated " + name : name + " is now in your program menu.";
        if (fields["keep"] == "1") step.keep_url = step.open_url;
    } else if (msg.rfind("app-open:", 0) == 0) {
        for (const site_apps::App& a : site_apps::list())
            if (a.id == msg.substr(9)) step.open_url = a.url;
    } else if (msg.rfind("app-remove:", 0) == 0) {
        step.toast = site_apps::remove(msg.substr(11));
        step.reload = step.toast.empty();
    }
    return step;
}

}  // namespace horeyeus::app_window

#if defined(__linux__)
// ==================== GTK ====================
#include "app_alive.hpp"
#include "gtk_icons.hpp"
#include "gtk_webkit_abi.hpp"
#include "gtk_window_geometry.hpp"
#include "legacy_names.hpp"
#include "profiles.hpp"
#include "ui_i18n.hpp"
#include "ui_life.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <vector>
#include <dlfcn.h>
#include <unistd.h>

namespace horeyeus::app_window {

// The entry of this window is found by its address and profile, not by the computed id alone.
inline std::string program_name(const std::string& url) {
    return site_apps::wm_class(site_apps::id_in(site_apps::applications_dir(), url));
}

inline std::string app_name(const std::string& url) {
    site_apps::App app;
    if (site_apps::find_in(site_apps::applications_dir(), url, profiles::active_id(), app)) return app.name;
    return bare_host(web(url).host);
}

// Before gtk_init(): reads "--app=<address>", or "--app" with the address in initial_url. False: not an http or https
// address (one line on stderr, exit code 2).
inline bool start(int argc, char** argv, std::string& initial_url) {
    const Argument a = argument(argc, argv, initial_url);
    if (!a.given) return true;
    if (!a.valid) {
        std::cerr << "PEROW: --app= needs an address that starts with https:// or http://\n";
        return false;
    }
    state().address = a.url;
    initial_url = a.url;
    g_set_prgname(program_name(a.url).c_str());  // the entry in the program menu names it as StartupWMClass
    return true;
}

// The command line of another window of an app: in the profile of this process. The address is not on it (start_url.hpp).
inline std::vector<std::string> spawn_args(const std::string& exe) {
    std::vector<std::string> args{exe};
    if (const std::string option = profiles::profile_option(profiles::active_id()); !option.empty()) args.push_back(option);
    args.push_back("--app");
    return args;
}

// Another window of this app (the page perow://apps: "Open"). The same way as spawn_browser_window.
inline bool spawn(const std::string& url) {
    if (!valid_address(url)) return false;
    char buf[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return false;
    const std::string exe = live_program(std::string(buf, static_cast<size_t>(n))).string();
    return start_url::spawn_detached(exe, spawn_args(exe), url);
}

// ==================== THE LINE ON SCREEN ====================
struct Line {
    std::string app_url, app_name;
    bool popup = false;
    std::string shown;    // address of the page really there
    bool failed = false;  // that page is the error page of a failed load
    bool titling = false;
    OnWay on_way;  // a link that leaves and was let go on
    WebKitWebView* view = nullptr;
    GtkWidget *window = nullptr, *bar = nullptr, *globe = nullptr, *warn = nullptr, *column = nullptr, *host = nullptr,
              *words = nullptr, *address = nullptr, *back = nullptr, *back_icon = nullptr, *back_text = nullptr;
};
using LinePtr = std::shared_ptr<Line>;

inline LinePtr& main_line() {  // the line of the app window itself
    static LinePtr line;
    return line;
}

inline bool alive() { return app_alive_flag() && app_alive_flag()->load(); }
inline Line& of(gpointer data) { return **static_cast<LinePtr*>(data); }

inline void listen(gpointer object, const char* signal, GCallback callback, const LinePtr& line, int flags = 0) {
    g_signal_connect_data(object, signal, callback, new LinePtr(line),
                          +[](gpointer d, void*) { delete static_cast<LinePtr*>(d); }, flags);
}

inline void set_accessible_name(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto set_name = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (!accessible || !set_name) return;
    if (gpointer a = accessible(widget)) set_name(a, name.c_str());
}

inline void retitle(Line& l) {
    if (!l.window || l.titling) return;
    const gchar* t = l.view ? webkit_web_view_get_title(l.view) : nullptr;
    l.titling = true;  // setting it notifies again
    gtk_window_set_title(reinterpret_cast<GtkWindow*>(l.window),
                         title(l.app_url, l.app_name, l.shown, t ? t : "", ui_i18n::say("Unknown address")).c_str());
    l.titling = false;
}

inline void refresh(Line& l) {
    retitle(l);
    if (!l.bar) return;
    const Facts f = facts(l.app_url, l.shown, l.failed, l.popup);
    if (!f.show) {
        if (l.back && l.view && gtk_widget_has_focus(l.back)) gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(l.view));
        gtk_widget_hide(l.bar);
        return;
    }
    const std::string host = f.host.empty() ? ui_i18n::say("Unknown address") : f.host;
    gtk_widget_set_visible(l.warn, f.not_secure);
    gtk_widget_set_visible(l.globe, !f.not_secure);
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(l.host), host.c_str());  // text, never markup
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(l.words), f.words.empty() ? "" : ui_i18n::say(f.words).c_str());
    gtk_widget_set_visible(l.words, !f.words.empty());
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(l.address), f.address.c_str());
    gtk_widget_set_tooltip_text(l.column, f.address.empty() ? nullptr : f.address.c_str());
    const std::string lead = spoken_lead(l.app_url, l.shown);
    set_accessible_name(l.bar, lead.empty() ? host : ui_i18n::say(lead + host));
    gtk_widget_show(l.bar);
}

// The committed page is always shown; between two pages only a move inside the same site (popup_address.hpp).
inline void arrive(Line& l, WebKitWebView* view, bool committed) {
    if (!alive() || l.view != view) return;
    const gchar* u = webkit_web_view_get_uri(view);
    const std::string next = popup_address::shown(l.shown, u ? u : "", committed);
    if (!committed && next == l.shown) return;
    l.shown = next;
    if (committed) l.failed = reinterpret_cast<std::intptr_t>(g_object_get_data(view, "pw-error-page")) == 2;
    refresh(l);
}

// The window's own icon is the icon of its website, never that of another one.
inline void take_icon(Line& l) {
    if (l.popup || !l.window || !l.view || !own_site(l.app_url, l.shown)) return;
    cairo_surface_t* surface = webkit_web_view_get_favicon(l.view);  // borrowed
    const int w = surface ? cairo_image_surface_get_width(surface) : 0, h = surface ? cairo_image_surface_get_height(surface) : 0;
    if (w <= 0 || h <= 0) return;
    if (GdkPixbuf* icon = gdk_pixbuf_get_from_surface(surface, 0, 0, w, h)) {
        gtk_window_set_icon(reinterpret_cast<GtkWindow*>(l.window), icon);
        g_object_unref(icon);
    }
}

// Counts what the user does on the page, before any handler that may keep the event to itself (page_may_open).
inline void count_input(WebKitWebView* view) {
    const auto counted = +[](GtkWidget*, GdkEvent* event, gpointer) -> gboolean {
        constexpr gint kKeyPress = 8, kTouchBegin = 37;
        const gint type = gdk_event_get_event_type(event);
        if (type == GDK_BUTTON_PRESS || type == kKeyPress || type == kTouchBegin) ++state().input;
        return 0;
    };
    for (const char* signal : {"button-press-event", "key-press-event", "touch-event"})
        g_signal_connect_data(view, signal, reinterpret_cast<GCallback>(counted), nullptr, nullptr, 0);
}

// May the page shown open this window (on_create_popup, a new-window link, a link that leaves)? Always true outside an
// app window.
inline bool may_open(WebKitNavigationAction* action) {
    if (!active()) return true;
    return page_may_open(state().opened, action && webkit_navigation_action_is_user_gesture(action) != 0, state().input,
                         g_get_monotonic_time() / 1000);
}

inline void watch(const LinePtr& line, WebKitWebView* view) {
    if (line->view == view) return;  // the same view put back into the notebook
    line->view = view;  // also the new view of a rebuilt tab: the line goes with it
    line->shown.clear();
    line->failed = false;
    line->on_way = OnWay{};
    count_input(view);
    // After the browser's own handlers (flag 1): they mark the error page of a failed load.
    listen(view, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent event, gpointer d) {
        if (event == WEBKIT_LOAD_STARTED) {
            page_started(of(d).on_way);
        } else if (event == WEBKIT_LOAD_FINISHED) {
            page_finished(of(d).on_way);
        } else if (event == WEBKIT_LOAD_COMMITTED) {
            arrive(of(d), v, true);
        }
    }), line, 1);
    listen(view, "notify::uri", reinterpret_cast<GCallback>(+[](GObject* v, void*, gpointer d) {
        arrive(of(d), reinterpret_cast<WebKitWebView*>(v), false);
    }), line, 1);
    listen(view, "notify::title", reinterpret_cast<GCallback>(+[](GObject*, void*, gpointer d) {
        if (alive()) retitle(of(d));
    }), line, 1);
    listen(view, "notify::favicon", reinterpret_cast<GCallback>(+[](GObject*, void*, gpointer d) {
        if (alive()) take_icon(of(d));
    }), line, 1);
    listen(view, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* gone, gpointer d) {
        Line& l = of(d);
        if (reinterpret_cast<GtkWidget*>(l.view) == gone) l.view = nullptr;
    }), line);
    refresh(*line);
}

// The line of `window`, not yet in it: hidden until there is something to say.
inline LinePtr make_line(const std::string& app_url, const std::string& name, GtkWidget* window, bool popup) {
    auto line = std::make_shared<Line>();
    Line& l = *line;
    l.app_url = app_url;
    l.app_name = name;
    l.popup = popup;
    l.window = window;
    auto style = [](GtkWidget* w, const char* cls) { gtk_style_context_add_class(gtk_widget_get_style_context(w), cls); };
    auto label = [&](const char* cls, int ellipsize) {
        GtkWidget* w = gtk_label_new("");
        style(w, cls);
        gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(w), 0.0f);
        if (ellipsize) {
            gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(w), ellipsize);
            gtk_label_set_width_chars(reinterpret_cast<GtkLabel*>(w), 1);  // never sets the smallest width of the window
        }
        gtk_widget_show(w);
        return w;
    };
    auto pack = [](GtkWidget* box, GtkWidget* child, bool expand) {
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), child, expand ? 1 : 0, expand ? 1 : 0, 0);
    };
    l.bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_name(l.bar, "site-bar");
    l.globe = gtk_icons::make("globe");
    gtk_widget_set_valign(l.globe, GTK_ALIGN_CENTER);
    l.warn = gtk_label_new(ui_i18n::say("Not secure").c_str());
    style(l.warn, "badge");
    style(l.warn, "toggle-warn");
    gtk_widget_set_valign(l.warn, GTK_ALIGN_CENTER);
    pack(l.bar, l.globe, false);
    pack(l.bar, l.warn, false);
    l.column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(l.column, GTK_ALIGN_CENTER);
    l.host = label("panel-title", 1);  // cut at the START: the end of a host says whose it is
    pack(l.column, l.host, false);
    GtkWidget* second = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    l.words = label("panel-meta", 0);
    l.address = label("panel-meta", 3);
    pack(second, l.words, false);
    pack(second, l.address, true);
    pack(l.column, second, false);
    gtk_widget_show(second);
    gtk_widget_show(l.column);
    pack(l.bar, l.column, true);
    if (!popup) {
        l.back = gtk_button_new();
        style(l.back, "plain-btn");
        gtk_widget_set_valign(l.back, GTK_ALIGN_CENTER);
        GtkWidget* inside = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        l.back_icon = gtk_icons::make("arrow-left");
        const std::string words = ui_i18n::say("Back to " + page_facts::cut_text(name, 20));
        l.back_text = gtk_label_new(words.c_str());
        pack(inside, l.back_icon, false);
        pack(inside, l.back_text, false);
        gtk_container_add(reinterpret_cast<GtkContainer*>(l.back), inside);
        gtk_widget_set_tooltip_text(l.back, words.c_str());
        set_accessible_name(l.back, words);
        gtk_widget_show(l.back_text);
        gtk_widget_show(inside);
        gtk_widget_show(l.back);
        pack(l.bar, l.back, false);
        // The start address, not a step back: that could lead into the sign-in again.
        listen(l.back, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
            Line& at = of(d);
            if (!alive() || !at.view) return;
            webkit_web_view_load_uri(at.view, at.app_url.c_str());
            gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(at.view));
        }), line);
    }
    gtk_widget_set_no_show_all(l.bar, 1);
    listen(l.bar, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) { of(d).bar = of(d).back = nullptr; }), line);
    listen(window, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
        of(d).window = of(d).bar = of(d).back = nullptr;
    }), line);
    listen(window, "notify::title", reinterpret_cast<GCallback>(+[](GObject*, void*, gpointer d) {
        if (alive()) retitle(of(d));
    }), line);
    return line;
}

// ==================== THE APP WINDOW ====================
// The tab strip and the toolbar stay away, also after full screen and after a change of the layout.
inline void keep_bars_hidden(GtkWidget* tab_bar, GtkWidget* tool_bar) {
    if (!active()) return;
    for (GtkWidget* bar : {tab_bar, tool_bar}) {
        if (!bar) continue;
        gtk_widget_set_no_show_all(bar, 1);
        gtk_widget_hide(bar);
    }
}

// End of build_window(). The line comes directly under the window row; the page's view arrives in the notebook later.
inline void build(GtkWidget* window, GtkWidget* root_box, GtkWidget* notebook, GtkWidget* tab_bar, GtkWidget* tool_bar) {
    keep_bars_hidden(tab_bar, tool_bar);
    const LinePtr line = make_line(state().address, app_name(state().address), window, false);
    main_line() = line;
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(root_box), line->bar, 0, 1, 0);
    gtk_box_reorder_child(reinterpret_cast<GtkBox*>(root_box), line->bar, 1);
    listen(notebook, "page-added", reinterpret_cast<GCallback>(+[](GtkWidget*, GtkWidget* page, guint, gpointer d) {
        if (alive()) watch(*static_cast<LinePtr*>(d), reinterpret_cast<WebKitWebView*>(page));
    }), line);
    retitle(*line);
}

// A pop-up of an app window (signing in) stays connected to it and gets the same line in place of its own.
inline void popup_line(GtkWidget* window, GtkWidget* box, GtkWidget* old_bar, WebKitWebView* view) {
    const LinePtr mine = main_line();
    if (!mine) return;
    const LinePtr line = make_line(mine->app_url, mine->app_name, window, true);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), line->bar, 0, 1, 0);
    gtk_box_reorder_child(reinterpret_cast<GtkBox*>(box), line->bar, 0);
    gtk_widget_set_no_show_all(old_bar, 1);
    gtk_widget_hide(old_bar);
    watch(line, view);
}

// From the idle after a resize: a narrow window shows the button's arrow only.
inline void fit(GtkWidget* window, double ui_scale) {
    const LinePtr line = main_line();
    if (!line || !line->back) return;
    const bool narrow = gtk_widget_get_allocated_width(window) < 520 * std::clamp(ui_scale, 0.75, 2.0);
    gtk_widget_set_visible(line->back_icon, narrow);
    gtk_widget_set_visible(line->back_text, !narrow);
}

// A navigation of the app window's page (on_decide_policy).
inline bool goes_out(WebKitNavigationAction* action, const std::string& target, bool new_window) {
    if (!active()) return false;
    const WebKitNavigationType type = webkit_navigation_action_get_navigation_type(action);
    Nav nav = Nav::Other;
    if (webkit_navigation_action_is_redirect(action)) nav = Nav::Redirect;
    else if (type == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED && webkit_navigation_action_is_user_gesture(action)) nav = Nav::Link;
    else if (type == WEBKIT_NAVIGATION_TYPE_FORM_SUBMITTED || type == WEBKIT_NAVIGATION_TYPE_FORM_RESUBMITTED) nav = Nav::Form;
    if (!new_window && nav != Nav::Redirect && main_line()) other_asked(main_line()->on_way);  // hold() notes anew
    return leaves(state().address, main_line() ? main_line()->shown : std::string(), target, nav, new_window);
}

// A link that leaves (goes_out). True: it goes on, and its response decides. False: it is to go out at once.
inline bool hold(WebKitWebView* view, WebKitNavigationAction* action, const std::string& target, bool new_window) {
    const LinePtr line = main_line();
    if (!line || line->view != view) return false;
    const bool other_tab = ui_life::link_open_mode(true, true, webkit_navigation_action_get_mouse_button(action),
                                                   webkit_navigation_action_get_modifiers(action)) != ui_life::LinkOpen::Normal;
    if (!waits(target, new_window, other_tab)) return false;
    line->on_way = OnWay{target, true, false};
    return true;
}

// A redirect of the page on its way out: the site it leads to gets no settings here.
inline bool redirected_on_way(WebKitWebView* view, WebKitNavigationAction* action) {
    const LinePtr line = main_line();
    return line && line->view == view && line->on_way.started && webkit_navigation_action_is_redirect(action);
}

// decide-policy, RESPONSE. An address = the link left with the page: the response is refused here, and a normal window is
// to open that address. A refusal leaves the page shown as it is.
inline std::string outside_at_response(WebKitWebView* view, WebKitResponsePolicyDecision* decision) {
    const LinePtr line = main_line();
    if (!line || line->view != view || !line->on_way.started) return "";
    using MainFn = gboolean (*)(WebKitResponsePolicyDecision*);
    static const auto is_main = reinterpret_cast<MainFn>(
        dlsym(RTLD_DEFAULT, "webkit_response_policy_decision_is_main_frame_main_resource"));
    WebKitURIResponse* response = webkit_response_policy_decision_get_response(decision);
    const gchar* uri_c = response ? webkit_uri_response_get_uri(response) : nullptr;
    if (!uri_c) return "";
    const std::string uri = uri_c;
    const gchar* loading = webkit_web_view_get_uri(view);
    const bool main_frame = is_main ? is_main(decision) != 0 : loading && uri == loading;
    const std::string out = answered(line->on_way, main_frame, webkit_response_policy_decision_is_mime_type_supported(decision) != 0,
                                     line->app_url, line->shown, uri);
    if (!out.empty()) webkit_policy_decision_ignore(reinterpret_cast<WebKitPolicyDecision*>(decision));
    return out;
}

// load-failed (the page, never a frame). An address = the link did not load: a normal window is to show that.
inline std::string outside_after_failure(WebKitWebView* view) {
    const LinePtr line = main_line();
    return line && line->view == view ? failed(line->on_way) : std::string();
}

// ==================== KEYBOARD ====================
// Keys while the keyboard is on "Back to <app>". True = the key is used up. Tab and Shift+Tab both go to the page: the
// button is the only stop.
inline bool key(guint keyval, bool ctrl_or_alt) {
    const LinePtr line = main_line();
    if (ctrl_or_alt || !line || !line->back || !line->window || !line->view) return false;
    if (gtk_window_get_focus(reinterpret_cast<GtkWindow*>(line->window)) != line->back) return false;
    if (keyval == GDK_KEY_Escape || keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) {
        gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(line->view));
        return true;
    }
    constexpr guint kSpace = 0x20, kKeypadSpace = 0xff80;
    if (keyval != GDK_KEY_Return && keyval != GDK_KEY_KP_Enter && keyval != kSpace && keyval != kKeypadSpace) return false;
    gtk_button_clicked(reinterpret_cast<GtkButton*>(line->back));
    return true;
}

// Ctrl+L: to the button of the line when it is there ("" then), else the full address for a toast.
inline std::string focus_line() {
    const LinePtr line = main_line();
    if (!line) return {};
    if (line->bar && line->back && gtk_widget_get_visible(line->bar)) {
        gtk_widget_grab_focus(line->back);
        return {};
    }
    return page_facts::cut_text(page_facts::shown_address(line->shown.empty() ? line->app_url : line->shown), 200);
}

// ==================== OWN SIZE ====================
struct Size {
    std::string root;  // holds this app's own window-state.ini
    window_state::WindowState now{0, 0, 1100, 760, false};
    GtkWidget* window = nullptr;
    std::function<bool()> fullscreen;
    guint timer = 0;
};
inline Size& size() {
    static Size s;
    return s;
}

inline void note_size() {
    Size& s = size();
    if (!s.window) return;
    GtkWindow* w = reinterpret_cast<GtkWindow*>(s.window);
    s.now.maximized = gtk_window_is_maximized(w) != 0;
    if (s.now.maximized || (s.fullscreen && s.fullscreen())) return;
    int width = 0, height = 0;
    gtk_window_get_size(w, &width, &height);
    if (!window_state::valid_size(width, height)) return;
    s.now.w = width;
    s.now.h = height;
    if (!win_is_wayland()) gtk_window_get_position(w, &s.now.x, &s.now.y);
}
// Only for a made app: not after it was removed while its window was open.
inline void save_size() {
    site_apps::App app;
    if (!size().root.empty() &&
        site_apps::find_in(site_apps::applications_dir(), state().address, profiles::active_id(), app))
        window_state::save(size().root, size().now);
}

// In place of win_restore(): the normal windows' size file is neither read nor written by an app window. `no_trace`: Tor
// for the whole browser, nothing about this app is written.
inline void restore_size(GtkWidget* window, std::function<bool()> fullscreen, bool no_trace) {
    Size& s = size();
    s.window = window;
    s.fullscreen = std::move(fullscreen);
    s.root = site_apps::window_place(site_apps::applications_dir(), UserConfig::data_root_dir(), state().address,
                                     profiles::active_id(), no_trace).string();
    GtkWindow* w = reinterpret_cast<GtkWindow*>(window);
    if (const auto saved = s.root.empty() ? std::nullopt : window_state::load(s.root)) {
        const bool wayland = win_is_wayland();
        s.now = window_state::clamp_to_monitor(*saved, win_monitor_area(wayland ? 0 : saved->x + saved->w / 2,
                                                                        wayland ? 0 : saved->y + saved->h / 2));
        if (!wayland) gtk_window_move(w, s.now.x, s.now.y);
        if (saved->maximized) gtk_window_maximize(w);
    }
    gtk_window_set_default_size(w, s.now.w, s.now.h);
    const auto changed = +[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        note_size();
        Size& at = size();
        if (at.timer) g_source_remove(at.timer);
        at.timer = g_timeout_add(800, +[](gpointer) -> gboolean {
            size().timer = 0;
            if (alive()) save_size();
            return 0;
        }, nullptr);
        return 0;
    };
    horeyeus_signal_connect(window, "configure-event", reinterpret_cast<GCallback>(changed), nullptr);
    horeyeus_signal_connect(window, "window-state-event", reinterpret_cast<GCallback>(changed), nullptr);
    // Ctrl+W destroys the window without a delete-event: the noted size is written then.
    horeyeus_signal_connect(window, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) {
        Size& at = size();
        if (at.timer) g_source_remove(at.timer);
        at.timer = 0;
        at.window = nullptr;
        save_size();
    }), nullptr);
}

// ==================== THE PAGE PEROW://APPS ====================
// The icon a view shows, as PNG bytes ("" = none). It goes through a file in the private folder of this run.
inline std::string icon_png(WebKitWebView* view, const std::string& temp_dir) {
    cairo_surface_t* surface = view ? webkit_web_view_get_favicon(view) : nullptr;  // borrowed
    if (!surface || cairo_image_surface_get_width(surface) <= 0) return {};
    const std::string file = (std::filesystem::path(temp_dir) / "app-icon.png").string();
    std::string bytes;
    if (cairo_surface_write_to_png(surface, file.c_str()) == 0) {
        std::ifstream in(file, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::remove(file.c_str());
    return bytes;
}

}  // namespace horeyeus::app_window
#endif
