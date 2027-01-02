#pragma once
// The body of the privacy panel: summary rows, switch rows, action rows, interface size and the tracker lists.
// browser_ui.cpp fills a View with what is true now and what each control does.
// Written by roman a. s. arco.

#include "gtk_icons.hpp"
#include "gtk_switch_row.hpp"
#include "gtk_webkit_abi.hpp"
#include "ui_i18n.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::privacy_panel {

inline constexpr int kWidth = 320;

struct Switch {
    bool shown = false;
    bool on = false;
    std::function<void()> toggle;
};

struct View {
    size_t trackers = 0, cookies = 0, saved_sites = 0;
    bool site_saved = false;

    std::string stay_site;  // empty: no "Stay signed in" row
    bool stay_on = false;
    std::function<void()> stay_toggle;

    bool blocking_shown = false, blocking_on = false, blocking_enabled = false;
    std::string blocking_text;
    std::function<void(bool)> blocking_set;

    Switch tab_isolated, tab_tor, isolate_all, tor_all, javascript;
    std::string tor_proxy;  // empty: no tab goes through Tor
    std::function<void()> after_switch;  // draws the panel again, later

    // name -> action, in the order of the rows
    std::vector<std::pair<const char*, std::function<void()>>> actions;

    int scale_percent = 100;
    std::function<void()> smaller, reset_size, larger, size_150;

    std::string hint;  // already translated
    std::vector<std::string> top_blocked, top_cookies, seen, from_saved;
};

namespace detail {

inline constexpr const char* kKey = "privacy-key";

inline void add_class(GtkWidget* w, const char* cls) {
    gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
}

inline GtkWidget* label(const std::string& words, const char* cls) {
    GtkWidget* w = gtk_label_new(words.c_str());
    GtkLabel* l = reinterpret_cast<GtkLabel*>(w);
    gtk_label_set_xalign(l, 0.0f);
    gtk_label_set_line_wrap(l, 1);
    gtk_label_set_line_wrap_mode(l, 2);  // PANGO_WRAP_WORD_CHAR
    gtk_label_set_max_width_chars(l, 36);
    if (cls && *cls) add_class(w, cls);
    return w;
}

inline void add(GtkWidget* body, GtkWidget* child) {
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(body), child, 0, 1, 0);
}

inline void meta(GtkWidget* body, const std::string& words) { add(body, label(words, "panel-meta")); }

// A name and a number at the right.
inline void value_row(GtkWidget* body, const char* name, const std::string& value, const char* cls) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    add_class(row, cls);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(row), label(ui_i18n::say(name), ""), 1, 1, 0);
    gtk_box_pack_end(reinterpret_cast<GtkBox*>(row), label(value, "menu-key"), 0, 0, 0);
    add(body, row);
}

inline void on_click(GtkWidget* button, std::function<void()> fn) {
    g_signal_connect_data(button, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
        const std::function<void()> run = *static_cast<std::function<void()>*>(d);  // a copy: it may destroy the button
        if (run) run();
    }), new std::function<void()>(std::move(fn)), +[](gpointer d, void*) { delete static_cast<std::function<void()>*>(d); }, 0);
}

// The rows are made again after every change: the key tells which new one takes the keyboard.
inline void set_key(GtkWidget* w, const char* key) { g_object_set_data(w, kKey, const_cast<char*>(key)); }

inline void switch_line(GtkWidget* body, const char* key, const std::string& name, bool on, bool sensitive,
                        std::function<void(bool)> changed) {
    GtkWidget* row = switch_row::make(name, on, sensitive, std::move(changed));
    set_key(row, key);
    add(body, row);
}

inline void plain_switch(GtkWidget* body, const char* name, const Switch& s, const std::function<void()>& after) {
    if (!s.shown) return;
    switch_line(body, name, ui_i18n::say(name), s.on, true, [toggle = s.toggle, after](bool) {
        const std::function<void()> again = after;
        toggle();
        if (again) again();  // shows what is true, also when the action did not change it
    });
}

template <typename F>
inline void each_keyed(GtkWidget* box, F f, int depth = 0) {
    GList* parts = gtk_container_get_children(reinterpret_cast<GtkContainer*>(box));
    for (GList* p = parts; p; p = p->next) {
        auto* w = static_cast<GtkWidget*>(p->data);
        if (const char* key = static_cast<const char*>(g_object_get_data(w, kKey))) f(w, key);
        else if (depth == 0 && g_object_get_data(w, "privacy-box")) each_keyed(w, f, 1);
    }
    g_list_free(parts);
}

}  // namespace detail

// The control that has the keyboard, asked before the old rows are removed.
inline std::string focused_key(GtkWidget* body) {
    std::string found;
    detail::each_keyed(body, [&](GtkWidget* w, const char* key) {
        if (gtk_widget_has_focus(w)) found = key;
    });
    return found;
}

// Fills the empty `body` and shows it.
inline void build(GtkWidget* body, const View& v, const std::string& focus_key) {
    using namespace detail;

    value_row(body, "Trackers on this page", std::to_string(v.trackers), "panel-row");
    value_row(body, "Cookies", std::to_string(v.cookies), "panel-row");
    value_row(body, "Saved sites", std::to_string(v.saved_sites), "panel-row");
    if (v.site_saved) meta(body, ui_i18n::say("This site is saved."));
    meta(body, ui_i18n::say("The cache is emptied when PEROW closes."));

    if (!v.stay_site.empty()) {
        switch_line(body, "stay", ui_i18n::say("Stay signed in on " + v.stay_site), v.stay_on, true,
                    [toggle = v.stay_toggle, after = v.after_switch](bool) {
                        const std::function<void()> again = after;
                        toggle();
                        if (again) again();
                    });
    }
    if (v.blocking_shown) {
        switch_line(body, "blocking", ui_i18n::say("Block ads and trackers on this site"), v.blocking_on, v.blocking_enabled,
                    v.blocking_set);
        meta(body, ui_i18n::say(v.blocking_text));
    }
    plain_switch(body, "This tab is isolated", v.tab_isolated, v.after_switch);
    plain_switch(body, "This tab uses Tor", v.tab_tor, v.after_switch);
    plain_switch(body, "Isolate every new tab", v.isolate_all, v.after_switch);
    plain_switch(body, "Tor for the whole browser", v.tor_all, v.after_switch);
    if (!v.tor_proxy.empty()) meta(body, v.tor_proxy);
    plain_switch(body, "Block JavaScript", v.javascript, v.after_switch);

    for (const auto& [name, action] : v.actions) {
        GtkWidget* b = gtk_button_new();
        add_class(b, "menu-row");
        gtk_container_add(reinterpret_cast<GtkContainer*>(b), label(ui_i18n::say(name), ""));
        switch_row::set_name(b, ui_i18n::say(name));
        on_click(b, action);
        set_key(b, name);
        add(body, b);
    }

    value_row(body, "Interface size", std::to_string(v.scale_percent) + " %", "panel-row");
    GtkWidget* sizes = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add_class(sizes, "panel-row");
    g_object_set_data(sizes, "privacy-box", sizes);
    auto icon_button = [&](const char* icon, const char* name, const std::function<void()>& fn) {
        GtkWidget* b = gtk_button_new();
        add_class(b, "icon-btn");
        gtk_container_add(reinterpret_cast<GtkContainer*>(b), gtk_icons::make(icon));
        switch_row::set_name(b, ui_i18n::say(name));
        gtk_widget_set_tooltip_text(b, ui_i18n::say(name).c_str());
        on_click(b, fn);
        set_key(b, name);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(sizes), b, 0, 0, 0);
    };
    auto text_button = [&](const char* words, const std::function<void()>& fn) {
        GtkWidget* b = gtk_button_new_with_label(words);
        add_class(b, "plain-btn");
        add_class(b, "soft-btn");
        on_click(b, fn);
        set_key(b, words);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(sizes), b, 1, 1, 0);
    };
    icon_button("minus", "Smaller interface", v.smaller);
    text_button("100 %", v.reset_size);
    icon_button("plus", "Larger interface", v.larger);
    text_button("150 %", v.size_150);
    add(body, sizes);

    meta(body, v.hint);

    auto list = [&](const char* title, const std::vector<std::string>& rows, const char* none) {
        add(body, label(ui_i18n::say(title), "panel-head"));
        if (rows.empty()) meta(body, ui_i18n::say(none));
        for (const auto& r : rows) meta(body, ui_i18n::say(r));
    };
    list("Blocked most in this session", v.top_blocked, "Nothing blocked yet.");
    list("Kept from storing cookies", v.top_cookies, "Nothing yet.");

    // Names of hosts come from outside: shown as they are, never translated.
    auto hosts = [&](const char* title, const std::vector<std::string>& names) {
        if (names.empty()) return;
        value_row(body, title, std::to_string(names.size()), "panel-head");
        for (const auto& h : names) meta(body, h);
    };
    hosts("Trackers seen", v.seen);
    hosts("From saved data", v.from_saved);

    gtk_widget_show_all(body);
    if (focus_key.empty()) return;
    each_keyed(body, [&](GtkWidget* w, const char* key) {
        if (focus_key == key) gtk_widget_grab_focus(w);
    });
}

}  // namespace horeyeus::privacy_panel
