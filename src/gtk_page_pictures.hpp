#pragma once
// Linux side of "Pictures on this page": opens the panel in its own script world, takes what it sends and saves the ticked
// pictures through the tab's own downloads, one after the other. Included by browser_ui.cpp only.

#include "app_alive.hpp"
#include "gtk_webkit_abi.hpp"
#include "page_pictures.hpp"
#include "ui_i18n.hpp"
#include "ui_sugg.hpp"  // sugg_safe_download_path

#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus {

// What the browser lends the panel.
struct PictureHost {
    std::function<bool(WebKitWebView*)> alive;  // the view still belongs to a tab that may be offered this (not goudp)
    std::function<void(const std::string&)> toast, copy;
};

struct PictureBatch {
    WebKitWebView* view = nullptr;
    PictureHost host;
    std::vector<Picked> items;
    size_t next = 0;
    std::filesystem::path folder;  // the folder chosen for the first file, when the browser asks where to save
    bool refused = false;          // the folder question was cancelled
};

struct PictureDownload {
    std::shared_ptr<PictureBatch> batch;
    std::string name;
};

inline std::map<WebKitDownload*, PictureDownload>& picture_downloads() {
    static std::map<WebKitDownload*, PictureDownload> m;
    return m;
}

static void picture_save_next(const std::shared_ptr<PictureBatch>& batch) {
    struct Ctx { std::shared_ptr<std::atomic<bool>> alive; };
    while (batch->next < batch->items.size() && batch->host.alive(batch->view)) {
        const Picked p = batch->items[batch->next++];
        WebKitDownload* dl = webkit_web_view_download_uri(batch->view, p.url.c_str());
        if (!dl) continue;
        picture_downloads()[dl] = {batch, p.name};  // before "decide-destination": that comes back from the network later
        g_signal_connect_data(dl, "finished", reinterpret_cast<GCallback>(+[](WebKitDownload* d, gpointer data) {
            auto* c = static_cast<Ctx*>(data);
            if (!c->alive || !c->alive->load()) return;
            const auto it = picture_downloads().find(d);
            if (it == picture_downloads().end()) return;
            const std::shared_ptr<PictureBatch> b = it->second.batch;
            picture_downloads().erase(it);
            g_object_unref(d);  // the reference webkit_web_view_download_uri gave; the signal holds its own
            if (b->refused) b->host.toast("Nothing was saved.");
            else picture_save_next(b);
        }), new Ctx{app_alive_flag()}, +[](gpointer d, void*) { delete static_cast<Ctx*>(d); }, 0);
        return;
    }
}

// The three hooks of on_download_started. For a download that is not one of the panel's they do nothing.
// Puts the picture's own file name into `dest` (a free path: nothing is overwritten) and, once a folder was chosen for the
// batch, that folder, with `ask` off.
static bool picture_destination(WebKitDownload* dl, std::filesystem::path& dest, bool& ask) {
    const auto it = picture_downloads().find(dl);
    if (it == picture_downloads().end()) return false;
    std::string mime;
    if (WebKitURIResponse* resp = webkit_download_get_response(dl))
        if (const gchar* m = webkit_uri_response_get_mime_type(resp)) mime = m;
    const std::filesystem::path& folder = it->second.batch->folder;
    if (!folder.empty()) ask = false;
    dest = sugg_safe_download_path(folder.empty() ? dest.parent_path() : folder, page_pictures::final_name(it->second.name, mime));
    return true;
}

static void picture_folder_chosen(WebKitDownload* dl, const std::filesystem::path& folder) {
    const auto it = picture_downloads().find(dl);
    if (it != picture_downloads().end()) it->second.batch->folder = folder;
}

static void picture_folder_refused(WebKitDownload* dl) {
    const auto it = picture_downloads().find(dl);
    if (it != picture_downloads().end()) it->second.batch->refused = true;
}

// Shows the panel over the page of `view`. The message handler lives in the pictures world only, so the page's own
// scripts cannot post to it; it is added to a tab's content manager the first time the panel is opened there.
static void picture_panel_open(WebKitWebView* view, WebKitUserContentManager* ucm, const ThemePalette& pal, PictureHost host) {
    if (!view || !ucm) return;
    struct Ctx {
        std::shared_ptr<std::atomic<bool>> alive;
        WebKitWebView* view = nullptr;
        PictureHost host;
    };
    auto* ctx = static_cast<Ctx*>(g_object_get_data(ucm, "pw-pictures"));
    if (!ctx) {
        ctx = new Ctx{app_alive_flag(), nullptr, {}};
        g_object_set_data(ucm, "pw-pictures", ctx);
        webkit_user_content_manager_register_script_message_handler_in_world(ucm, page_pictures::kWorld, page_pictures::kWorld);
        const std::string signal = std::string("script-message-received::") + page_pictures::kWorld;
        g_signal_connect_data(ucm, signal.c_str(),
            reinterpret_cast<GCallback>(+[](WebKitUserContentManager*, WebKitJavascriptResult* res, gpointer d) {
                auto* c = static_cast<Ctx*>(d);
                if (!res || !c->alive || !c->alive->load() || !c->host.alive(c->view)) return;
                JSCValue* val = webkit_javascript_result_get_js_value(res);
                if (!val || !jsc_value_is_string(val)) return;
                gchar* s = jsc_value_to_string(val);
                const std::string msg = s ? s : "";
                if (s) g_free(s);
                page_pictures::Request r = page_pictures::parse_request(msg);
                if (r.action == "copy") {
                    if (!r.items.empty()) c->host.copy(page_pictures::copy_lines(r.items));
                    c->host.toast(page_pictures::copied_text(r.items.size()));
                } else if (r.action == "save") {
                    c->host.toast(page_pictures::saving_text(r.items.size(), r.left_out));
                    auto batch = std::make_shared<PictureBatch>();
                    batch->view = c->view;
                    batch->host = c->host;
                    batch->items = std::move(r.items);
                    picture_save_next(batch);
                }
            }), ctx, +[](gpointer d, void*) { delete static_cast<Ctx*>(d); }, 0);
    }
    ctx->view = view;
    ctx->host = std::move(host);
    gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(view));  // the keys go to the panel
    const std::string lang = ui_i18n::ui_language_source() ? *ui_i18n::ui_language_source() : "en";
    webkit_web_view_evaluate_javascript(view, panel_script(pal, lang).c_str(), -1, page_pictures::kWorld, nullptr, nullptr, nullptr, nullptr);
}

}  // namespace horeyeus
