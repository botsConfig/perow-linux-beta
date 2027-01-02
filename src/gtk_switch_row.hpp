#pragma once
// A row with a name at the left and a switch (36 by 20) at the right. The whole row switches it. It is a toggle
// button, so the keyboard and screen readers have its name and its state. The look is in gtk_theme_css.hpp
// (.switch-line, .switch-track, .switch-knob).
// Written by roman a. s. arco.

#include "gtk_webkit_abi.hpp"

#include <dlfcn.h>
#include <functional>
#include <string>
#include <utility>

namespace horeyeus::switch_row {

inline void set_name(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto rename = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (!accessible || !rename) return;
    if (gpointer a = accessible(widget)) rename(a, name.c_str());
}

namespace detail {

inline void place_knob(GtkWidget* row) {
    auto* knob = static_cast<GtkWidget*>(g_object_get_data(row, "switch-knob"));
    if (!knob) return;
    const bool on = gtk_toggle_button_get_active(reinterpret_cast<GtkToggleButton*>(row));
    gtk_widget_set_halign(knob, on ? GTK_ALIGN_END : GTK_ALIGN_START);
}

struct Changed {
    std::function<void(bool)> fn;
};

inline void on_toggled(GtkToggleButton* button, gpointer data) {
    GtkWidget* row = reinterpret_cast<GtkWidget*>(button);
    place_knob(row);
    if (g_object_get_data(row, "switch-quiet")) return;  // set_on(): the program moved it, not the user
    const std::function<void(bool)> fn = static_cast<Changed*>(data)->fn;  // a copy: fn may destroy the row
    if (fn) fn(gtk_toggle_button_get_active(button) != 0);
}

}  // namespace detail

// `name` is already translated. `changed(on)` is called when the user switches the row. More classes may be added to the
// returned widget; it is packed and shown by the caller.
inline GtkWidget* make(const std::string& name, bool on, bool sensitive, std::function<void(bool)> changed) {
    GtkWidget* row = gtk_toggle_button_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(row), "switch-line");

    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget* label = gtk_label_new(name.c_str());
    GtkLabel* text = reinterpret_cast<GtkLabel*>(label);
    gtk_label_set_xalign(text, 0.0f);
    gtk_label_set_line_wrap(text, 1);
    gtk_label_set_line_wrap_mode(text, 2);  // PANGO_WRAP_WORD_CHAR: a long word never widens the row
    gtk_label_set_max_width_chars(text, 30);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), label, 1, 1, 0);

    GtkWidget* track = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(track), "switch-track");
    gtk_widget_set_valign(track, GTK_ALIGN_CENTER);
    GtkWidget* knob = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(knob), "switch-knob");
    gtk_widget_set_valign(knob, GTK_ALIGN_CENTER);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(track), knob, 1, 1, 0);
    gtk_box_pack_end(reinterpret_cast<GtkBox*>(box), track, 0, 0, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(row), box);

    g_object_set_data(row, "switch-knob", knob);
    gtk_toggle_button_set_active(reinterpret_cast<GtkToggleButton*>(row), on ? 1 : 0);  // before connecting: no callback
    detail::place_knob(row);
    gtk_widget_set_sensitive(row, sensitive ? 1 : 0);
    set_name(row, name);
    g_signal_connect_data(row, "toggled", reinterpret_cast<GCallback>(detail::on_toggled), new detail::Changed{std::move(changed)},
                          +[](gpointer d, void*) { delete static_cast<detail::Changed*>(d); }, 0);
    return row;
}

inline bool is_on(GtkWidget* row) {
    return gtk_toggle_button_get_active(reinterpret_cast<GtkToggleButton*>(row)) != 0;
}

// Moves the switch without calling `changed`.
inline void set_on(GtkWidget* row, bool on) {
    g_object_set_data(row, "switch-quiet", row);
    gtk_toggle_button_set_active(reinterpret_cast<GtkToggleButton*>(row), on ? 1 : 0);
    g_object_set_data(row, "switch-quiet", nullptr);
}

}  // namespace horeyeus::switch_row
