#pragma once
// The invisible WebKit view behind the AI companion's browse_page tool. Included by browser_ui.cpp only.

#include "ai_agent.hpp"
#include "gtk_committed_uri.hpp"
#include "gtk_engine_switch.hpp"
#include "gtk_webkit_abi.hpp"
#include "page_question.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace horeyeus {

// ==================== AI COMPANION: HIDDEN BROWSER ====================
// Invisible browser window for the AI companion (browse_page tool).
// A WebKit view that is never shown: private (ephemeral) session, no popups, loads one page with its scripts and hands
// back the visible text. Everything WebKit-related runs on the GTK thread; the agent thread only waits (with a timeout).
struct HiddenJob {
    std::mutex m;
    std::condition_variable cv;
    bool done = false, ok = false, loaded = false;
    std::string text, err;
    std::string url, ua, shot;  // shot: PNG path when a picture of the page is wanted
    bool gpc = true;            // the user's Global Privacy Control choice; filled like ua, on the GTK thread
    WebKitWebView* view = nullptr;
    GtkWidget* win = nullptr;   // offscreen window that gives the view a size (never on screen)
    guint t_total = 0, t_read = 0;
    std::shared_ptr<std::atomic<bool>> alive;
};
inline std::mutex g_hidden_mu;
inline std::map<uintptr_t, std::shared_ptr<HiddenJob>> g_hidden_jobs;

inline std::shared_ptr<HiddenJob> hidden_find(gpointer id) {
    std::lock_guard<std::mutex> lk(g_hidden_mu);
    auto it = g_hidden_jobs.find(reinterpret_cast<uintptr_t>(id));
    return it == g_hidden_jobs.end() ? nullptr : it->second;
}
// GTK thread. Tears the view down once and wakes the waiting agent thread.
static void hidden_finish(const std::shared_ptr<HiddenJob>& job, uintptr_t id, bool ok, std::string text, std::string err) {
    {
        std::lock_guard<std::mutex> lk(job->m);
        if (job->done) return;
        job->done = true; job->ok = ok; job->text = std::move(text); job->err = std::move(err);
    }
    if (job->t_total) { g_source_remove(job->t_total); job->t_total = 0; }
    if (job->t_read) { g_source_remove(job->t_read); job->t_read = 0; }
    if (job->win) { gtk_widget_destroy(job->win); job->win = nullptr; job->view = nullptr; }
    else if (job->view) { gtk_widget_destroy(reinterpret_cast<GtkWidget*>(job->view)); job->view = nullptr; }
    { std::lock_guard<std::mutex> lk(g_hidden_mu); g_hidden_jobs.erase(id); }
    job->cv.notify_all();
}
inline void hidden_start(const std::shared_ptr<HiddenJob>& job, uintptr_t id) {
    WebKitWebsiteDataManager* hidden_wdm = webkit_website_data_manager_new_ephemeral();
    WebKitWebContext* ctx = webkit_web_context_new_with_website_data_manager(hidden_wdm);
    job->view = reinterpret_cast<WebKitWebView*>(g_object_new(webkit_web_view_get_type(), "web-context", ctx, nullptr));
    watch_committed(job->view);
    // Nobody sees this page: it may not put a file into the downloads folder, and a question from it gets "no" at once
    // (the engine would show a box that cannot be answered, and the page would wait behind it).
    horeyeus_signal_connect(ctx, "download-started", reinterpret_cast<GCallback>(+[](WebKitWebContext*, WebKitDownload* download, gpointer) {
        webkit_download_cancel(download);
    }), nullptr);
    horeyeus_signal_connect(job->view, "script-dialog", reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitScriptDialog* dialog, gpointer) -> gboolean {
        const auto kind = static_cast<page_question::Kind>(webkit_script_dialog_get_dialog_type(dialog));
        const page_question::Reply reply = page_question::silenced(kind);
        if (reply.set_confirmed) webkit_script_dialog_confirm_set_confirmed(dialog, reply.confirmed ? 1 : 0);
        return 1;  // not closed here: the engine does it after the signal
    }), nullptr);
    g_object_unref(ctx);
    g_object_unref(hidden_wdm);  // the context holds its own reference; do not leak the manager
    job->win = gtk_offscreen_window_new();
    gtk_window_set_default_size(reinterpret_cast<GtkWindow*>(job->win), 1280, 900);
    gtk_container_add(reinterpret_cast<GtkContainer*>(job->win), reinterpret_cast<GtkWidget*>(job->view));
    gtk_widget_show_all(job->win);
    if (WebKitSettings* st = webkit_web_view_get_settings(job->view)) {
        webkit_settings_set_user_agent(st, job->ua.c_str());
        webkit_settings_set_javascript_can_open_windows_automatically(st, 0);
        engine_switch(st, "GlobalPrivacyControl", job->gpc);
    }
    horeyeus_signal_connect(job->view, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitLoadEvent ev, gpointer p) {
        auto j = hidden_find(p);
        if (!j || ev != WEBKIT_LOAD_FINISHED || j->loaded) return;
        j->loaded = true;
        // Let the page's own scripts build the content before reading it.
        j->t_read = g_timeout_add(1800, +[](gpointer p2) -> gboolean {
            auto j2 = hidden_find(p2);
            if (!j2 || !j2->view) return 0;
            j2->t_read = 0;
            // The page that is read is the one shown: an address still loading says nothing about it.
            const std::string uri = committed_uri(j2->view);
            if (!ai::is_public_http_url(uri, false)) {
                hidden_finish(j2, reinterpret_cast<uintptr_t>(p2), false, "", "the page redirected to a blocked address");
                return 0;
            }
            const std::string read =
                only_on(uri, "(function(){try{return document.body?document.body.innerText:'';}catch(_){return '';}})()");
            webkit_web_view_evaluate_javascript(
                j2->view, read.c_str(), -1,
                nullptr, nullptr, nullptr,
                +[](GObject* src, GAsyncResult* res, gpointer p3) {
                    auto j3 = hidden_find(p3);
                    GError* err = nullptr;
                    JSCValue* val = webkit_web_view_evaluate_javascript_finish(reinterpret_cast<WebKitWebView*>(src), res, &err);
                    if (err) g_error_free(err);
                    std::string txt;
                    if (val && jsc_value_is_string(val)) {
                        gchar* c = jsc_value_to_string(val);
                        if (c) { txt = c; g_free(c); }
                    }
                    if (!j3) return;
                    if (j3->shot.empty()) { hidden_finish(j3, reinterpret_cast<uintptr_t>(p3), true, std::move(txt), ""); return; }
                    j3->text = std::move(txt);  // kept until the picture is taken
                    webkit_web_view_get_snapshot(
                        j3->view, WEBKIT_SNAPSHOT_REGION_FULL_DOCUMENT, WEBKIT_SNAPSHOT_OPTIONS_NONE, nullptr,
                        +[](GObject* src2, GAsyncResult* res2, gpointer p4) {
                            auto j4 = hidden_find(p4);
                            if (!j4) return;
                            GError* e2 = nullptr;
                            cairo_surface_t* surf = webkit_web_view_get_snapshot_finish(reinterpret_cast<WebKitWebView*>(src2), res2, &e2);
                            if (e2) g_error_free(e2);
                            bool saved = false;
                            if (surf) {
                                // Very tall pages are cut off instead of eating all memory.
                                saved = cairo_image_surface_get_height(surf) <= 20000 && cairo_surface_write_to_png(surf, j4->shot.c_str()) == 0;
                                cairo_surface_destroy(surf);
                            }
                            std::string t2 = j4->text;
                            hidden_finish(j4, reinterpret_cast<uintptr_t>(p4), saved, std::move(t2), saved ? "" : "could not take a picture of the page");
                        },
                        p3);
                },
                p2);
            return 0;
        }, p);
    }), reinterpret_cast<gpointer>(id));
    horeyeus_signal_connect(job->view, "load-failed", reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitLoadEvent, gchar*, GError*, gpointer p) -> gboolean {
        if (auto j = hidden_find(p)) hidden_finish(j, reinterpret_cast<uintptr_t>(p), false, "", "the page could not be loaded");
        return 1;
    }), reinterpret_cast<gpointer>(id));
    job->t_total = g_timeout_add(25000, +[](gpointer p) -> gboolean {
        if (auto j = hidden_find(p)) { j->t_total = 0; hidden_finish(j, reinterpret_cast<uintptr_t>(p), false, "", "the page took too long"); }
        return 0;
    }, reinterpret_cast<gpointer>(id));
    webkit_web_view_load_uri(job->view, job->url.c_str());
}

}  // namespace horeyeus
