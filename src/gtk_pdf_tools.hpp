#pragma once
// The tools of the PDF viewer in a tab, the GTK side (by roman a. s. arco). Included by browser_ui.cpp only.
//
// Rules, script and texts: pdf_tools.hpp. A PDF and its viewer are content from outside: a message of theirs only ever
// changes what is noted about the tab (a menu row, a question). No path, address or file is taken from it, and PEROW
// never reads the PDF. Every use of the noted state asks is_pdf() first, which is the browser's own knowledge.

#include "script_set.hpp"
#include "app_alive.hpp"
#include "gtk_close_question.hpp"
#include "gtk_committed_uri.hpp"
#include "gtk_webkit_abi.hpp"
#include "pdf_tools.hpp"
#include "platform.hpp"

#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::gtk_pdf_tools {

// What the window tells and does for this file; set before the first view is attached. All calls on the GTK thread.
struct Host {
    std::function<std::uint64_t(WebKitWebView*)> tab_id;                 // 0: no tab has this view
    std::function<WebKitWebView*(std::uint64_t)> view;                   // null: the tab is gone
    std::function<WebKitUserContentManager*(WebKitWebView*)> manager;    // of the tab of the view
    std::function<std::string(WebKitWebView*)> asked;                    // the address the tab itself was told to load
    std::function<void(WebKitWebView*)> stayed;                          // a step was held back: show the page's address
    std::function<void(WebKitWebView*)> stepping;                        // the browser reloads or walks its history
    std::function<void(WebKitWebView*, const std::string&)> load;
};
inline Host& host() {
    static Host h;
    return h;
}

using Done = std::function<void(bool)>;

namespace detail {

inline constexpr const char* kTab = "pw-pdf";        // on a content manager: its Tab
inline constexpr const char* kPass = "pw-pdf-pass";  // on a view: "leave without saving" was chosen
inline constexpr const char* kDownload = "pw-pdf-download";
inline constexpr guint kSaveLimitMs = 30 * 1000;

struct Tab {
    std::string token;
    pdf_tools::State state;
    std::vector<Done> waiting;  // of the save that runs
    bool saving = false, taken = false;  // taken: its download has begun
    std::uint64_t save_number = 0;
};

struct Download {
    std::uint64_t tab = 0, save_number = 0;  // 0: not of a save of ours (the viewer's own button)
    bool ended = false, counted = false;
};

inline Tab* of_manager(WebKitUserContentManager* manager) {
    return manager ? static_cast<Tab*>(g_object_get_data(manager, kTab)) : nullptr;
}
inline Tab* of_view(WebKitWebView* view) {
    return view && host().manager ? of_manager(host().manager(view)) : nullptr;
}

inline std::string new_token() {
    unsigned char bytes[16];
    if (!platform::secure_random_bytes(bytes, sizeof bytes)) return {};
    std::string out;
    for (const unsigned char b : bytes) {
        out += "0123456789abcdef"[b >> 4];
        out += "0123456789abcdef"[b & 15];
    }
    return out;
}

inline void idle(std::function<void()> fn) {
    struct Later { std::shared_ptr<std::atomic<bool>> alive; std::function<void()> fn; };
    g_timeout_add(0, +[](gpointer d) -> gboolean {
        std::unique_ptr<Later> l(static_cast<Later*>(d));
        if (l->alive && l->alive->load()) l->fn();
        return 0;
    }, new Later{app_alive_flag(), std::move(fn)});
}

// Every waiting caller hears the result once, from an idle.
inline void save_over(Tab& t, bool ok) {
    t.saving = t.taken = false;
    std::vector<Done> done = std::move(t.waiting);
    t.waiting.clear();
    for (Done& d : done)
        if (d) idle([d = std::move(d), ok] { d(ok); });
}

}  // namespace detail

// The script, for the content manager of a tab. The token stays with the manager and never changes.
inline void add_script(WebKitUserContentManager* manager, bool private_tab) {
    if (!manager) return;
    detail::Tab* t = detail::of_manager(manager);
    if (!t) {
        t = new detail::Tab;
        t->token = detail::new_token();
        g_object_set_data_full(manager, detail::kTab, t, +[](gpointer p) { delete static_cast<detail::Tab*>(p); });
    }
    const std::string js = pdf_tools::script(t->token, private_tab);
    if (js.empty() || script_set::collect({js, true, false, {}, {}, {}})) return;
    WebKitUserScript* script = webkit_user_script_new(js.c_str(), WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
                                                      WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, nullptr, nullptr);
    webkit_user_content_manager_add_script(manager, script);
    webkit_user_script_unref(script);
}

// What the server said the tab's page is. A page cannot fake it.
inline bool is_pdf(WebKitWebView* view) {
    WebKitWebResource* resource = view ? webkit_web_view_get_main_resource(view) : nullptr;
    WebKitURIResponse* response = resource ? webkit_web_resource_get_response(resource) : nullptr;
    const gchar* type = response ? webkit_uri_response_get_mime_type(response) : nullptr;
    return type && std::strcmp(type, "application/pdf") == 0;
}

inline void on_message(WebKitWebView* view, WebKitUserContentManager* manager, const std::string& msg) {
    detail::Tab* t = detail::of_manager(manager);
    if (!t || !is_pdf(view)) return;
    const pdf_tools::Message m = pdf_tools::read_message(msg, t->token);
    if (m.word == pdf_tools::Word::Tools) t->state.tools = m.tools;
    else t->state.on_word(m.word);
}

inline bool unsaved(WebKitWebView* view) {
    const detail::Tab* t = detail::of_view(view);
    return t && is_pdf(view) && t->state.unsaved();
}
inline std::vector<std::string> tools(WebKitWebView* view) {
    const detail::Tab* t = detail::of_view(view);
    return t && is_pdf(view) ? t->state.tools : std::vector<std::string>();
}
inline void run(WebKitWebView* view, const std::string& tool) {
    const detail::Tab* t = detail::of_view(view);
    if (!t || !is_pdf(view)) return;
    const std::string js = pdf_tools::command_js(t->token, tool);
    if (!js.empty())
        webkit_web_view_evaluate_javascript(view, js.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
}

// The name of the file in the tab; the server's only when its answer names one.
inline std::string file_name(WebKitWebView* view, bool edited) {
    WebKitWebResource* resource = view ? webkit_web_view_get_main_resource(view) : nullptr;
    WebKitURIResponse* response = resource ? webkit_web_resource_get_response(resource) : nullptr;
    std::string offered;
    SoupMessageHeaders* headers = response ? webkit_uri_response_get_http_headers(response) : nullptr;
    const char* disposition = headers ? soup_message_headers_get_one(headers, "Content-Disposition") : nullptr;
    if (disposition && std::string(disposition).find("filename") != std::string::npos)
        if (const gchar* name = webkit_uri_response_get_suggested_filename(response)) offered = name;
    const gchar* uri = view ? webkit_web_view_get_uri(view) : nullptr;
    return pdf_tools::file_name(uri ? uri : "", offered, edited);
}

// Saves the PDF with its entries. One at a time for a tab; `done` comes once, later.
inline void save(WebKitWebView* view, Done done) {
    detail::Tab* t = detail::of_view(view);
    if (!t || !is_pdf(view)) {
        if (done) detail::idle([done] { done(false); });
        return;
    }
    t->waiting.push_back(std::move(done));
    if (t->saving) return;
    t->saving = true;
    t->taken = false;
    const std::uint64_t number = ++t->save_number, id = host().tab_id(view);
    t->state.save_started();
    run(view, "save");
    struct Limit { std::shared_ptr<std::atomic<bool>> alive; std::uint64_t tab, number; };
    g_timeout_add(detail::kSaveLimitMs, +[](gpointer d) -> gboolean {
        std::unique_ptr<Limit> l(static_cast<Limit*>(d));
        if (!l->alive || !l->alive->load()) return 0;
        detail::Tab* still = detail::of_view(host().view(l->tab));
        if (still && still->saving && !still->taken && still->save_number == l->number) {
            still->state.save_finished(false);
            detail::save_over(*still, false);
        }
        return 0;
    }, new Limit{app_alive_flag(), id, number});
}

// ==================== DOWNLOADS ====================
inline void download_started(WebKitDownload* download) {
    WebKitWebView* view = webkit_download_get_web_view(download);
    const std::uint64_t id = view ? host().tab_id(view) : 0;
    if (!id || !is_pdf(view)) return;
    WebKitURIRequest* request = webkit_download_get_request(download);
    const gchar* uri = request ? webkit_uri_request_get_uri(request) : nullptr;
    detail::Tab* t = detail::of_view(view);
    if (!t || !uri || !pdf_tools::is_viewer_blob(uri)) return;
    auto* noted = new detail::Download;
    noted->tab = id;
    if (t->saving && !t->taken) {
        t->taken = true;
        noted->save_number = t->save_number;
    }
    g_object_set_data_full(download, detail::kDownload, noted, +[](gpointer p) { delete static_cast<detail::Download*>(p); });
}

// The name for decide-destination; "" leaves the suggested one.
inline std::string destination_name(WebKitDownload* download, const char* suggested) {
    const auto* d = static_cast<const detail::Download*>(g_object_get_data(download, detail::kDownload));
    if (!d || !suggested || std::strcmp(suggested, "document.pdf") != 0) return {};
    WebKitWebView* view = host().view(d->tab);
    const detail::Tab* t = detail::of_view(view);
    return t ? file_name(view, t->state.has_entries()) : std::string();
}

// The first call for a download counts.
inline void download_ended(WebKitDownload* download, bool ok) {
    auto* d = static_cast<detail::Download*>(g_object_get_data(download, detail::kDownload));
    if (!d || d->ended) return;
    d->ended = true;
    detail::Tab* t = detail::of_view(host().view(d->tab));
    if (!t) return;
    const bool ours = d->save_number && t->saving && t->save_number == d->save_number;
    if (d->save_number && !ours) return;  // of a page that is gone, or given up
    d->counted = t->state.save_finished(ok);
    if (ours) detail::save_over(*t, d->counted);
}

// A finished download that holds the PDF with its entries.
inline bool is_pdf_save(WebKitDownload* download) {
    const auto* d = static_cast<const detail::Download*>(g_object_get_data(download, detail::kDownload));
    return d && d->counted;
}

// ==================== LEAVING THE PAGE ====================
namespace detail {

struct Step {
    WebKitNavigationType type;
    std::string address;
};

inline void again(WebKitWebView* view, const Step& step) {
    if (step.type == WEBKIT_NAVIGATION_TYPE_RELOAD) {
        host().stepping(view);
        webkit_web_view_reload(view);
        return;
    }
    if (step.type == WEBKIT_NAVIGATION_TYPE_BACK_FORWARD)
        if (WebKitBackForwardList* list = webkit_web_view_get_back_forward_list(view))
            for (int n = 1; n < 200; ++n) {  // the nearest one with that address, both ways
                WebKitBackForwardListItem* items[] = {webkit_back_forward_list_get_nth_item(list, -n),
                                                      webkit_back_forward_list_get_nth_item(list, n)};
                if (!items[0] && !items[1]) break;
                for (WebKitBackForwardListItem* item : items) {
                    const gchar* uri = item ? webkit_back_forward_list_item_get_uri(item) : nullptr;
                    if (!uri || step.address != uri) continue;
                    host().stepping(view);
                    webkit_web_view_go_to_back_forward_list_item(view, item);
                    return;
                }
            }
    host().load(view, step.address);
}

inline void leave(WebKitWebView* view, const Step& step) {
    g_object_set_data(view, kPass, view);
    again(view, step);
}

// The question about the entries of a tab; `saved` after "Save" that worked, `left` after "Leave without saving".
inline void question(std::uint64_t id, std::function<void()> saved, std::function<void()> left) {
    WebKitWebView* view = host().view(id);
    if (!view || close_question_gtk::pending(id) || !unsaved(view)) return;
    close_question_gtk::show_pdf_box(id, view, pdf_tools::short_file_name(file_name(view, false)), false, {
        [id, saved] {
            WebKitWebView* v = host().view(id);
            if (!v) return;
            save(v, [id, saved](bool ok) {
                if (!close_question_gtk::pdf_box_open(id)) return;  // the page or the question is gone
                if (!ok) { close_question_gtk::pdf_box_failed(id); return; }
                close_question_gtk::pdf_box_done(id);
                if (host().view(id)) saved();
            });
        },
        [id, left] { if (host().view(id)) left(); },
        [] {}});
}

inline void ask(std::uint64_t id, const Step& step) {
    question(id, [id, step] { if (WebKitWebView* v = host().view(id)) again(v, step); },
             [id, step] { if (WebKitWebView* v = host().view(id)) leave(v, step); });
}

// A step that does not take the PDF off the tab.
inline bool stays_here(WebKitWebView* view, WebKitNavigationType type, const std::string& to) {
    if (pdf_tools::is_viewer_blob(to) || to.rfind("webkit-pdfjs-viewer:", 0) == 0) return true;
    if (to == "about:blank") return host().asked(view) != to;  // of a frame, not what the tab was told to load
    const std::size_t hash = to.find('#');
    if (hash == std::string::npos || type == WEBKIT_NAVIGATION_TYPE_RELOAD) return false;
    const std::string here = committed_uri(view);
    return to.compare(0, hash, here, 0, here.find('#')) == 0;
}

inline gboolean on_policy(WebKitWebView* view, WebKitPolicyDecision* decision, WebKitPolicyDecisionType type, gpointer) {
    if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION || g_object_get_data(view, kPass) || !unsaved(view)) return 0;
    WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(
        reinterpret_cast<WebKitNavigationPolicyDecision*>(decision));
    WebKitURIRequest* request = action ? webkit_navigation_action_get_request(action) : nullptr;
    const gchar* uri = request ? webkit_uri_request_get_uri(request) : nullptr;
    if (!uri) return 0;
    const Step step{webkit_navigation_action_get_navigation_type(action), uri};
    if (stays_here(view, step.type, step.address)) return 0;
    webkit_policy_decision_ignore(decision);
    host().stayed(view);
    const std::uint64_t id = host().tab_id(view);
    if (id) idle([id, step] { ask(id, step); });  // not inside the engine's signal
    return 1;
}

inline void on_load(WebKitWebView* view, WebKitLoadEvent event, gpointer) {
    // The pass ends with the step it was given for, also one that became no new page.
    if (event == WEBKIT_LOAD_COMMITTED || event == WEBKIT_LOAD_FINISHED) g_object_set_data(view, kPass, nullptr);
    if (event != WEBKIT_LOAD_COMMITTED) return;
    if (Tab* t = of_view(view)) {
        t->state.reset();
        save_over(*t, false);
    }
}

inline void on_ended(WebKitWebView* view, gint, gpointer) {
    if (Tab* t = of_view(view)) {
        t->state.reset();
        save_over(*t, false);
    }
}

}  // namespace detail

// "Leave without saving" was answered elsewhere: the next step of this view is not asked about.
inline void allow(WebKitWebView* view) {
    if (view) g_object_set_data(view, detail::kPass, view);
}

inline bool allowed(WebKitWebView* view) { return view && g_object_get_data(view, detail::kPass); }

// For a step the engine does not announce (an own page in place of the PDF, a new view for the tab). True: it is held
// back and nothing of the tab may change; `go` runs later if the answer lets the step happen.
inline bool hold(WebKitWebView* view, std::function<void(std::uint64_t)> go) {
    if (!view || g_object_get_data(view, detail::kPass) || !unsaved(view)) return false;
    host().stayed(view);
    const std::uint64_t id = host().tab_id(view);
    if (!id || close_question_gtk::pending(id)) return true;
    detail::idle([id, go = std::move(go)] {
        auto run_go = [id, go] {
            go(id);
            // A step that loaded nothing must not leave the pass behind (a load ends it in on_load).
            WebKitWebView* now = host().view(id);
            if (now && !webkit_web_view_is_loading(now)) g_object_set_data(now, detail::kPass, nullptr);
        };
        detail::question(id, run_go, [id, run_go] {
            allow(host().view(id));
            run_go();
        });
    });
    return true;
}

// Once per tab view, before the window's own "decide-policy" handler is connected.
inline void attach(WebKitWebView* view) {
    horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(detail::on_load), nullptr);
    horeyeus_signal_connect(view, "web-process-terminated", reinterpret_cast<GCallback>(detail::on_ended), nullptr);
    horeyeus_signal_connect(view, "decide-policy", reinterpret_cast<GCallback>(detail::on_policy), nullptr);
}

}  // namespace horeyeus::gtk_pdf_tools
