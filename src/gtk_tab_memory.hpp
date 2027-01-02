#pragma once
// Per-view memory state, the memory saver and the rows of perow://tabs/. Included by browser_ui.cpp only.

#include "gtk_perow_access.hpp"
#include "app_alive.hpp"
#include "gtk_process_group.hpp"
#include "browser_ui.hpp"
#include "gtk_webkit_abi.hpp"
#include "tab_reload.hpp"
#include "tabs_page.hpp"
#include "ui_i18n.hpp"
#include "ui_life.hpp"

#include <dlfcn.h>

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus {

// Memory-only state that belongs to one view: scroll offsets seen per page address, and whether the navigation now
// under way is a back/forward step. Freed with the view; never written to disk.
struct TabExtra {
    std::map<std::string, int> scroll;
    bool back_forward = false;
    tab_reload::State reload;  // "Reload by itself"; gtk_tab_reload.hpp
    // Memory saver: when the tab was last the one shown (steady-clock seconds, 0 = not yet seen), and whether its page is
    // unloaded. An unloaded view shows about:blank; `state` keeps its back/forward list for the wake-up.
    int64_t last_active = 0;
    int64_t last_pw_ms = 0;       // password-generate: from the page, rate limit
    int64_t last_gesture_ms = 0;  // [save] A81: gesture:* from the page, rate limit (one per 300 ms)
    int64_t picker_until_ms = 0;  // the element picker was started from the menu: hide-element: is accepted until then
    bool sleeping = false;
    bool lazy = false;  // [life] A76: restored from a session and never loaded yet; tab->uri is its pending address
    WebKitWebViewSessionState* state = nullptr;
    TabExtra() = default;
    TabExtra(const TabExtra&) = delete;
    TabExtra& operator=(const TabExtra&) = delete;
    ~TabExtra() { if (state) webkit_web_view_session_state_unref(state); }
};
static int64_t memory_saver_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static TabExtra& tab_extra(WebKitWebView* view) {
    auto* e = static_cast<TabExtra*>(g_object_get_data(view, "pw-extra"));
    if (!e) {
        e = new TabExtra;
        g_object_set_data_full(view, "pw-extra", e, +[](gpointer p) { delete static_cast<TabExtra*>(p); });
    }
    return *e;
}

// Memory saver wake-up: put the unloaded view's history back and show its page again (restore_session_state, then the
// current item; a plain load of the remembered address when the state or item is missing).
static void memory_saver_wake(BrowserTab* tab) {
    if (!tab || !tab->web_view) return;
    TabExtra& ex = tab_extra(tab->web_view);
    if (!ex.sleeping) return;
    ex.sleeping = false;
    if (tab->tab_box) gtk_style_context_remove_class(gtk_widget_get_style_context(tab->tab_box), "tab-asleep");  // [gaps] A77
    ex.last_active = memory_saver_now();
    ex.back_forward = true;  // the scroll position of the page comes back as after Back
    if (ex.state) {
        webkit_web_view_restore_session_state(tab->web_view, ex.state);
        webkit_web_view_session_state_unref(ex.state);
        ex.state = nullptr;
        if (WebKitBackForwardList* bfl = webkit_web_view_get_back_forward_list(tab->web_view))
            if (WebKitBackForwardListItem* item = webkit_back_forward_list_get_current_item(bfl)) {
                webkit_web_view_go_to_back_forward_list_item(tab->web_view, item);
                return;
            }
    }
    if (!tab->uri.empty()) {
        gtk_perow_access::loading(tab->web_view, tab->uri);
        webkit_web_view_load_uri(tab->web_view, tab->uri.c_str());
    }
}

// about:blank keeps the page's process, so the process is ended too: the next load starts a new one. The history is in
// TabExtra::state by then. Not for a process that pop-ups use as well.
static void memory_saver_end_process(WebKitWebView* view) {
    using Terminate = void (*)(WebKitWebView*);
    static const auto terminate = reinterpret_cast<Terminate>(dlsym(RTLD_DEFAULT, "webkit_web_view_terminate_web_process"));
    if (!terminate || !gtk_widget_get_parent(reinterpret_cast<GtkWidget*>(view))) return;  // the tab was closed
    const TabExtra& ex = tab_extra(view);
    const gchar* uri = webkit_web_view_get_uri(view);
    if (!ex.sleeping || ex.lazy || !uri || std::string(uri) != "about:blank" || webkit_web_view_is_loading(view) ||
        process_group::shared(view))
        return;  // woken meanwhile, or the process is not this view's alone
    terminate(view);  // "web-process-terminated" comes at once; a sleeping tab takes it as meant
}

// Once per view: when the empty page of a sleeping tab has loaded, its process ends (outside the signal).
static void memory_saver_blank_loaded(WebKitWebView* view, WebKitLoadEvent event, gpointer) {
    if (event != WEBKIT_LOAD_FINISHED || !tab_extra(view).sleeping) return;
    struct Later { WebKitWebView* view; std::shared_ptr<std::atomic<bool>> flag; };
    g_object_ref(view);
    g_idle_add(+[](gpointer data) -> gboolean {
        const std::unique_ptr<Later> l(static_cast<Later*>(data));
        if (l->flag && l->flag->load() && app_alive_flag() && app_alive_flag()->load()) memory_saver_end_process(l->view);
        g_object_unref(l->view);
        return 0;
    }, new Later{view, app_alive_flag()});
}

// [life] A77: the one place that unloads a view (the idle timer and the tab menu both call it): the history is kept as
// session state, the view shows about:blank, tab->uri and the title stay. The caller has made all the checks.
static void memory_saver_put_to_sleep(BrowserTab* tab) {
    if (!tab || !tab->web_view) return;
    TabExtra& ex = tab_extra(tab->web_view);
    if (ex.sleeping) return;
    ex.state = webkit_web_view_get_session_state(tab->web_view);
    ex.sleeping = true;
    if (tab->tab_box) gtk_style_context_add_class(gtk_widget_get_style_context(tab->tab_box), "tab-asleep");  // [gaps] A77: dimmed label
    if (!g_object_get_data(tab->web_view, "pw-sleep-hook")) {
        g_object_set_data(tab->web_view, "pw-sleep-hook", tab->web_view);
        horeyeus_signal_connect(tab->web_view, "load-changed", reinterpret_cast<GCallback>(memory_saver_blank_loaded), nullptr);
    }
    webkit_web_view_load_uri(tab->web_view, "about:blank");  // frees the page; tab->uri and the title stay for the strip and sessions
}

// [life] A76: the address a session file holds for a tab. A tab that was never loaded keeps its pending address (its view
// shows nothing, or about:blank after an unload), never about:blank.
static std::string life_session_address(BrowserTab* t) {
    if (!t) return std::string();
    const bool lazy = t->web_view && tab_extra(t->web_view).lazy;
    const gchar* vu = t->web_view ? webkit_web_view_get_uri(t->web_view) : nullptr;
    return ui_life::session_address(t->uri, lazy ? t->uri : std::string(), lazy, vu ? vu : "");
}

// The tab the page was last opened from: while the page is read, the shown tab is the page itself.
inline uint64_t g_tabs_page_from = 0;

// The rows of the page: the tabs of this window in strip order, without `self`, the tab that shows the page.
inline std::vector<tabs_page::TabRow> tabs_page_rows(const std::vector<std::unique_ptr<BrowserTab>>& tabs, const BrowserTab* current,
                                              const BrowserTab* self, bool whole_tor) {
    std::vector<tabs_page::TabRow> rows;
    for (const auto& t : tabs) {
        if (t.get() == self) continue;
        tabs_page::TabRow r;
        r.id = t->tab_id;
        r.url = life_session_address(t.get());
        r.kind = tabs_page::classify(r.url, t->isolated, t->tor_enabled || whole_tor, t->udp != nullptr);
        r.title = !t->custom_title.empty() ? t->custom_title
                  : r.kind == tabs_page::Kind::Page ? tabs_page::page_name(r.url)
                  : ui_life::shown_title(t->title, r.url, ui_i18n::say("New Tab"));
        r.pinned = t->pinned;
        r.muted = t->muted;
        r.unloaded = t->web_view && tab_extra(t->web_view).sleeping;
        r.playing = t->web_view && webkit_web_view_is_playing_audio(t->web_view) != 0;
        r.current = current == self ? t->tab_id == g_tabs_page_from : t.get() == current;
        rows.push_back(tabs_page::private_row(std::move(r)));
    }
    return rows;
}

}  // namespace horeyeus
