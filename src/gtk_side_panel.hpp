#pragma once
// The side panel, the GTK side (by roman a. s. arco): bookmarks, history and the reading list beside the page. The
// page and its rules are side_panel.hpp; here are the frame, the one web view that shows it and what that view may ask.
//
// The view is no tab. It has its own content manager, so no tab can send its messages, and it shows nothing but
// perow://side/. Everything it needs from the window comes through Host.

#include "app_alive.hpp"
#include "bookmarks.hpp"
#include "gtk_committed_uri.hpp"
#include "gtk_frame_rate.hpp"
#include "gtk_perow_access.hpp"
#include "gtk_webkit_abi.hpp"
#include "page_finish.hpp"
#include "privacy_manager.hpp"
#include "reading_list.hpp"
#include "side_panel_api.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

extern "C" {
gint gtk_paned_get_position(GtkPaned* paned);
}

namespace horeyeus::side_panel_gtk {

constexpr const char* kPageUrl = "perow://side/";
constexpr std::size_t kMaxMessage = 16 * 1024;

// May a message of the panel's view be looked at: its size, the bridge token in front, and the page that is shown.
inline bool accepts(const std::string& msg, const std::string& prefix, const std::string& committed) {
    return msg.size() <= kMaxMessage && msg.rfind(prefix, 0) == 0 && committed == kPageUrl;
}

struct Host {
    GtkWidget* row = nullptr;  // the row under the toolbar: its width is the window's
    GtkWidget* bar = nullptr;  // the toolbar's scroller: full screen hides it, and the panel with it
    UserConfig* cfg = nullptr;
    BookmarkManager* bookmarks = nullptr;
    PrivacyManager* privacy = nullptr;
    ReadingList* reading = nullptr;
    bool allowed = true;  // false in a website-app window
    std::function<WebKitWebContext*()> context;
    std::function<void(WebKitWebView*)> prepare;  // the settings a view of this window gets
    std::function<std::string(const std::string&)> history_title;
    std::function<void(const std::string&, bool)> open;  // address, in a tab behind
    std::function<void()> save_page, focus_page;
    std::function<void(const std::string&)> drop_offline, toast;
    std::function<std::string()> front_address;  // of the page the tab in front shows
};

struct Ui {
    Host host;
    GtkWidget* paned = nullptr;
    GtkWidget* panel = nullptr;
    GtkWidget* button = nullptr;
    WebKitWebView* view = nullptr;
    side_panel::List last;  // what the page asked for last
    std::string sent;       // the answer it has
    std::string key;        // what the loaded page was made from
    std::string stamp;      // what the sent list was made from (list_stamp)
    std::uint64_t titles = 0;  // page titles that came
    int can_save = -1;      // what the page was told about "Save this page"; -1: nothing yet
    bool shown = false, narrow = false, measured = false, full = false;
    bool focus_pending = false, flush_pending = false, save_pending = false;
};

inline Ui g_ui;

// The three remembered settings arrive with the page half (config.hpp); without it nothing is remembered.
#if __has_include("side_panel.hpp")
inline bool saved_open(const UserConfig& c) { return c.side_panel_open; }
inline void set_saved_open(UserConfig& c, bool v) { c.side_panel_open = v; }
inline std::string saved_section(const UserConfig& c) { return c.side_panel_section; }
inline void set_saved_section(UserConfig& c, const std::string& v) { c.side_panel_section = v; }
inline int saved_width(const UserConfig& c) { return c.side_panel_width; }
inline void set_saved_width(UserConfig& c, int v) { c.side_panel_width = v; }
#else
inline bool saved_open(const UserConfig&) { return false; }
inline void set_saved_open(UserConfig&, bool) {}
inline std::string saved_section(const UserConfig&) { return std::string(); }
inline void set_saved_section(UserConfig&, const std::string&) {}
inline int saved_width(const UserConfig&) { return 300; }
inline void set_saved_width(UserConfig&, int) {}
#endif

inline bool alive() { return app_alive_flag() && app_alive_flag()->load(); }
inline double scale() { return std::clamp(g_ui.host.cfg->ui_scale, 0.5, 3.0); }
inline int px(int base) { return static_cast<int>(std::lround(base * scale())); }
inline bool visible() { return g_ui.shown; }
inline bool is_view(const WebKitWebView* view) { return view && view == g_ui.view; }

inline void run(const std::string& js, std::function<void(const std::string&)> done = {}) {
    if (!g_ui.view || js.empty()) return;
    struct Ctx { std::function<void(const std::string&)> done; };
    webkit_web_view_evaluate_javascript(
        g_ui.view, js.c_str(), -1, nullptr, nullptr, nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer d) {
            std::unique_ptr<Ctx> ctx(static_cast<Ctx*>(d));
            GError* err = nullptr;
            JSCValue* val = webkit_web_view_evaluate_javascript_finish(reinterpret_cast<WebKitWebView*>(src), res, &err);
            if (err) g_error_free(err);
            std::string text;
            if (val && jsc_value_is_string(val)) {
                if (gchar* s = jsc_value_to_string(val)) { text = s; g_free(s); }
            }
            if (val) g_object_unref(val);
            if (ctx->done && alive()) ctx->done(text);
        }, new Ctx{std::move(done)});
}

inline std::vector<side_panel::Row> rows_of(const std::string& section) {
    std::vector<side_panel::Row> out;
    const Host& h = g_ui.host;
    if (section == "bookmarks") {
        for (const PageBookmark& b : h.bookmarks->page_bookmarks()) {
            side_panel::Row r;
            r.kind = "bookmark"; r.url = b.url; r.title = b.title; r.group = b.folder; r.tags = b.tags;
            out.push_back(std::move(r));
        }
    } else if (section == "history") {
        const std::vector<std::string>& urls = h.privacy->history();
        for (std::size_t i = 0; i < urls.size(); ++i) {  // oldest first, as side_panel::pick takes it
            side_panel::Row r;
            r.kind = "history"; r.url = urls[i]; r.title = h.history_title(urls[i]); r.time = h.privacy->history_time(i);
            out.push_back(std::move(r));
        }
    } else if (section == "reading") {
        for (const ReadingItem& it : h.reading->items()) {
            side_panel::Row r;
            r.kind = "reading"; r.url = it.url; r.title = it.title; r.time = it.added; r.read = it.read;
            r.minutes = reading_minutes(it.words);
            out.push_back(std::move(r));
        }
    }
    return out;
}

// An address is acted on only when the list its row came from has it.
inline bool listed(const std::string& section, const std::string& url) {
    const std::vector<side_panel::Row> rows = rows_of(section);
    return std::any_of(rows.begin(), rows.end(), [&](const side_panel::Row& r) { return r.url == url; });
}

// What the list of `section` is made from, found out without going through it: counts, the last visit, file times and
// the day (for "Today"). Another text means the list may be another one.
inline std::string list_stamp(const std::string& section, std::int64_t now) {
    const Host& h = g_ui.host;
    std::string out = section + ' ' + std::to_string(history_floor_div(now + history_local_utc_offset_sec(now), 86400));
    auto file = [&](const std::filesystem::path& p) {
        std::error_code ec;
        const auto size = std::filesystem::file_size(p, ec);
        if (!ec) out += ' ' + std::to_string(size);
        const auto at = std::filesystem::last_write_time(p, ec);
        if (!ec) out += ' ' + std::to_string(at.time_since_epoch().count());
    };
    if (section == "bookmarks") {
        out += ' ' + std::to_string(h.bookmarks->page_bookmarks().size());
        file(std::filesystem::path(h.bookmarks->storage_dir()) / "bookmarks.tsv");
    } else if (section == "history") {
        const std::vector<std::string>& urls = h.privacy->history();
        out += ' ' + std::to_string(urls.size()) + ' ' + std::to_string(g_ui.titles);
        if (!urls.empty()) out += ' ' + std::to_string(h.privacy->history_time(urls.size() - 1)) + ' ' + urls.back();
    } else if (section == "reading") {
        out += ' ' + std::to_string(h.reading->items().size()) + ' ' + std::to_string(h.reading->unread_count());
        file(h.reading->file_path());
        file(h.reading->words_path());
    }
    return out;
}

// A page got its title: it may stand in the history list.
inline void title_changed() { ++g_ui.titles; }

// Answers the page's last question; without `always` only when the answer is another one than before.
inline void flush(bool always = false) {
    if (!g_ui.view || !g_ui.shown || !g_ui.last.ok || committed_uri(g_ui.view) != kPageUrl) return;
    bool more = false;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    g_ui.stamp = list_stamp(g_ui.last.section, now);
    const std::vector<side_panel::Row> rows = side_panel::pick(g_ui.last, rows_of(g_ui.last.section), now, more);
    std::string script = side_panel::answer_script(g_ui.last, rows, more);
    if (!always && script == g_ui.sent) return;
    g_ui.sent = std::move(script);
    run(only_internal(g_ui.sent));
}

// Answers again only when the list is made from something else than at the last answer.
inline void refresh() {
    if (g_ui.last.ok && list_stamp(g_ui.last.section, static_cast<std::int64_t>(std::time(nullptr))) != g_ui.stamp) flush();
}

// "Save this page" is for websites: told by the committed address of the tab in front, once the page has asked for a
// list (its script is there then), and again when the answer changes.
inline void sync_save() {
    if (!g_ui.view || !g_ui.shown || !g_ui.last.ok || !g_ui.host.front_address || committed_uri(g_ui.view) != kPageUrl) return;
    const int can = ReadingList::is_savable_url(g_ui.host.front_address()) ? 1 : 0;
    if (can == g_ui.can_save) return;
    g_ui.can_save = can;
    run(only_internal(can ? "sideCanSave(true);" : "sideCanSave(false);"));
}

// Something the panel lists, or the tab in front, may have changed. Several calls in a row make one answer.
inline void changed() {
    sync_save();
    if (!g_ui.shown || g_ui.flush_pending) return;
    g_ui.flush_pending = true;
    g_timeout_add(200, +[](gpointer) -> gboolean {
        if (!alive()) return 0;
        g_ui.flush_pending = false;
        refresh();
        return 0;
    }, nullptr);
}

// Colours, fonts, language, scale and corners are baked into the page: told from the settings, not by building it.
inline std::string page_key() {
    const UserConfig& c = *g_ui.host.cfg;
    const beta::Preset* p = reskin_with_corners(c);
    return page_vars_css(c.palette()) + page_text_css(c) + (p ? reskin_radius_css(*p) : std::string()) + '\n' + c.ui_language +
           '\n' + c.corner_style + '\n' + std::to_string(c.ui_scale);
}

inline void load() {
    g_ui.last = side_panel::List();
    g_ui.sent.clear();
    g_ui.can_save = -1;
    g_ui.key = page_key();
    webkit_web_view_set_zoom_level(g_ui.view, scale());
    gtk_perow_access::loading(g_ui.view, kPageUrl);
    webkit_web_view_load_uri(g_ui.view, kPageUrl);
}

// Opening puts the keyboard into the search field.
inline void focus_search() {
    if (!g_ui.view || !g_ui.shown) return;
    gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(g_ui.view));
    if (committed_uri(g_ui.view) != kPageUrl || webkit_web_view_is_loading(g_ui.view)) {
        g_ui.focus_pending = true;
        return;
    }
    run("(function(){var i=document.querySelector('.side-head input');if(i)i.focus();return '';})()");
}

inline void set_open(bool on);
inline void on_message(WebKitUserContentManager*, WebKitJavascriptResult* res, gpointer);

inline void ensure_view() {
    if (g_ui.view) return;
    WebKitUserContentManager* content = webkit_user_content_manager_new();
    webkit_user_content_manager_register_script_message_handler(content, "horeyeus");
    horeyeus_signal_connect(content, "script-message-received::horeyeus", reinterpret_cast<GCallback>(on_message), nullptr);
    g_ui.view = reinterpret_cast<WebKitWebView*>(g_object_new(webkit_web_view_get_type(), "web-context", g_ui.host.context(),
                                                             "user-content-manager", content, nullptr));
    WebKitWebView* view = g_ui.view;
    watch_committed(view);
    gtk_frame_rate::watch_view(view);
    gtk_perow_access::watch(view);
    g_ui.host.prepare(view);

    // The panel shows its own page and nothing else: rows are opened by a message, never by a navigation.
    horeyeus_signal_connect(view, "decide-policy", reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitPolicyDecision* decision,
                                                                                  WebKitPolicyDecisionType type, gpointer) -> gboolean {
        if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && type != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) return 0;
        auto* nav = reinterpret_cast<WebKitNavigationPolicyDecision*>(decision);
        WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(nav);
        WebKitURIRequest* req = action ? webkit_navigation_action_get_request(action) : nullptr;
        const gchar* uri = req ? webkit_uri_request_get_uri(req) : nullptr;
        if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && uri && std::string(uri) == kPageUrl) return 0;
        webkit_policy_decision_ignore(decision);
        return 1;
    }), nullptr);
    horeyeus_signal_connect(view, "create", reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitNavigationAction*, gpointer) -> GtkWidget* {
        return nullptr;
    }), nullptr);
    // Escape clears the search; with nothing to clear the keyboard goes to the website. The panel stays open.
    horeyeus_signal_connect(view, "key-press-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent* event, gpointer) -> gboolean {
        guint keyval = 0, state = 0;
        gdk_event_get_keyval(event, &keyval);
        gdk_event_get_state(event, &state);
        if (!alive() || keyval != GDK_KEY_Escape || (state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) != 0) return 0;
        run("(function(){var i=document.querySelector('.side-head input');if(i&&i.value){i.value='';"
            "i.dispatchEvent(new Event('input',{bubbles:true}));i.focus();return 'cleared';}return 'page';})()",
            [](const std::string& did) { if (did != "cleared") g_ui.host.focus_page(); });
        return 1;
    }), nullptr);
    horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitLoadEvent ev, gpointer) {
        if (!alive() || ev != WEBKIT_LOAD_FINISHED || !g_ui.focus_pending) return;
        g_ui.focus_pending = false;
        focus_search();
    }), nullptr);
    horeyeus_signal_connect(view, "web-process-terminated", reinterpret_cast<GCallback>(+[](WebKitWebView*, gint, gpointer) {
        if (alive()) load();
    }), nullptr);

    gtk_box_pack_start(reinterpret_cast<GtkBox*>(g_ui.panel), reinterpret_cast<GtkWidget*>(view), 1, 1, 0);
    gtk_widget_show(reinterpret_cast<GtkWidget*>(view));
    load();

    // Once a second, while the panel is shown: a changed look loads the page again, and a change that no one
    // announced (a title that came late, the reading list from the menu, cleared history) reaches the list. With
    // nothing changed no page and no list is built.
    g_timeout_add(1000, +[](gpointer) -> gboolean {
        if (!alive() || !g_ui.view) return 0;
        if (!g_ui.shown) return 1;
        if (page_key() != g_ui.key) {
            gtk_widget_set_size_request(g_ui.panel, px(240), -1);
            gtk_paned_set_position(reinterpret_cast<GtkPaned*>(g_ui.paned), px(std::clamp(saved_width(*g_ui.host.cfg), 240, 480)));
            load();
        } else {
            sync_save();
            refresh();
        }
        return 1;
    }, nullptr);
}

// Shows or hides the panel as the remembered state, the window's width and full screen say.
inline void apply() {
    if (!g_ui.panel) return;
    const bool show = g_ui.host.allowed && saved_open(*g_ui.host.cfg) && !g_ui.narrow && !g_ui.full;
    if (show == g_ui.shown) return;
    if (show) {
        ensure_view();
        g_ui.shown = true;
        gtk_widget_set_size_request(g_ui.panel, px(240), -1);
        gtk_paned_set_position(reinterpret_cast<GtkPaned*>(g_ui.paned), px(std::clamp(saved_width(*g_ui.host.cfg), 240, 480)));
        gtk_widget_show(g_ui.panel);
        changed();
    } else {
        const bool had_keys = g_ui.view && gtk_widget_has_focus(reinterpret_cast<GtkWidget*>(g_ui.view));
        g_ui.shown = false;
        g_ui.focus_pending = false;
        gtk_widget_hide(g_ui.panel);
        if (had_keys) g_ui.host.focus_page();
    }
    if (g_ui.button) {
        GtkStyleContext* sc = gtk_widget_get_style_context(g_ui.button);
        if (show) gtk_style_context_add_class(sc, "panel-active");
        else gtk_style_context_remove_class(sc, "panel-active");
    }
}

inline void set_open(bool on) {
    set_saved_open(*g_ui.host.cfg, on);
    g_ui.host.cfg->save();
    apply();
    if (on) focus_search();
}

// The toolbar button, the shortcut and the menu.
inline void toggle() {
    if (!g_ui.panel || !g_ui.host.allowed || g_ui.full) return;
    if (g_ui.shown) set_open(false);
    else if (g_ui.narrow) g_ui.host.toast(ui_i18n::say("The window is too narrow for the side panel."));
    else set_open(true);
}

inline void on_message(WebKitUserContentManager*, WebKitJavascriptResult* res, gpointer) {
    if (!alive() || !res || !g_ui.view) return;
    JSCValue* val = webkit_javascript_result_get_js_value(res);
    if (!val || !jsc_value_is_string(val)) return;
    gchar* s = jsc_value_to_string(val);
    const std::string msg = s ? s : "";
    if (s) g_free(s);
    const std::string prefix = "@internal:" + g_ui.host.cfg->bridge_token + ":";
    if (!accepts(msg, prefix, committed_uri(g_ui.view))) return;
    const std::string body = msg.substr(prefix.size());
    auto rest = [&](const char* verb, std::string& json) {
        const std::string v(verb);
        if (body.rfind(v, 0) != 0) return false;
        json = body.substr(v.size());
        return true;
    };
    std::string json;
    if (rest("side-list:", json)) {
        const side_panel::List list = side_panel::parse_list(json);
        if (!list.ok) return;
        g_ui.last = list;
        if (list.section != saved_section(*g_ui.host.cfg)) {
            set_saved_section(*g_ui.host.cfg, list.section);
            g_ui.host.cfg->save();
        }
        flush(true);
        sync_save();
    } else if (rest("side-open:", json)) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (act.ok && g_ui.last.ok && listed(g_ui.last.section, act.url)) g_ui.host.open(act.url, act.flag);
    } else if (rest("side-read:", json)) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (act.ok && listed("reading", act.url) && g_ui.host.reading->set_read(act.url, act.flag)) flush();
    } else if (rest("side-remove:", json)) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (!act.ok || !listed("reading", act.url)) return;
        std::string offline;
        g_ui.host.reading->remove(act.url, offline);
        g_ui.host.drop_offline(offline);
        flush();
    } else if (body == "side-save-page") {
        g_ui.host.save_page();
        flush();
    } else if (body == "side-close") {
        set_open(false);
    }
}

// The width the edge was dragged to, held between 240 and 480 and remembered.
inline void on_position() {
    if (!g_ui.shown) return;
    GtkPaned* paned = reinterpret_cast<GtkPaned*>(g_ui.paned);
    const int pos = gtk_paned_get_position(paned);
    if (pos > px(480)) { gtk_paned_set_position(paned, px(480)); return; }
    if (pos < px(240)) return;  // not laid out yet
    const int width = std::clamp(static_cast<int>(std::lround(pos / scale())), 240, 480);
    if (width == saved_width(*g_ui.host.cfg)) return;
    set_saved_width(*g_ui.host.cfg, width);
    g_ui.key = g_ui.view ? page_key() : std::string();
    if (g_ui.save_pending) return;
    g_ui.save_pending = true;
    g_timeout_add(500, +[](gpointer) -> gboolean {  // a drag moves many times
        if (!alive()) return 0;
        g_ui.save_pending = false;
        g_ui.host.cfg->save();
        return 0;
    }, nullptr);
}

// The frame: the panel left of `page`, which gets narrower. Nothing covers anything.
inline GtkWidget* build(Host host, GtkWidget* page) {
    g_ui = Ui();
    g_ui.host = std::move(host);
    g_ui.paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_name(g_ui.paned, "side-paned");
    gtk_widget_set_hexpand(g_ui.paned, 1);
    gtk_widget_set_vexpand(g_ui.paned, 1);
    g_ui.panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(g_ui.panel, "side-panel");
    gtk_widget_set_no_show_all(g_ui.panel, 1);
    gtk_paned_pack1(reinterpret_cast<GtkPaned*>(g_ui.paned), g_ui.panel, 0, 0);
    gtk_paned_pack2(reinterpret_cast<GtkPaned*>(g_ui.paned), page, 1, 0);

    horeyeus_signal_connect(g_ui.paned, "notify::position", reinterpret_cast<GCallback>(+[](GObject*, void*, gpointer) {
        if (alive()) on_position();
    }), nullptr);
    horeyeus_signal_connect(g_ui.panel, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) {
        g_ui.paned = g_ui.panel = g_ui.button = nullptr;
        g_ui.view = nullptr;
        g_ui.shown = false;
    }), nullptr);
    // Full screen hides the toolbar's scroller; the panel goes and comes with it.
    horeyeus_signal_connect(g_ui.host.bar, "hide", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) {
        if (alive()) { g_ui.full = true; apply(); }
    }), nullptr);
    horeyeus_signal_connect(g_ui.host.bar, "show", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) {
        if (alive()) { g_ui.full = false; apply(); }
    }), nullptr);
    horeyeus_signal_connect(g_ui.host.row, "size-allocate", reinterpret_cast<GCallback>(+[](GtkWidget* row, void*, gpointer) {
        if (!alive() || !g_ui.panel) return;
        const int width = gtk_widget_get_allocated_width(row);
        if (width <= 1) return;
        const bool narrow = width < px(700);
        if (g_ui.measured && narrow == g_ui.narrow) return;
        g_ui.measured = true;
        g_ui.narrow = narrow;
        g_idle_add(+[](gpointer) -> gboolean {  // not while GTK is laying the window out
            if (alive()) apply();
            return 0;
        }, nullptr);
    }), nullptr);
    return g_ui.paned;
}

inline void set_button(GtkWidget* button) { g_ui.button = button; }

// Right of the bookmark button. The place comes from the bar's real children: the zoom chip is among them.
inline void place_button(GtkWidget* bar, GtkWidget* bookmark, GtkWidget* button) {
    if (!bar || !bookmark || !button) return;
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(bar));
    int at = -1, own = -1, i = 0;
    for (GList* k = kids; k; k = k->next, ++i) {
        if (k->data == bookmark) at = i;
        if (k->data == button) own = i;
    }
    g_list_free(kids);
    if (at < 0 || own < 0) return;
    gtk_box_reorder_child(reinterpret_cast<GtkBox*>(bar), button, own < at ? at : at + 1);
}

}  // namespace horeyeus::side_panel_gtk
