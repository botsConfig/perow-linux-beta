#pragma once
// The Linux (GTK3) question before a window with running downloads closes. The texts come from close_guard.hpp.

#include <string>
#include <utility>

namespace horeyeus {

// The question's title. Without a detail line nothing is running (close_guard.hpp): only paused downloads would be lost.
inline const char* close_title(const std::string& detail) { return detail.empty() ? "Paused downloads" : "Downloads still running"; }

}  // namespace horeyeus

#if !defined(_WIN32) && !defined(__APPLE__)
#include "gtk_webkit_abi.hpp"
#include "ui_i18n.hpp"

namespace horeyeus {

// True only for "Close anyway": Enter, Esc and the dialog's own close keep the window. Also true when no dialog can
// be made, so that closing never gets stuck.
inline bool close_anyway(GtkWidget* window, const std::string& heading, const std::string& detail) {
    GtkWidget* dlg = window ? gtk_dialog_new() : nullptr;
    if (!dlg) return true;
    gtk_widget_set_name(dlg, "ext-dialog");  // the theme's panel colors: the heading is unreadable on a plain dialog
    gtk_window_set_title(reinterpret_cast<GtkWindow*>(dlg), horeyeus::ui_i18n::say(close_title(detail)).c_str());
    gtk_window_set_transient_for(reinterpret_cast<GtkWindow*>(dlg), reinterpret_cast<GtkWindow*>(window));
    gtk_window_set_modal(reinterpret_cast<GtkWindow*>(dlg), 1);
    // The window can go while the question is open (a signal ends the program). The question goes with it:
    // otherwise its own main loop would keep the program running.
    gtk_window_set_destroy_with_parent(reinterpret_cast<GtkWindow*>(dlg), 1);
    gtk_window_set_resizable(reinterpret_cast<GtkWindow*>(dlg), 0);
    GtkWidget* box = gtk_dialog_get_content_area(reinterpret_cast<GtkDialog*>(dlg));
    auto add_label = [box](const std::string& text, const char* css_class, guint padding) {
        GtkWidget* l = gtk_label_new(text.c_str());  // plain text, never markup
        if (css_class) gtk_style_context_add_class(gtk_widget_get_style_context(l), css_class);
        gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(l), 0.0f);
        gtk_label_set_line_wrap(reinterpret_cast<GtkLabel*>(l), 1);
        gtk_label_set_line_wrap_mode(reinterpret_cast<GtkLabel*>(l), 2);  // a long name without spaces wraps too
        gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(l), 48);
        gtk_widget_set_margin_start(l, 16);
        gtk_widget_set_margin_end(l, 16);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), l, 0, 0, padding);
    };
    add_label(horeyeus::ui_i18n::say(heading), "panel-title", 12);
    const size_t last = detail.rfind('\n') + 1;  // above the last line stands the file's name: never looked up
    add_label(detail.substr(0, last) + horeyeus::ui_i18n::say(detail.substr(last)), nullptr, 6);
    // The button that cuts the downloads off stands first and quiet; the one that keeps them is the main one, last.
    GtkWidget* drop = gtk_dialog_add_button(reinterpret_cast<GtkDialog*>(dlg), horeyeus::ui_i18n::say("Close anyway").c_str(), 2);
    GtkWidget* keep = gtk_dialog_add_button(reinterpret_cast<GtkDialog*>(dlg), horeyeus::ui_i18n::say("Keep downloading").c_str(), 1);
    for (const auto& [button, look] : {std::pair<GtkWidget*, const char*>{drop, "ask-danger"}, {keep, "main-btn"}}) {
        gtk_style_context_add_class(gtk_widget_get_style_context(button), "plain-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(button), look);
    }
    gtk_dialog_set_default_response(reinterpret_cast<GtkDialog*>(dlg), 1);
    gtk_widget_grab_focus(keep);
    gtk_widget_show_all(box);
    g_object_ref(dlg);  // still valid to destroy below if it went with its window
    const gint answer = gtk_dialog_run(reinterpret_cast<GtkDialog*>(dlg));
    gtk_widget_destroy(dlg);
    g_object_unref(dlg);
    return answer == 2;
}

}  // namespace horeyeus
#endif
