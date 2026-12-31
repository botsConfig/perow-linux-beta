#pragma once
// A tab that reloads itself, and "Go to the top / end of the page". Included by browser_ui.cpp only; the choices and
// the rules are in tab_reload.hpp. One timer for the window, running only while a tab reloads by itself. Every script
// runs in a named world of its own, and its callbacks look the tab up again.

#include "gtk_perow_access.hpp"
#include "gtk_tab_memory.hpp"
#include "gtk_icons.hpp"
#include "gtk_theme_css.hpp"
#include "page_js.hpp"
#include "tab_reload.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace horeyeus::gtk_tab_reload {

// What the window tells and does for this file; set once in init_ui.
struct Host {
    std::function<std::vector<BrowserTab*>()> tabs;
    std::function<bool(const BrowserTab*)> in_front;    // the tab shown, or the split pane
    std::function<bool(const BrowserTab*)> fullscreen;
    std::function<bool(const BrowserTab*)> find_open;
    std::function<void(BrowserTab*)> relabel;
    std::function<void(const std::string&)> toast;
};
inline Host& host() {
    static Host h;
    return h;
}

inline constexpr const char* kWorld = "perow_reload";

inline tab_reload::State& state_of(const BrowserTab* tab) { return tab_extra(tab->web_view).reload; }
inline int seconds_of(const BrowserTab* tab) { return tab && tab->web_view ? state_of(tab).seconds : 0; }
inline bool offered(const BrowserTab* tab) {
    return tab && tab->web_view && tab_reload::offered(tab->uri, tab->udp != nullptr);
}

inline BrowserTab* tab_of(WebKitWebView* view) {
    if (!host().tabs) return nullptr;
    for (BrowserTab* t : host().tabs())
        if (t->web_view == view) return t;
    return nullptr;
}

// ==================== SCRIPTS ====================
// The element that moves when "the page" is scrolled: the page itself, or its largest scrolling part.
inline std::string pick_js() {
    return "var page=document.scrollingElement||document.documentElement;"
           "function pick(){var a=getComputedStyle(document.documentElement).overflowY,"
           "b=document.body?getComputedStyle(document.body).overflowY:'';"
           "if(page.scrollHeight>page.clientHeight+1&&a!=='hidden'&&b!=='hidden')return page;"
           "var best=page,area=0,all=document.querySelectorAll('*'),n=Math.min(all.length,20000);"
           "for(var i=0;i<n;i++){var e=all[i];if(e===page||e.scrollHeight<=e.clientHeight+1)continue;"
           "var o=getComputedStyle(e).overflowY;if(o!=='auto'&&o!=='scroll')continue;"
           "var s=e.clientWidth*e.clientHeight;if(s>area){area=s;best=e;}}return best;}";
}

// The answer tab_reload::parse_answer reads: state, scroll position and check value of the visible text in one number.
inline std::string ask_js(const std::string& found) {
    return std::string("(function(){try{var typed=") + memory_saver_unsaved_js() + ";" + pick_js() +
           "var playing=" + tab_reload::playing_js() + ";"
           + tab_reload::selected_js(found) + "var part=pick();"
           "var y=Math.min(99999999,Math.max(0,Math.round(part.scrollTop)||0));"
           "var t=(document.body?document.body.innerText||'':'').slice(0,2000000),h=2166136261;"
           "for(var i=0;i<t.length;i++)h=Math.imul(h^t.charCodeAt(i),16777619)>>>0;"
           "return String(typed?2:playing?3:sel?4:part!==page?5:1)+('00000000'+y).slice(-8)+('0000000000'+h).slice(-10);"
           "}catch(_){return '';}})()";
}

// Puts the place back; a page that is still filling itself in gets two seconds. The reader's own input ends it.
inline std::string restore_js(int y, bool inner) {
    return "(function(){try{" + pick_js() + "var Y=" + std::to_string(y) + ",done=false,end=Date.now()+2000;"
           "['wheel','touchstart','keydown','mousedown'].forEach(function(n){addEventListener(n,function(){done=true;},{capture:true,once:true});});"
           "(function go(){if(done)return;var p=" + (inner ? "pick()" : "page") + ";"
           "if(p.scrollHeight-p.clientHeight<Y&&Date.now()<end){setTimeout(go,100);return;}"
           "p.scrollTo({top:Y,behavior:'instant'});done=true;})();}catch(_){}})()";
}

inline void run(WebKitWebView* view, const std::string& js) {
    webkit_web_view_evaluate_javascript(view, js.c_str(), -1, kWorld, nullptr, nullptr, nullptr, nullptr);
}

// "Go to the top / the end of the page". goudp tabs get no scripts.
inline void go_to(BrowserTab* tab, bool end) {
    if (!tab || !tab->web_view || tab->udp) return;
    run(tab->web_view, "(function(){try{" + pick_js() + "var p=pick();p.scrollTo({top:" + (end ? "p.scrollHeight" : "0") +
                           ",behavior:'" + (animations_enabled() ? "smooth" : "instant") + "'});}catch(_){}})()");
}

// ==================== THE TIMER ====================
inline void load_again(BrowserTab* tab, const tab_reload::Answer* answer) {
    tab_reload::State& s = state_of(tab);
    const gchar* cur_c = webkit_web_view_get_uri(tab->web_view);
    const std::string cur = cur_c ? cur_c : "";
    if (!SitePrefs::host_of(cur).empty()) s.url = cur;  // the address may have changed without a load
    if (s.failures == 0) {  // after a failure the page shown is the error page: the last good values stay
        s.text = answer ? answer->text : std::string();
        s.y = answer ? answer->y : 0;
        s.inner = answer && answer->inner;
    }
    s.own = true;
    s.compare = false;
    s.due = memory_saver_now() + tab_reload::interval(s.seconds, s.failures);
    ++s.generation;
    const std::string url = s.url;
    // Loading the address that is shown only jumps to its #part, so such a page is reloaded (never an answer to a form).
    if (url == cur && url.find('#') != std::string::npos) webkit_web_view_reload(tab->web_view);
    else {
        gtk_perow_access::loading(tab->web_view, url);
        webkit_web_view_load_uri(tab->web_view, url.c_str());
    }
}

inline void answered(WebKitWebView* view, uint64_t generation, bool compare, const std::string& text) {
    BrowserTab* tab = tab_of(view);
    if (!tab) return;
    tab_reload::State& s = state_of(tab);
    if (s.generation != generation) return;  // turned off, chosen again or another page meanwhile
    s.asking = false;
    const std::optional<tab_reload::Answer> a = tab_reload::parse_answer(text);
    if (a) tab_reload::answer_seen(s, *a);
    if (compare) {
        s.compare = false;
        if (a && a->text != s.text && !host().in_front(tab)) {
            s.changed = true;
            host().relabel(tab);
        }
        return;
    }
    if (!tab_reload::due(s, memory_saver_now())) return;
    tab_reload::Facts f;
    f.loading = webkit_web_view_is_loading(view) != 0;
    f.typed = a && a->typed;
    f.playing = webkit_web_view_is_playing_audio(view) != 0 || (a && a->playing);
    f.fullscreen = host().fullscreen(tab);
    f.selected = a && a->selected;
    f.find_bar = host().find_open(tab);
    f.form_answer = s.form_answer;
    if (!a || tab_reload::blocked(f)) { s.due = memory_saver_now() + tab_reload::kRetrySeconds; return; }  // no answer: nothing is known
    load_again(tab, &*a);
}

inline void ask(BrowserTab* tab, bool compare) {
    tab_reload::State& s = state_of(tab);
    struct Ctx { std::shared_ptr<std::atomic<bool>> alive; uint64_t generation; bool compare; };
    s.asking = true;
    const std::string js = ask_js(s.found);
    webkit_web_view_evaluate_javascript(
        tab->web_view, js.c_str(), -1, kWorld, nullptr, nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer d) {
            std::unique_ptr<Ctx> c(static_cast<Ctx*>(d));
            auto* view = reinterpret_cast<WebKitWebView*>(src);
            GError* err = nullptr;
            JSCValue* val = webkit_web_view_evaluate_javascript_finish(view, res, &err);
            if (err) g_error_free(err);
            std::string text;
            if (val && jsc_value_is_string(val)) {
                if (gchar* raw = jsc_value_to_string(val)) { text = raw; g_free(raw); }
            }
            if (val) g_object_unref(val);
            if (c->alive && c->alive->load()) answered(view, c->generation, c->compare, text);
        },
        new Ctx{app_alive_flag(), s.generation, compare});
}

// One round over the tabs. false = no tab reloads by itself any more.
inline bool tick() {
    bool used = false;
    const int64_t now = memory_saver_now();
    for (BrowserTab* t : host().tabs()) {
        if (!t->web_view) continue;
        TabExtra& ex = tab_extra(t->web_view);
        tab_reload::State& s = ex.reload;
        if (s.seconds <= 0) continue;
        used = true;
        if (ex.sleeping || ex.lazy || s.asking) continue;
        const bool compare = s.compare && now >= s.compare_at;
        if (!compare && !tab_reload::due(s, now)) continue;
        tab_reload::Facts f;
        f.loading = webkit_web_view_is_loading(t->web_view) != 0;
        if (compare) {
            if (!f.loading) ask(t, true);
            continue;
        }
        f.playing = webkit_web_view_is_playing_audio(t->web_view) != 0;
        f.fullscreen = host().fullscreen(t);
        f.find_bar = host().find_open(t);
        f.form_answer = s.form_answer;
        if (tab_reload::blocked(f)) { s.due = now + tab_reload::kRetrySeconds; continue; }
        const gchar* cur = webkit_web_view_get_uri(t->web_view);
        if (cur && !SitePrefs::host_of(cur).empty()) ask(t, false);
        else load_again(t, nullptr);  // a built-in page stands in for a page that did not load
    }
    return used;
}

inline void ensure_timer() {
    static guint timer = 0;
    if (timer) return;
    struct Ctx { std::shared_ptr<std::atomic<bool>> alive; guint* timer; };
    timer = g_timeout_add(1000, +[](gpointer d) -> gboolean {
        auto* c = static_cast<Ctx*>(d);
        if (c->alive && c->alive->load() && tick()) return 1;
        *c->timer = 0;
        delete c;
        return 0;
    }, new Ctx{app_alive_flag(), &timer});
}

// The tab menu and Quick find.
inline void choose(BrowserTab* tab, int seconds) {
    if (!tab || !tab->web_view) return;
    tab_reload::State& s = state_of(tab);
    if (seconds > 0 && s.form_answer) { host().toast(tab_reload::kFormAnswer); return; }
    if (seconds > 0 && !offered(tab)) return;
    if (seconds <= 0 && s.seconds <= 0) return;
    tab_reload::choose(s, seconds, tab->uri, memory_saver_now());
    const tab_reload::Choice* c = tab_reload::choice(seconds);
    host().toast(c ? c->done : tab_reload::kStopped);
    host().relabel(tab);
    if (s.seconds > 0) ensure_timer();
}

// ==================== HOOKS OF THE WINDOW ====================
// The find bar closes and leaves its last match selected: that selection is the search's, not the reader's. A click in
// the page is the reader's own again.
inline void find_closed(WebKitWebView* view, const std::string& words, bool match_case) {
    BrowserTab* tab = view && !words.empty() && words.size() <= tab_reload::kMaxMark ? tab_of(view) : nullptr;
    if (!tab || tab->udp) return;  // goudp tabs get no scripts
    if (!g_object_get_data(view, "pw-find-click")) {
        g_object_set_data(view, "pw-find-click", reinterpret_cast<gpointer>(1));
        horeyeus_signal_connect(view, "button-press-event", reinterpret_cast<GCallback>(+[](WebKitWebView* v, GdkEvent*, gpointer) -> gboolean {
            tab_extra(v).reload.found.clear();
            return 0;
        }), nullptr);
    }
    struct Ctx { std::shared_ptr<std::atomic<bool>> alive; };
    const std::string js = tab_reload::found_js(ExtensionsManager::js_string_literal(words), match_case);
    webkit_web_view_evaluate_javascript(
        view, js.c_str(), -1, kWorld, nullptr, nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer d) {
            std::unique_ptr<Ctx> c(static_cast<Ctx*>(d));
            auto* v = reinterpret_cast<WebKitWebView*>(src);
            GError* err = nullptr;
            JSCValue* val = webkit_web_view_evaluate_javascript_finish(v, res, &err);
            if (err) g_error_free(err);
            std::string mark;
            if (val && jsc_value_is_string(val)) {
                if (gchar* raw = jsc_value_to_string(val)) { mark = raw; g_free(raw); }
            }
            if (val) g_object_unref(val);
            if (c->alive && c->alive->load() && tab_of(v)) state_of(tab_of(v)).found = tab_reload::valid_mark(mark) ? mark : std::string();
        },
        new Ctx{app_alive_flag()});
}

inline void navigating(WebKitWebView* view, const std::string& url, int type, const std::string& method) {
    tab_reload::navigating(tab_extra(view).reload, url, type, method);
}
inline void load_failed(WebKitWebView* view, const std::string& url) { tab_reload::load_failed(tab_extra(view).reload, url); }
// The load under way was started by the reload: it is no visit.
inline bool own_load(WebKitWebView* view) { return tab_extra(view).reload.own; }

// event: WebKitLoadEvent. "pw-error-page": 1 while the error page loads, 2 once it is shown.
inline void load_changed(BrowserTab* tab, int event, const gchar* uri) {
    tab_reload::State& s = state_of(tab);
    const std::string url = uri ? uri : "";
    const intptr_t mark = reinterpret_cast<intptr_t>(g_object_get_data(tab->web_view, "pw-error-page"));
    if (event == WEBKIT_LOAD_STARTED) {
        tab_reload::load_started(s, url, mark == 1);
    } else if (event == WEBKIT_LOAD_COMMITTED) {
        const tab_reload::Stop why = tab_reload::load_committed(s, url, mark == 2);
        if (why == tab_reload::Stop::No) return;
        host().relabel(tab);
        if (host().in_front(tab)) host().toast(why == tab_reload::Stop::Form ? tab_reload::kFormAnswer : tab_reload::kStopped);
    } else if (event == WEBKIT_LOAD_FINISHED) {
        // While it is still marked 1 the failed load is finishing; its error page finishes marked 2.
        if (tab_reload::load_finished(s, memory_saver_now(), mark == 2)) run(tab->web_view, restore_js(s.y, s.inner));
        if (s.seconds > 0) host().relabel(tab);  // the tooltip says when the last try failed
    }
}

// ==================== THE TAB ====================
inline GtkWidget* part(const BrowserTab* tab, const char* name) {
    return static_cast<GtkWidget*>(g_object_get_data(tab->tab_box, name));
}

// Packs a new widget into the box in front of `before`.
inline void pack_before(GtkWidget* box, GtkWidget* widget, GtkWidget* before) {
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), widget, 0, 0, 0);
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(box));
    int at = -1, i = 0;
    for (GList* k = kids; k; k = k->next, ++i)
        if (k->data == before) at = i;
    g_list_free(kids);
    if (at >= 0) gtk_box_reorder_child(reinterpret_cast<GtkBox*>(box), widget, at);
}

inline void set_accessible_name(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto set_name = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (accessible && set_name)
        if (gpointer a = accessible(widget)) set_name(a, name.c_str());
}

// "Reloads every 5 minutes" and "Changed since you last looked", one per line; "" for a plain tab.
inline std::string lines(const BrowserTab* tab) {
    if (!tab || !tab->web_view) return std::string();
    const tab_reload::State& s = state_of(tab);
    std::string out;
    if (const tab_reload::Choice* c = tab_reload::choice(s.seconds)) out = ui_i18n::say(s.failures ? c->tip_failed : c->tip);
    if (s.changed) out += (out.empty() ? "" : "\n") + ui_i18n::say(tab_reload::kChanged);
    return out;
}
inline std::string tooltip_lines(const BrowserTab* tab) {
    const std::string out = lines(tab);
    return out.empty() ? out : "\n" + out;
}
// The same lines on the hover card, which stands for the tooltip while animations are on.
inline void card_lines(const BrowserTab* tab, GtkWidget* box) {
    const std::string text = lines(tab);
    if (text.empty()) return;
    GtkWidget* label = gtk_label_new(text.c_str());
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "menu-key");
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(label), 0.0f);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), label, 0, 0, 0);
}

// The mark and the dot, made when first needed. Returns true when the tabs are to be fitted again (the mark came or went).
inline bool label(BrowserTab* tab) {
    if (!tab || !tab->web_view || !tab->tab_box || !tab->tab_row || !tab->tab_title_box) return false;
    tab_reload::State& s = state_of(tab);
    if (s.changed && host().in_front && host().in_front(tab)) s.changed = false;
    const bool on = s.seconds > 0;
    GtkWidget* mark = part(tab, "pw-reload-mark");
    GtkWidget* dot = part(tab, "pw-reload-dot");
    if (on && !mark) {
        mark = gtk_icons::make("rotate-cw", false, 18);
        gtk_style_context_add_class(gtk_widget_get_style_context(mark), "icon-sm");
        gtk_style_context_add_class(gtk_widget_get_style_context(mark), "tab-mute");
        gtk_widget_set_no_show_all(mark, 1);
        pack_before(tab->tab_row, mark, tab->close_btn);
        g_object_set_data(tab->tab_box, "pw-reload-mark", mark);
    }
    if (s.changed && !dot) {
        dot = gtk_label_new("\xE2\x97\x8F");
        gtk_style_context_add_class(gtk_widget_get_style_context(dot), "tab-pin");
        gtk_widget_set_no_show_all(dot, 1);
        pack_before(tab->tab_title_box, dot, tab->tab_label);
        set_accessible_name(dot, ui_i18n::say("Changed"));
        g_object_set_data(tab->tab_box, "pw-reload-dot", dot);
    }
    if (dot) {
        gtk_widget_set_tooltip_text(dot, ui_i18n::say(tab_reload::kChanged).c_str());
        gtk_widget_set_visible(dot, s.changed);
    }
    if (!mark) return false;
    const std::string tip = lines(tab);
    gtk_widget_set_tooltip_text(mark, tip.c_str());
    set_accessible_name(mark, tip);
    const bool was = g_object_get_data(mark, "pw-on") != nullptr;
    if (was == on) return false;
    g_object_set_data(mark, "pw-on", on ? reinterpret_cast<gpointer>(1) : nullptr);
    if (!on) gtk_widget_hide(mark);
    return true;
}

// Looked at: the dot goes.
inline void seen(BrowserTab* tab) {
    if (!tab || !tab->web_view || !tab->tab_box) return;
    state_of(tab).changed = false;
    if (GtkWidget* dot = part(tab, "pw-reload-dot")) gtk_widget_hide(dot);
}

// Called by fit_tabs_to_window(): the mark shows while the tab reloads by itself and has room for it.
inline void fit_mark(const BrowserTab* tab, bool room) {
    if (GtkWidget* mark = tab->tab_box ? part(tab, "pw-reload-mark") : nullptr)
        gtk_widget_set_visible(mark, room && g_object_get_data(mark, "pw-on"));
}

}  // namespace horeyeus::gtk_tab_reload
