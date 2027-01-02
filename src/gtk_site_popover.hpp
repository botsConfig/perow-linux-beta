#pragma once
// The small popup of the site button in the address field: what the connection is, two switches and the ways to the
// site's pages. It only shows what it is given; every switch and row calls back into the browser.
// Written by roman a. s. arco.

#include "gtk_switch_row.hpp"
#include "gtk_webkit_abi.hpp"

#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::gtk_site_popover {

// All texts are already translated.
struct Row {
    std::string label, key;  // `key` stands at the right
    std::function<void()> chosen;
};

struct View {
    std::string title, line;  // title: the host, as the address has it
    bool blocking_shown = false, blocking_on = false, blocking_enabled = false;
    std::string blocking_label, blocking_text;
    std::function<void(bool)> blocking_set;
    bool keep_shown = false, keep_on = false, keep_enabled = false;
    std::string keep_label;
    std::function<void()> keep_toggle;
    std::vector<Row> rows;
};

struct Popup {
    GtkWidget *pop = nullptr, *box = nullptr;
    std::string site;  // what it was opened for
};

inline Popup& popup() {
    static Popup p;
    return p;
}

inline void close() {
    Popup& p = popup();
    if (p.pop && gtk_widget_is_visible(p.pop)) gtk_popover_popdown(reinterpret_cast<GtkPopover*>(p.pop));
}

// The page in front is now `site`: a popup about another one goes away.
inline void page_is(const std::string& site) {
    if (popup().site != site) close();
}

inline GtkWidget* text(const std::string& shown, const char* name) {
    GtkWidget* label = gtk_label_new(shown.c_str());
    auto* l = reinterpret_cast<GtkLabel*>(label);
    gtk_widget_set_name(label, name);
    gtk_label_set_xalign(l, 0.0f);
    gtk_label_set_line_wrap(l, 1);
    gtk_label_set_line_wrap_mode(l, 2);  // PANGO_WRAP_WORD_CHAR: a long host never widens the popup
    gtk_label_set_max_width_chars(l, 30);
    return label;
}

inline GtkWidget* row_button(const Row& row) {
    GtkWidget* b = gtk_button_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "menu-row");
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(line), text(row.label, "site-pop-row"), 1, 1, 0);
    if (!row.key.empty()) {
        GtkWidget* key = gtk_label_new(row.key.c_str());
        gtk_style_context_add_class(gtk_widget_get_style_context(key), "menu-key");
        gtk_box_pack_end(reinterpret_cast<GtkBox*>(line), key, 0, 0, 0);
    }
    gtk_container_add(reinterpret_cast<GtkContainer*>(b), line);
    switch_row::set_name(b, row.key.empty() ? row.label : row.label + ", " + row.key);
    g_signal_connect_data(b, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
        const std::function<void()> chosen = *static_cast<std::function<void()>*>(d);
        close();
        if (chosen) chosen();
    }), new std::function<void()>(row.chosen), +[](gpointer d, void*) { delete static_cast<std::function<void()>*>(d); }, 0);
    return b;
}

// Opens the popup under `anchor` (always the same button).
inline void show(GtkWidget* anchor, const std::string& site, View view, double scale) {
    Popup& p = popup();
    if (!p.pop) {
        p.pop = gtk_popover_new(anchor);
        gtk_widget_set_name(p.pop, "site-pop");
        gtk_style_context_add_class(gtk_widget_get_style_context(p.pop), "menu-popover");
        gtk_popover_set_position(reinterpret_cast<GtkPopover*>(p.pop), GTK_POS_BOTTOM);
    }
    if (p.box) gtk_widget_destroy(p.box);
    p.site = site;
    p.box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_size_request(p.box, static_cast<int>(std::lround((320 - 2 * 8) * scale)), -1);
    auto* box = reinterpret_cast<GtkBox*>(p.box);
    if (!view.title.empty()) gtk_box_pack_start(box, text(view.title, "site-pop-title"), 0, 0, 0);
    if (!view.line.empty()) gtk_box_pack_start(box, text(view.line, "site-pop-line"), 0, 0, 0);
    if (view.blocking_shown) {
        gtk_box_pack_start(box, switch_row::make(view.blocking_label, view.blocking_on, view.blocking_enabled, view.blocking_set), 0, 0, 0);
        gtk_box_pack_start(box, text(view.blocking_text, "site-pop-line"), 0, 0, 0);
    }
    if (view.keep_shown) {
        const std::function<void()> keep = view.keep_toggle;
        gtk_box_pack_start(box, switch_row::make(view.keep_label, view.keep_on, view.keep_enabled, [keep](bool) { if (keep) keep(); }), 0, 0, 0);
    }
    for (const Row& row : view.rows) gtk_box_pack_start(box, row_button(row), 0, 0, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(p.pop), p.box);
    gtk_widget_show_all(p.box);
    gtk_popover_popup(reinterpret_cast<GtkPopover*>(p.pop));
}

}  // namespace horeyeus::gtk_site_popover
