#pragma once
// Site icons, bookmark labels and palette rows of the Linux window. Included by browser_ui.cpp only.

#include "bookmarks.hpp"
#include "browser_ui.hpp"
#include "favicon_cache.hpp"
#include "gtk_icons.hpp"
#include "gtk_webkit_abi.hpp"
#include "history_suggest.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace horeyeus {

// The cached icon of `host` as an image widget `side` px wide, or nullptr when there is none (or it cannot be read).
inline GtkWidget* favicon_image(const std::string& root, const std::string& host, int side) {
    if (!favicon_cache::has(root, host)) return nullptr;
    GError* err = nullptr;
    GdkPixbuf* pb = gdk_pixbuf_new_from_file_at_scale(favicon_cache::path_for(root, host).string().c_str(), side, side, 1, &err);
    if (err) g_error_free(err);
    if (!pb) return nullptr;
    GtkWidget* img = gtk_image_new_from_pixbuf(pb);
    g_object_unref(pb);  // the image keeps its own reference
    return img;
}

// Decodes downloaded icon bytes with GdkPixbuf (ICO, PNG, JPEG, GIF; SVG only if a loader exists), scales to at most
// 128 px and writes a PNG. False when the bytes are not an image GdkPixbuf can read.
static bool icon_bytes_to_png(const std::string& bytes, const std::string& out_path) {
    if (bytes.empty()) return false;
    GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
    if (!loader) return false;
    GError* err = nullptr;
    bool ok = gdk_pixbuf_loader_write(loader, reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size(), &err) != 0;
    if (err) { g_error_free(err); err = nullptr; }
    if (gdk_pixbuf_loader_close(loader, &err) == 0) ok = false;
    if (err) { g_error_free(err); err = nullptr; }
    GdkPixbuf* pb = ok ? gdk_pixbuf_loader_get_pixbuf(loader) : nullptr;  // borrowed
    if (pb) {
        const int w = gdk_pixbuf_get_width(pb), h = gdk_pixbuf_get_height(pb);
        constexpr int kMaxSide = 128;  // an icon, not a picture
        GdkPixbuf* small = nullptr;
        if (w > 0 && h > 0 && std::max(w, h) > kMaxSide) {
            const double k = static_cast<double>(kMaxSide) / std::max(w, h);
            small = gdk_pixbuf_scale_simple(pb, std::max(1, static_cast<int>(std::lround(w * k))),
                                            std::max(1, static_cast<int>(std::lround(h * k))), GDK_INTERP_BILINEAR);
        }
        GdkPixbuf* use = small ? small : pb;
        ok = w > 0 && h > 0 && use && gdk_pixbuf_save(use, out_path.c_str(), "png", &err, nullptr) != 0;
        if (err) g_error_free(err);
        if (small) g_object_unref(small);
    } else {
        ok = false;
    }
    g_object_unref(loader);
    return ok;
}

// 16 px icon of a bookmark: its cached site icon, else the globe.
static GtkWidget* bm_icon(const std::string& root, const std::string& url, int side) {
    GtkWidget* ic = favicon_image(root, favicon_cache::host_of(url), side);
    if (ic) return ic;
    ic = gtk_icons::make("globe", false, side);
    gtk_style_context_remove_class(gtk_widget_get_style_context(ic), "icon");  // its CSS size would override `side`
    return ic;
}

inline std::string bm_title(const PageBookmark& b) {
    if (!b.title.empty()) return b.title;
    const std::string host = favicon_cache::host_of(b.url);
    return host.empty() ? b.url : host;
}

// Icon of a browser action in the palette; unknown ids get the generic "terminal" glyph.
inline const char* palette_action_icon(const std::string& id) {
    static const std::map<std::string, const char*> icons = {
        {"tab_switcher", "layout-grid"}, {"new_tab", "plus"}, {"new_window", "plus"}, {"move_tab_right", "arrow-right"}, {"move_tab_left", "arrow-left"},
        {"new_iso_tab", "shield"}, {"new_tor_tab", "globe"},
        {"reopen_tab", "rotate-cw"}, {"reopen_window", "rotate-cw"}, {"close_tab", "x"}, {"next_tab", "arrow-right"}, {"prev_tab", "arrow-left"},
        {"focus_url", "search"}, {"reload", "rotate-cw"}, {"back", "arrow-left"}, {"forward", "arrow-right"},
        {"find", "search"}, {"find_next", "search"}, {"find_prev", "search"}, {"bookmark", "bookmark"}, {"downloads", "download"}, {"clear_data", "trash"}, {"view_source", "code"}, {"history", "clock"}, {"sign_in", "key"},
        {"mute", "volume-x"}, {"print", "printer"}, {"settings", "sliders"}, {"menu", "ellipsis-vertical"},
        {"split", "layout-grid"}, {"ai_panel", "sparkles"}, {"side_panel", "panel"}, {"zoom_in", "zoom-in"}, {"zoom_out", "zoom-in"}, {"zoom_reset", "zoom-in"},
        {"fullscreen", "layout-grid"}, {"devtools", "terminal"}, {"home", "house"}, {"open_file", "file-text"},
        {"duplicate_tab", "copy"}, {"close_other_tabs", "x"}, {"close_tabs_right", "x"}, {"tabs_page", "layout-grid"},
        {"recently_closed", "clock"}, {"reader", "book-open"}, {"page_info", "shield"}, {"copy_address", "copy"},
        {"copy_clean_address", "copy"}, {"bookmarks_page", "bookmark"}, {"reading_list", "book-open"}, {"notes", "file-text"},
        {"video_corner", "play"}, {"scroll_top", "file-text"}, {"scroll_bottom", "file-text"}, {"selection_tools", "file-text"}};
    auto it = icons.find(id);
    return it == icons.end() ? "terminal" : it->second;
}

// The website icon of a tab at 18px, or nullptr when the tab has none (the caller then uses the globe).
inline GtkWidget* palette_favicon(const BrowserTab* tab, GtkWidget* scale_ref) {
    if (!tab || !tab->web_view || tab->icon_host.empty()) return nullptr;
    cairo_surface_t* src = webkit_web_view_get_favicon(tab->web_view);  // WebKit's: never destroyed here
    const int w = src ? cairo_image_surface_get_width(src) : 0, h = src ? cairo_image_surface_get_height(src) : 0;
    if (w <= 0 || h <= 0) return nullptr;
    const int factor = std::max(1, static_cast<int>(gtk_widget_get_scale_factor(scale_ref)));
    const int side = 18 * factor;
    const double k = static_cast<double>(side) / std::max(w, h);
    cairo_surface_t* out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, side, side);
    cairo_t* cr = cairo_create(out);
    cairo_translate(cr, (side - w * k) / 2.0, (side - h * k) / 2.0);
    cairo_scale(cr, k, k);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_set_device_scale(out, factor, factor);
    GtkWidget* image = gtk_image_new();
    gtk_image_set_from_surface(reinterpret_cast<GtkImage*>(image), out);
    cairo_surface_destroy(out);
    return image;
}

// Address as shown in the list: no scheme, no "www.", no trailing slash (same as the address-bar suggestions).
static std::string palette_pretty_url(const std::string& url) {
    if (!is_history_web_url(url)) return url;
    std::string t = suggest_url_key(url);
    if (!t.empty() && t.back() == '/') t.pop_back();
    return t.empty() ? url : t;
}

}  // namespace horeyeus
