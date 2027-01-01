#pragma once
// User scripts and bookmarklets in the Linux window (by roman a. s. arco): which tab may run them, what WebKit is
// given, what the page perow://scripts posts, and "Add" on a .user.js page. The plain parts serve the
// Windows port too (win_pages.hpp).
//
// Seen on WebKitGTK 2.48 before this was written:
//  - a NULL or empty allow list means everywhere, perow:// pages and local files too;
//  - "<all_urls>", a pattern with a port and "*" alone match nothing;
//  - a script with a syntax error does not stop the others;
//  - a text page served without a charset shows its non-ASCII letters wrongly, its bytes are exact.

#if defined(__linux__)
#include "app_alive.hpp"
#include "gtk_committed_uri.hpp"
#include "gtk_webkit_abi.hpp"
#endif
#include "passkeys.hpp"  // passkeys::Json
#include "platform.hpp"
#include "user_scripts_api.hpp"

#include <cstddef>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::gtk_user_scripts {

inline constexpr std::size_t kMaxBytes = 500 * 1024;
inline constexpr const char* kAskText = "This is a user script. Add it to your scripts?";
inline constexpr const char* kTooLarge = "This script is larger than 500 KB.";
inline constexpr const char* kUnreadable = "This script could not be read.";

// ==================== WHERE ====================
// User scripts live in ordinary tabs only.
inline bool may_run(bool goudp, bool isolated, bool tor_tab, bool tor_whole_browser) {
    return !goudp && !isolated && !tor_tab && !tor_whole_browser;
}

// The tab is found by its content manager. A manager of no tab (the shared one, the AI panel) gets none.
template <class Tabs, class Manager>
bool manager_may_run(const Tabs& tabs, const Manager* manager, bool tor_whole_browser) {
    for (const auto& t : tabs)
        if (t->content_manager == manager) return may_run(t->udp != nullptr, t->isolated, t->tor_enabled, tor_whole_browser);
    return false;
}

inline bool web_address(const std::string& uri) { return uri.rfind("http://", 0) == 0 || uri.rfind("https://", 0) == 0; }

// A bookmarklet: the same kinds of tab as a user script, and a website. Asked when it is listed and when it is run.
inline bool may_start(const std::string& uri, bool goudp, bool isolated, bool tor_tab, bool tor_whole_browser) {
    return may_run(goudp, isolated, tor_tab, tor_whole_browser) && web_address(uri);
}

// ==================== WHAT WEBKIT IS GIVEN ====================
// Only "http://..." and "https://..." patterns; "<all_urls>" and "*://" are written out, WebKit does not know the first.
inline std::vector<std::string> patterns(const std::vector<std::string>& in) {
    std::vector<std::string> out;
    for (const std::string& p : in) {
        if (p == "<all_urls>") {
            out.push_back("http://*/*");
            out.push_back("https://*/*");
        } else if (p.rfind("*://", 0) == 0) {
            out.push_back("http" + p.substr(1));
            out.push_back("https" + p.substr(1));
        } else if (web_address(p)) {
            out.push_back(p);
        }
    }
    return out;
}

struct Ready {
    std::string source;
    bool at_start = false;
    std::vector<std::string> allow, block;
};

// False: off, a bookmarklet, empty, or without a website. The last would otherwise run everywhere.
inline bool prepare(const user_scripts::Script& s, Ready& out) {
    if (!s.on || s.by_hand || s.code.empty()) return false;
    Ready r;
    r.allow = patterns(s.allow);
    if (r.allow.empty()) return false;
    r.block = patterns(s.block);
    r.at_start = s.at_start;
    // The block also keeps one script's "const" from meeting another's.
    r.source = "if(location.protocol==='http:'||location.protocol==='https:'){\n" + s.code + "\n}";
    out = std::move(r);
    return true;
}

#if defined(__linux__)
// The scripts that are on as WebKit objects, one per script: made once, added to every manager that may run them.
class Injector {
public:
    explicit Injector(const std::vector<user_scripts::Script>& scripts) {
        for (const user_scripts::Script& s : scripts) {
            Ready r;
            if (!prepare(s, r)) continue;
            std::vector<const gchar*> allow, block;
            for (const std::string& p : r.allow) allow.push_back(p.c_str());
            for (const std::string& p : r.block) block.push_back(p.c_str());
            allow.push_back(nullptr);
            block.push_back(nullptr);
            if (!allow.front()) continue;  // once more right before the call: an empty list means everywhere
            made_.push_back(webkit_user_script_new(
                r.source.c_str(), WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
                r.at_start ? WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START : WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END,
                allow.data(), r.block.empty() ? nullptr : block.data()));
        }
    }
    ~Injector() {
        for (WebKitUserScript* s : made_) webkit_user_script_unref(s);
    }
    Injector(const Injector&) = delete;
    Injector& operator=(const Injector&) = delete;

    std::size_t size() const { return made_.size(); }
    void add_to(WebKitUserContentManager* manager) const {
        for (WebKitUserScript* s : made_) webkit_user_content_manager_add_script(manager, s);
    }

private:
    std::vector<WebKitUserScript*> made_;
};
#endif  // __linux__

// ==================== OTHER WINDOWS ====================
// Every window is a process and watches the data folder, not the folders in it (gtk_settings_follow.hpp). After a
// change of the scripts this file is renamed into place there, and every window hands WebKit its scripts anew.
inline std::filesystem::path changed_mark(const std::string& data_root) {
    return std::filesystem::path(data_root) / "userscripts.changed";
}
inline void tell_windows(const std::string& data_root) {
    platform::write_private_file(changed_mark(data_root), "1\n", true);
}

// ==================== PAGE MESSAGES ====================
struct Request {
    enum Kind { None, Add, On, Off, Remove };
    Kind kind = None;
    std::string arg;  // the text to add, or the id
};

// "script-add:{"text":...}", "script-on:<id>", "script-off:<id>", "script-remove:<id>". Anything else: None.
inline Request parse_message(const std::string& msg) {
    const auto rest = [&msg](const char* name, std::string& out) {
        if (msg.rfind(name, 0) != 0) return false;
        out = msg.substr(std::strlen(name));
        return true;
    };
    std::string arg;
    if (rest("script-add:", arg)) {
        passkeys::Json j;
        // A byte takes at most six characters in JSON.
        if (arg.size() > 6 * kMaxBytes + 64 || !passkeys::json_parse(arg, j, 2)) return {};
        const passkeys::Json* text = j.find("text");
        if (!text || !text->is_string()) return {};
        return {Request::Add, text->string};
    }
    Request::Kind kind = Request::None;
    if (rest("script-on:", arg)) kind = Request::On;
    else if (rest("script-off:", arg)) kind = Request::Off;
    else if (rest("script-remove:", arg)) kind = Request::Remove;
    if (kind == Request::None || arg.empty() || arg.size() > 100) return {};
    return {kind, arg};
}

// "" for success, else the sentence for the user.
inline std::string apply(const std::string& data_root, const Request& r) {
    std::string id, why;
    switch (r.kind) {
        case Request::Add: why = user_scripts::add(data_root, r.arg, id); break;
        case Request::On: why = user_scripts::set_on(data_root, r.arg, true); break;
        case Request::Off: why = user_scripts::set_on(data_root, r.arg, false); break;
        case Request::Remove: why = user_scripts::remove(data_root, r.arg); break;
        case Request::None: return std::string();
    }
    if (why.empty()) tell_windows(data_root);
    return why;
}

// ==================== BOOKMARKLETS ====================
inline std::vector<user_scripts::Script> by_hand(std::vector<user_scripts::Script> scripts) {
    std::vector<user_scripts::Script> out;
    for (user_scripts::Script& s : scripts)
        if (s.by_hand && !s.name.empty() && !s.code.empty()) out.push_back(std::move(s));
    return out;
}

// For the "Run:" rows of Quick find: read when it opens (fresh), not again on every letter typed.
inline const std::vector<user_scripts::Script>& bookmarklets(const std::string& data_root, bool fresh) {
    static std::vector<user_scripts::Script> kept;
    if (fresh) kept = by_hand(user_scripts::all(data_root));
    return kept;
}

#if defined(__linux__)
// What is run for a bookmarklet. "": the page is loading (the one still shown is not the one the address bar names),
// the shown page is not one for it, or the code is not a whole script. It asks the page again from inside: a PEROW
// page holds the bridge token, and nothing of the bookmarklet may run there.
inline std::string start_script(bool loading, const std::string& shown_uri, bool goudp, bool isolated, bool tor_tab,
                                bool tor_whole_browser, const std::string& code) {
    if (loading || !may_start(shown_uri, goudp, isolated, tor_tab, tor_whole_browser)) return std::string();
    return only_web(code);
}

// Runs one bookmarklet once on this page. False: not on this page, or it is gone (removed in another window).
inline bool start(WebKitWebView* view, bool goudp, bool isolated, bool tor_tab, bool tor_whole_browser,
                  const std::string& data_root, const std::string& id) {
    if (!view) return false;
    for (const user_scripts::Script& s : bookmarklets(data_root, true)) {
        if (s.id != id) continue;
        const std::string js = start_script(webkit_web_view_is_loading(view) != 0, committed_uri(view), goudp, isolated,
                                            tor_tab, tor_whole_browser, s.code);
        if (js.empty()) return false;
        webkit_web_view_evaluate_javascript(view, js.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
        return true;
    }
    return false;
}
#endif  // __linux__

// ==================== A .user.js PAGE ====================
// The address without its query ends in ".user.js".
inline bool user_js_address(const std::string& uri) {
    if (!web_address(uri) && uri.rfind("file://", 0) != 0) return false;
    const std::string path = uri.substr(0, uri.find_first_of("?#"));
    static constexpr const char* kEnd = ".user.js";
    const std::size_t n = std::strlen(kEnd);
    if (path.size() < n) return false;
    for (std::size_t i = 0; i < n; ++i) {
        const char c = path[path.size() - n + i];
        if ((c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c) != kEnd[i]) return false;
    }
    return true;
}

// Only a page shown as plain text: a web page at such an address (a code viewer) is not the script.
inline bool text_type(const std::string& mime) {
    for (const char* t : {"text/javascript", "application/javascript", "application/x-javascript", "text/x-javascript",
                          "text/ecmascript", "application/ecmascript", "text/plain"})
        if (mime == t) return true;
    return false;
}

// When the question "add it?" is shown: never in an isolated or Tor tab.
inline bool asks_to_add(const std::string& uri, const std::string& mime, bool goudp, bool isolated, bool tor_tab,
                        bool tor_whole_browser) {
    return may_run(goudp, isolated, tor_tab, tor_whole_browser) && user_js_address(uri) && text_type(mime);
}

#if defined(__linux__)
inline std::string page_type(WebKitWebView* view) {
    WebKitWebResource* resource = webkit_web_view_get_main_resource(view);
    if (!resource) return std::string();
    WebKitURIResponse* response = nullptr;
    g_object_get(resource, "response", &response, nullptr);
    if (!response) return std::string();
    const gchar* mime = webkit_uri_response_get_mime_type(response);
    const std::string out = mime ? mime : "";
    g_object_unref(response);
    return out;
}

inline bool page_asks(WebKitWebView* view, bool goudp, bool isolated, bool tor_tab, bool tor_whole_browser) {
    const std::string uri = committed_uri(view);
    return user_js_address(uri) && asks_to_add(uri, page_type(view), goudp, isolated, tor_tab, tor_whole_browser);
}

// "Add", after the press: the page's own bytes are read now and stored as a new script, which is off. Only a user
// script with its header: never a bookmarklet. Neither callback runs after the window is gone.
inline void add_page(WebKitWebView* view, const std::string& data_root, std::function<void(const std::string&)> failed,
                     std::function<void()> added) {
    WebKitWebResource* resource = webkit_web_view_is_loading(view) ? nullptr : webkit_web_view_get_main_resource(view);
    if (!resource) {
        failed(kUnreadable);
        return;
    }
    struct Ctx {
        std::shared_ptr<std::atomic<bool>> alive;
        std::string root;
        std::function<void(const std::string&)> failed;
        std::function<void()> added;
    };
    webkit_web_resource_get_data(
        resource, nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer data) {
            std::unique_ptr<Ctx> ctx(static_cast<Ctx*>(data));
            gsize length = 0;
            GError* err = nullptr;
            unsigned char* bytes =
                webkit_web_resource_get_data_finish(reinterpret_cast<WebKitWebResource*>(src), res, &length, &err);
            if (err) g_error_free(err);
            std::string problem = !bytes ? kUnreadable : length > kMaxBytes ? kTooLarge : "";
            const std::string text = problem.empty() ? std::string(reinterpret_cast<char*>(bytes), length) : std::string();
            g_free(bytes);
            if (!ctx->alive || !ctx->alive->load()) return;
            std::string id;
            if (problem.empty()) problem = user_scripts::add(ctx->root, text, id, user_scripts::Take::HeaderOnly);
            if (problem.empty()) {
                tell_windows(ctx->root);
                user_scripts::just_added() = id;  // before the page of scripts is drawn
                ctx->added();
            } else {
                ctx->failed(problem);
            }
        },
        new Ctx{app_alive_flag(), data_root, std::move(failed), std::move(added)});
}

// The question goes away with its page: another tab is shown, or the tab is closed. `hide` leaves other questions.
inline void hide_with_page(WebKitWebView* view, void (*hide)()) {
    if (g_object_get_data(view, "pw-user-js-ask")) return;
    g_object_set_data(view, "pw-user-js-ask", view);
    g_signal_connect_data(view, "unmap", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
        if (app_alive_flag() && app_alive_flag()->load()) reinterpret_cast<void (*)()>(d)();
    }), reinterpret_cast<gpointer>(hide), nullptr, 0);
}
#endif  // __linux__

}  // namespace horeyeus::gtk_user_scripts
