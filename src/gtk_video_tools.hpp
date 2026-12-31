#pragma once
// The video tools of the Linux window. Included by browser_ui.cpp only.

#include "app_alive.hpp"
#include "gtk_webkit_abi.hpp"
#include "port_common.hpp"
#include "video_tools.hpp"

#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <dlfcn.h>

namespace horeyeus::video_tools {

using Say = std::function<void(const std::string&)>;

// Set on a view whose video fills the tab, so that Escape knows there is something to take back.
inline constexpr const char* kFilledMark = "pw-video-fill";

inline void forget(WebKitWebView* view) { g_object_set_data(view, kFilledMark, nullptr); }

// WebKit throws a named script world away, with everything a script left in it, once nothing holds it. A message
// handler (never used; page scripts cannot reach it) holds the world for as long as the tab lives.
inline void keep_world(WebKitWebView* view) {
    using ManagerFn = WebKitUserContentManager* (*)(WebKitWebView*);
    using RegisterFn = gboolean (*)(WebKitUserContentManager*, const gchar*, const gchar*);
    static const auto manager_of = reinterpret_cast<ManagerFn>(dlsym(RTLD_DEFAULT, "webkit_web_view_get_user_content_manager"));
    static const auto add = reinterpret_cast<RegisterFn>(
        dlsym(RTLD_DEFAULT, "webkit_user_content_manager_register_script_message_handler_in_world"));
    if (!manager_of || !add) return;
    WebKitUserContentManager* manager = manager_of(view);
    if (!manager || g_object_get_data(manager, "pw-video-world")) return;
    add(manager, "perowVideo", kWorld);
    g_object_set_data(manager, "pw-video-world", manager);
}

// Runs one script of this part in its own world. `done` is not called after the app is gone.
inline void evaluate(WebKitWebView* view, const std::string& script, std::function<void(WebKitWebView*, const std::string&)> done) {
    struct Ctx { std::shared_ptr<std::atomic<bool>> alive; std::function<void(WebKitWebView*, const std::string&)> done; };
    keep_world(view);
    webkit_web_view_evaluate_javascript(
        view, script.c_str(), -1, kWorld, nullptr, nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer data) {
            std::unique_ptr<Ctx> ctx(static_cast<Ctx*>(data));
            auto* v = reinterpret_cast<WebKitWebView*>(src);
            GError* err = nullptr;
            JSCValue* value = webkit_web_view_evaluate_javascript_finish(v, res, &err);
            if (err) g_error_free(err);
            std::string code;
            if (value && jsc_value_is_string(value)) {
                if (gchar* s = jsc_value_to_string(value)) { code = s; g_free(s); }
            }
            if (value) g_object_unref(value);
            if (ctx->alive && ctx->alive->load()) ctx->done(v, code);
        },
        new Ctx{app_alive_flag(), std::move(done)});
}

// Escape: true when the video of this view filled the tab and is now put back.
inline bool leave(WebKitWebView* view) {
    if (!view || !g_object_get_data(view, kFilledMark)) return false;
    forget(view);
    evaluate(view, unfill_script(), [](WebKitWebView*, const std::string&) {});
    return true;
}

inline std::filesystem::path picture_path(const std::filesystem::path& folder, const std::string& page_url) {
    std::tm when{};
    platform::local_time_safe(std::time(nullptr), when);
    return port::unique_download_path(folder, port::screenshot_file_name(page_url, when));
}

// The picture from the screen, for a video the site does not let a script read.
inline void save_from_screen(WebKitWebView* view, const Rect& rect, int view_width, const std::filesystem::path& folder,
                             const std::string& page_url, const Say& say) {
    struct Ctx {
        std::shared_ptr<std::atomic<bool>> alive;
        Rect rect;
        int view_width;
        std::filesystem::path folder;
        std::string url;
        Say say;
    };
    webkit_web_view_get_snapshot(
        view, WEBKIT_SNAPSHOT_REGION_VISIBLE, WEBKIT_SNAPSHOT_OPTIONS_NONE, nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer data) {
            std::unique_ptr<Ctx> ctx(static_cast<Ctx*>(data));
            GError* err = nullptr;
            cairo_surface_t* shot = webkit_web_view_get_snapshot_finish(reinterpret_cast<WebKitWebView*>(src), res, &err);
            if (err) g_error_free(err);
            if (!ctx->alive || !ctx->alive->load()) {
                if (shot) cairo_surface_destroy(shot);
                return;
            }
            bool saved = false;
            std::filesystem::path dest;
            if (shot) {
                const int width = cairo_image_surface_get_width(shot), height = cairo_image_surface_get_height(shot);
                const Rect cut = crop(ctx->rect, static_cast<double>(width) / ctx->view_width, width, height);
                if (cut.w > 0 && cut.h > 0) {
                    cairo_surface_set_device_scale(shot, 1.0, 1.0);
                    cairo_surface_t* part = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, cut.w, cut.h);
                    cairo_t* cr = cairo_create(part);
                    cairo_set_source_surface(cr, shot, -cut.x, -cut.y);
                    cairo_paint(cr);
                    cairo_destroy(cr);
                    dest = picture_path(ctx->folder, ctx->url);
                    saved = cairo_surface_write_to_png(part, dest.string().c_str()) == 0;
                    cairo_surface_destroy(part);
                }
                cairo_surface_destroy(shot);
            }
            ctx->say(saved ? "Picture saved in the size shown on the page: " + dest.filename().string()
                           : std::string("The picture could not be saved."));
        },
        new Ctx{app_alive_flag(), rect, view_width, folder, page_url, say});
}

inline void save_frame(WebKitWebView* view, const std::filesystem::path& folder, const std::string& page_url, const Say& say) {
    evaluate(view, frame_script(), [folder, page_url, say](WebKitWebView* v, const std::string& code) {
        Rect rect;
        int view_width = 0;
        if (code.rfind("png:", 0) == 0) {
            const std::string bytes = decode_png(code.substr(4));
            bool saved = false;
            std::filesystem::path dest;
            if (!bytes.empty()) {
                dest = picture_path(folder, page_url);
                std::ofstream out(dest, std::ios::binary);
                out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                out.close();
                saved = !out.fail();
            }
            say(saved ? "Picture saved: " + dest.filename().string() : std::string("The picture could not be saved."));
        } else if (parse_screen(code, rect, view_width)) {
            save_from_screen(v, rect, view_width, folder, page_url, say);
        } else {
            say(result_text(code));
        }
    });
}

// The three video actions (keybinds.hpp). `page_url` is empty for a tab that must not get scripts.
inline void run(const std::string& action, WebKitWebView* view, const std::string& page_url, const std::filesystem::path& folder,
                const Say& say) {
    if (!view) return;
    if (!offered(page_url)) { say(result_text("none")); return; }
    if (action == "video_frame") { save_frame(view, folder, page_url, say); return; }
    evaluate(view, action == "video_fill" ? fill_script() : repeat_script(), [say](WebKitWebView* v, const std::string& code) {
        if (code == "filled") g_object_set_data(v, kFilledMark, v);
        else if (code == "unfilled") forget(v);
        const std::string text = result_text(code);
        if (!text.empty()) say(text);
    });
}

}  // namespace horeyeus::video_tools
