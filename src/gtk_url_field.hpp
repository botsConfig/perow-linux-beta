#pragma once
// The address field of the Linux toolbar: one rounded box with [site button][entry][zoom][key][bookmark]. The entry
// keeps its own signals and the keyboard; the box only shows that it has it. The look is in gtk_theme_css.hpp (#url-box).
// Written by roman a. s. arco.

#include "gtk_icons.hpp"
#include "gtk_switch_row.hpp"  // set_name()
#include "gtk_webkit_abi.hpp"
#include "ui_i18n.hpp"
#include "url_field.hpp"

#include <algorithm>
#include <cmath>

namespace horeyeus::gtk_url_field {

struct Field {
    GtkWidget* item = nullptr;    // what stands in the toolbar (an event box, for the pointer)
    GtkWidget* box = nullptr;     // what is drawn
    GtkWidget* site = nullptr;    // the site button
    GtkWidget* icon = nullptr;    // its icon
    GtkWidget* word = nullptr;    // "Not secure"; the label of the caller
    GtkWidget* extras = nullptr;  // zoom and key: they give way together
    GtkWidget* key = nullptr;     // shown only on a page with a saved login
    url_field::Site shown = url_field::Site::OwnPage;
    double scale = 1.0;
    bool refit_waits = false;
};

inline Field& field() {  // there is one address bar per process
    static Field f;
    return f;
}

inline void add_class(GtkWidget* w, const char* name) { gtk_style_context_add_class(gtk_widget_get_style_context(w), name); }
inline void set_class(GtkWidget* w, const char* name, bool on) {
    if (on) add_class(w, name);
    else gtk_style_context_remove_class(gtk_widget_get_style_context(w), name);
}

inline void refit() {
    Field& f = field();
    if (!f.item) return;
    const int width = gtk_widget_get_allocated_width(f.item);
    if (width <= 1) return;  // not laid out yet
    if (url_field::extras_shown(width, f.scale)) gtk_widget_show(f.extras);
    else gtk_widget_hide(f.extras);
    if (url_field::word_shown(f.shown, width, f.scale)) gtk_widget_show(f.word);
    else gtk_widget_hide(f.word);
}

// An address wider than the field shows its beginning while the field has no focus. With a selection nothing moves.
inline void show_start_later(GtkWidget* entry) {
    static bool waits = false;
    if (waits) return;
    waits = true;
    g_idle_add(+[](gpointer p) -> gboolean {
        waits = false;
        auto* e = static_cast<GtkWidget*>(p);
        GtkWidget* top = gtk_widget_get_toplevel(e);
        if (!top || gtk_window_get_focus(reinterpret_cast<GtkWindow*>(top)) == e) return 0;
        auto* text = reinterpret_cast<GtkEditable*>(e);
        gint from = 0, to = 0;
        if (!gtk_editable_get_selection_bounds(text, &from, &to)) gtk_editable_set_position(text, 0);
        return 0;
    }, entry);
}

// Builds the field and gives the toolbar item. `word` is a label, `zoom` and `key` are buttons with their own rules for
// being shown, `bookmark` is the bookmark button; none of them has a parent yet.
inline GtkWidget* make(GtkWidget* entry, GtkWidget* word, GtkWidget* zoom, GtkWidget* key, GtkWidget* bookmark, double ui_scale) {
    Field& f = field();
    f.scale = std::clamp(ui_scale, 0.75, 2.0);
    f.word = word;
    f.key = key;

    f.site = gtk_button_new();
    gtk_widget_set_name(f.site, "sec-badge");
    gtk_widget_set_valign(f.site, GTK_ALIGN_CENTER);
    gtk_widget_set_focus_on_click(f.site, 0);
    GtkWidget* in_site = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_halign(in_site, GTK_ALIGN_CENTER);
    f.icon = gtk_icons::make("sliders", false, 16);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(in_site), f.icon, 0, 0, 0);
    gtk_widget_set_no_show_all(word, 1);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(in_site), word, 0, 0, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(f.site), in_site);

    f.extras = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_valign(f.extras, GTK_ALIGN_CENTER);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(f.extras), zoom, 0, 0, 0);
    gtk_widget_set_no_show_all(key, 1);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(f.extras), key, 0, 0, 0);

    f.box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_name(f.box, "url-box");
    gtk_widget_set_valign(f.box, GTK_ALIGN_CENTER);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(f.box), f.site, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(f.box), entry, 1, 1, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(f.box), f.extras, 0, 0, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(f.box), bookmark, 0, 0, 0);

    f.item = gtk_event_box_new();
    gtk_event_box_set_visible_window(f.item, 0);  // the focus ring is drawn outside the box and must not be cut off
    gtk_widget_set_name(f.item, "url-box-hit");
    gtk_container_add(reinterpret_cast<GtkContainer*>(f.item), f.box);
    gtk_widget_set_size_request(f.item, static_cast<int>(std::lround(url_field::kSmallest * f.scale)), -1);

    horeyeus_signal_connect(entry, "focus-in-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        add_class(field().box, "url-focus");
        return 0;
    }), nullptr);
    horeyeus_signal_connect(entry, "focus-out-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        gtk_style_context_remove_class(gtk_widget_get_style_context(field().box), "url-focus");
        return 0;
    }), nullptr);
    for (const char* ev : {"notify::cursor-position", "notify::scroll-offset"})
        horeyeus_signal_connect(entry, ev, reinterpret_cast<GCallback>(+[](GtkWidget* e, void*, gpointer) {
            show_start_later(e);
        }), nullptr);
    horeyeus_signal_connect(entry, "focus-out-event", reinterpret_cast<GCallback>(+[](GtkWidget* e, GdkEvent*, gpointer) -> gboolean {
        show_start_later(e);
        return 0;
    }), nullptr);
    horeyeus_signal_connect(f.item, "size-allocate", reinterpret_cast<GCallback>(+[](GtkWidget*, void*, gpointer) {
        if (field().refit_waits) return;
        field().refit_waits = true;
        g_idle_add(+[](gpointer) -> gboolean {  // not inside the allocation itself
            field().refit_waits = false;
            refit();
            return 0;
        }, nullptr);
    }), nullptr);
    return f.item;
}

inline void show_site(url_field::Site site) {
    Field& f = field();
    if (!f.site) return;
    f.shown = site;
    gtk_icons::set(f.icon, url_field::icon_of(site));
    set_class(f.site, "url-tor", site == url_field::Site::Tor);
    const std::string name = ui_i18n::say(url_field::name_of(site));
    gtk_widget_set_tooltip_text(f.site, name.c_str());
    switch_row::set_name(f.site, name);
    if (site != url_field::Site::NotSecure) gtk_widget_hide(f.word);
    else gtk_widget_show(f.word);
    refit();
}

inline void show_key(bool on) {
    Field& f = field();
    if (!f.key) return;
    if (on) gtk_widget_show(f.key);
    else gtk_widget_hide(f.key);
}

}  // namespace horeyeus::gtk_url_field
