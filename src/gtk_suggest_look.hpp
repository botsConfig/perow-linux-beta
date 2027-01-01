// The icon of a row in the address bar's list (Linux). Only what the favicon database already has: asking it
// loads nothing from the network.
#pragma once

#include "gtk_suggest_look_api.hpp"

#include "app_alive.hpp"
#include "gtk_icons.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <utility>

namespace horeyeus::gtk_suggest_look {
namespace detail {

inline constexpr int kMaxAsked = 12;    // questions for one list
inline constexpr size_t kMaxKept = 200;  // addresses

using Key = std::pair<WebKitFaviconDatabase*, std::string>;

// Icons the database has given, the oldest dropped first. A miss is not kept: a page gets its icon once opened.
struct Kept {
    std::map<Key, cairo_surface_t*> icons;
    std::deque<Key> order;
};

inline Kept& kept() {
    static Kept k;
    return k;
}

// Takes over the caller's reference to `surface`.
inline void keep(const Key& key, cairo_surface_t* surface) {
    Kept& k = kept();
    const auto [it, fresh] = k.icons.try_emplace(key, surface);
    if (!fresh) {
        cairo_surface_destroy(it->second);
        it->second = surface;
        return;
    }
    k.order.push_back(key);
    while (k.order.size() > kMaxKept) {
        const auto old = k.icons.find(k.order.front());
        cairo_surface_destroy(old->second);
        k.icons.erase(old);
        k.order.pop_front();
    }
}

// Puts the website's picture, `px` wide and sharp on a scaled screen, where the globe was.
inline void show_picture(GtkWidget* holder, cairo_surface_t* from, int px) {
    const int w = cairo_image_surface_get_width(from), h = cairo_image_surface_get_height(from);
    if (w <= 0 || h <= 0 || px <= 0) return;
    const int factor = std::max(1, gtk_widget_get_scale_factor(holder));
    const int side = px * factor;
    const double k = std::min(static_cast<double>(side) / w, static_cast<double>(side) / h);
    cairo_surface_t* scaled = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, side, side);
    cairo_t* cr = cairo_create(scaled);
    cairo_translate(cr, (side - w * k) / 2.0, (side - h * k) / 2.0);
    cairo_scale(cr, k, k);
    cairo_set_source_surface(cr, from, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_set_device_scale(scaled, factor, factor);
    GtkWidget* image = gtk_image_new_from_surface(scaled);
    cairo_surface_destroy(scaled);  // the image keeps its own reference
    GList* old = gtk_container_get_children(reinterpret_cast<GtkContainer*>(holder));
    for (GList* l = old; l; l = l->next) gtk_widget_destroy(static_cast<GtkWidget*>(l->data));
    g_list_free(old);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(holder), image, 1, 1, 0);
    gtk_widget_show(image);
}

struct Ask {
    GtkWidget* holder;  // one reference held until the answer
    Key key;
    int px;
};

inline void on_answer(GObject* source, GAsyncResult* result, gpointer data) {
    const std::unique_ptr<Ask> ask(static_cast<Ask*>(data));
    GError* err = nullptr;
    cairo_surface_t* surface = webkit_favicon_database_get_favicon_finish(
        reinterpret_cast<WebKitFaviconDatabase*>(source), result, &err);
    if (err) g_error_free(err);
    if (surface) {
        // A row that was rebuilt in the meantime has no parent any more.
        if (app_alive_flag() && app_alive_flag()->load() && gtk_widget_get_parent(ask->holder))
            show_picture(ask->holder, surface, ask->px);
        keep(ask->key, surface);
    }
    g_object_unref(ask->holder);
}

// One more question, unless this list has had its share. A list is built in one go, so the count starts again
// when the main loop is next idle.
inline bool may_ask() {
    static int asked = 0;
    if (asked == 0) g_idle_add(+[](gpointer d) -> gboolean { *static_cast<int*>(d) = 0; return 0; }, &asked);
    if (asked >= kMaxAsked) return false;
    ++asked;
    return true;
}

}  // namespace detail

inline GtkWidget* icon(WebKitFaviconDatabase* icons, const std::string& url, int px) {
    GtkWidget* holder = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(holder, px, px);  // the same for the globe and the picture
    gtk_widget_set_halign(holder, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(holder, GTK_ALIGN_CENTER);
    GtkWidget* globe = gtk_icons::make("globe", false, px);
    gtk_style_context_add_class(gtk_widget_get_style_context(globe), "icon-sm");  // accent on the chosen row
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(holder), globe, 1, 1, 0);
    if (!icons || url.empty()) return holder;
    const detail::Key key{icons, url};
    const auto found = detail::kept().icons.find(key);
    if (found != detail::kept().icons.end()) {
        detail::show_picture(holder, found->second, px);
    } else if (detail::may_ask()) {
        g_object_ref(holder);
        webkit_favicon_database_get_favicon(icons, url.c_str(), nullptr, detail::on_answer,
                                            new detail::Ask{holder, key, px});
    }
    return holder;
}

}  // namespace horeyeus::gtk_suggest_look
