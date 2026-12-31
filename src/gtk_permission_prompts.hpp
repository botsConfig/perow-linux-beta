#pragma once
// The site permission bar of the Linux window. Included by browser_ui.cpp only.

#include "gtk_find_and_closed_tabs.hpp"
#include "gtk_webkit_abi.hpp"
#include "notice_rule.hpp"
#include "site_prefs.hpp"
#include "ui_i18n.hpp"
#include "ui_data.hpp"

#include <algorithm>
#include <deque>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <dlfcn.h>

namespace horeyeus {

// ==================== SITE PERMISSION PROMPTS (camera, microphone, location, notifications) ====================
// One bar at a time under the site-mode bar; further requests wait their turn. A dismissed bar, a navigation away
// or a closed tab denies. Nothing is ever allowed without the stored choice of the user or a click on Allow.
struct PermPending {
    gpointer request = nullptr;           // our own reference
    WebKitWebView* view = nullptr;
    std::string host;
    std::vector<std::string> kinds;       // site_prefs kinds to remember
    std::string what;                     // "use your camera" (verb phrase after "wants to")
    bool can_remember = false;
};
static std::deque<PermPending> g_perm_queue;
// [fix3] 3: a click on Allow WITHOUT "remember" (and every Allow in an isolated tab) is not stored in the site settings, but the page
// was told "granted". Its notifications must still show for this page: (view, host) pairs allowed for the current document.
// Dropped when the view commits another page or goes away (perm_drop_view).
static std::set<std::pair<WebKitWebView*, std::string>> g_notif_session_allow;
inline std::set<std::pair<std::string, std::string>> g_perm_default_named;  // (host, kind) already announced as refused; memory only
inline GtkWidget* g_perm_bar = nullptr;
inline GtkWidget* g_perm_lbl = nullptr;
inline GtkWidget* g_perm_remember = nullptr;

// Ends the one-time Allows of a host (Block or Ask chosen for it, or its settings reset); with_subdomains: of a removed site.
inline void perm_end_once(const std::string& host, bool with_subdomains = false) {
    notice_end_once(g_notif_session_allow, [&](const std::string& h) {
        return with_subdomains ? ui_data::site_host_matches(h, host) : h == host;
    });
}

// True when the page of this view may still show a notification. Read at the time of the message, so that a choice made
// since the question (here or in another window) counts.
inline bool perm_notice_allowed(WebKitWebView* view, const std::string& host, const std::string& own_defaults,
                                const std::string& config_path) {
    if (!g_site_prefs_path.empty()) g_site_prefs.refresh(g_site_prefs_path);  // choices made in other windows
    const Perm stored = g_site_prefs.permission(host, "notifications");
    const bool once = g_notif_session_allow.count({view, host}) != 0;
    bool never = permission_defaults::blocked(own_defaults, "notifications");
    if (!never && once && stored == Perm::Ask) {  // only then does it matter what another window saved
        std::ifstream in(config_path);
        std::ostringstream text;
        text << in.rdbuf();
        never = notice_never_in(text.str());
    }
    return notice_allowed(stored, once, never);
}

inline void perm_call(const char* fn, gpointer request) {
    using Fn = void (*)(gpointer);
    const auto f = reinterpret_cast<Fn>(dlsym(RTLD_DEFAULT, fn));
    if (f) f(request);
}

static void perm_show_front() {
    if (!g_perm_bar) return;
    if (g_perm_queue.empty()) { gtk_widget_hide(g_perm_bar); return; }
    const PermPending& p = g_perm_queue.front();
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(g_perm_lbl), horeyeus::ui_i18n::say(p.host + " wants to " + p.what).c_str());  // [fix5] 2: `what` is a verb phrase
    gtk_toggle_button_set_active(reinterpret_cast<GtkToggleButton*>(g_perm_remember), 0);
    gtk_widget_set_no_show_all(g_perm_bar, 0);
    gtk_widget_show_all(g_perm_bar);
    gtk_widget_set_no_show_all(g_perm_bar, 1);
    if (!p.can_remember) gtk_widget_hide(g_perm_remember);
}

// Answers the request on the bar. remember stores the choice for the site (only when the checkbox is ticked and allowed).
inline void perm_answer_front(bool allow) {
    if (g_perm_queue.empty()) return;
    PermPending p = std::move(g_perm_queue.front());
    g_perm_queue.pop_front();
    if (std::find(p.kinds.begin(), p.kinds.end(), "notifications") != p.kinds.end()) {
        if (allow) g_notif_session_allow.insert({p.view, p.host});  // [fix3] 3
        else if (p.can_remember && g_perm_remember && gtk_toggle_button_get_active(reinterpret_cast<GtkToggleButton*>(g_perm_remember)))
            perm_end_once(p.host);  // blocked for the site: every page of it
        else g_notif_session_allow.erase({p.view, p.host});
    }
    if (allow && p.can_remember && g_perm_remember && gtk_toggle_button_get_active(reinterpret_cast<GtkToggleButton*>(g_perm_remember))) {
        for (const auto& k : p.kinds) g_site_prefs.set_permission(p.host, k, Perm::Allow);
        site_prefs_save();
    } else if (!allow && p.can_remember && g_perm_remember && gtk_toggle_button_get_active(reinterpret_cast<GtkToggleButton*>(g_perm_remember))) {
        for (const auto& k : p.kinds) g_site_prefs.set_permission(p.host, k, Perm::Block);
        site_prefs_save();
    }
    perm_call(allow ? "webkit_permission_request_allow" : "webkit_permission_request_deny", p.request);
    g_object_unref(p.request);
    perm_show_front();
}

// Denies everything still waiting for this view (page navigated away, tab closed or rebuilt).
static void perm_drop_view(WebKitWebView* view) {
    for (auto it = g_notif_session_allow.begin(); it != g_notif_session_allow.end();)  // [fix3] 3
        it = it->first == view ? g_notif_session_allow.erase(it) : std::next(it);
    if (g_perm_queue.empty()) return;
    const bool front_was = g_perm_queue.front().view == view;
    for (auto it = g_perm_queue.begin(); it != g_perm_queue.end();) {
        if (it->view == view) {
            perm_call("webkit_permission_request_deny", it->request);
            g_object_unref(it->request);
            it = g_perm_queue.erase(it);
        } else {
            ++it;
        }
    }
    if (front_was) perm_show_front();
}

// Builds the bar once (same widget names as the site-mode bar, so it looks the same) and puts it under that bar.
inline void perm_ensure_bar(GtkWidget* root_box, GtkWidget* after) {
    if (g_perm_bar || !root_box) return;
    g_perm_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_name(g_perm_bar, "site-bar");
    g_perm_lbl = gtk_label_new("");
    gtk_widget_set_name(g_perm_lbl, "site-bar-lbl");
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(g_perm_lbl), 0.0f);
    gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(g_perm_lbl), 3);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_perm_bar), g_perm_lbl, 1, 1, 0);
    for (const bool allow : {true, false}) {
        GtkWidget* b = gtk_button_new_with_label(horeyeus::ui_i18n::say(allow ? "Allow" : "Block").c_str());
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "plain-btn");
        g_signal_connect_data(b, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
            perm_answer_front(d != nullptr);
        }), allow ? reinterpret_cast<gpointer>(1) : nullptr, nullptr, 0);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_perm_bar), b, 0, 0, 0);
    }
    g_perm_remember = gtk_check_button_new_with_label(horeyeus::ui_i18n::say("Remember for this site").c_str());
    gtk_widget_set_name(g_perm_remember, "site-bar-noask");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_perm_bar), g_perm_remember, 0, 0, 0);
    GtkWidget* x = gtk_button_new_with_label("x");
    gtk_style_context_add_class(gtk_widget_get_style_context(x), "plain-btn");
    gtk_widget_set_tooltip_text(x, horeyeus::ui_i18n::say("Dismiss (blocks this time)").c_str());
    g_signal_connect_data(x, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
        // Dismissed = denied this time; nothing is remembered.
        if (g_perm_remember) gtk_toggle_button_set_active(reinterpret_cast<GtkToggleButton*>(g_perm_remember), 0);
        perm_answer_front(false);
    }), nullptr, nullptr, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_perm_bar), x, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(root_box), g_perm_bar, 0, 1, 0);
    // right below the site-mode bar
    gint pos = 0, i = 0;
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(root_box));
    for (GList* it = kids; it; it = it->next, ++i) if (it->data == after) pos = i + 1;
    g_list_free(kids);
    gtk_box_reorder_child(reinterpret_cast<GtkBox*>(root_box), g_perm_bar, pos);
    gtk_widget_set_no_show_all(g_perm_bar, 1);
    gtk_widget_hide(g_perm_bar);
}

}  // namespace horeyeus
