#pragma once
// The bar at the selected text (Linux window). It opens after a real button release on a page (or by the action), never
// on the page's word, and what is pressed is handed to the Host. Include gtk_selection_bar_api.hpp.
#include "app_alive.hpp"
#include "gtk_icons.hpp"
#include "gtk_selection_bar_api.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <dlfcn.h>
#include <memory>
#include <vector>

namespace horeyeus::gtk_selection_bar {
namespace detail {

inline constexpr const char* kWorld = "perowSelection";
inline constexpr const char* kHost = "pw-selection-host";      // on the view
inline constexpr const char* kWindow = "pw-selection-window";  // on a window that is already watched
inline constexpr guint kDelayMs = 150;
inline constexpr guint kAwayMs = 8000;
inline constexpr gint kEnterLeaveMask = (1 << 12) | (1 << 13);  // GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK
inline constexpr gint kTriplePress = 6;                          // GDK_3BUTTON_PRESS

// One bar at a time. `serial` grows with everything that makes an awaited answer too late.
struct State {
    GtkWidget* pop = nullptr;
    GtkWidget* box = nullptr;
    WebKitWebView* view = nullptr;  // of the open bar
    WebKitWebView* asked = nullptr;  // of the selection still waited for
    guint away = 0;                 // the 8 second timer
    std::uint64_t serial = 0;
    double press_x = 0, press_y = 0;
    int clicks = 0;
    bool keyboard = false;
    std::string text;
    std::vector<selection_bar::Button> buttons;
};
inline State& state() {
    static State s;
    return s;
}

// What the answer (or the wait before asking) still needs when it comes.
struct Ask {
    std::shared_ptr<std::atomic<bool>> alive = app_alive_flag();
    WebKitWebView* view = nullptr;  // referenced
    std::uint64_t serial = 0;
    double x = 0, y = 0;
    bool keyboard = false;
    explicit Ask(WebKitWebView* v) : view(v), serial(state().serial) {
        g_object_ref(v);
        state().asked = v;
    }
    ~Ask() { g_object_unref(view); }
    bool current() const { return alive && alive->load() && serial == state().serial; }
};

inline const Host* host_of(WebKitWebView* view) { return static_cast<const Host*>(g_object_get_data(view, kHost)); }

inline int px(const Host& host, int base) {
    const double sc = host.config ? std::clamp(host.config->ui_scale, 0.75, 2.0) : 1.0;
    return std::max(1, static_cast<int>(std::round(base * sc)));
}

inline void name_for_readers(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto set_name = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (!accessible || !set_name) return;
    if (gpointer a = accessible(widget)) set_name(a, name.c_str());
}

inline void stop_away() {
    if (state().away) g_source_remove(state().away);
    state().away = 0;
}

// Takes the open bar off the screen at once, without a fade; destroyed once the current signal is over.
inline void drop() {
    State& s = state();
    stop_away();
    GtkWidget* pop = s.pop;
    s.pop = s.box = nullptr;
    s.view = nullptr;
    s.keyboard = false;
    s.text.clear();
    s.buttons.clear();
    if (!pop) return;
    g_object_ref(pop);
    gtk_widget_hide(pop);
    g_idle_add(+[](gpointer p) -> gboolean {
        gtk_widget_destroy(static_cast<GtkWidget*>(p));
        g_object_unref(p);
        return 0;
    }, pop);
}

inline void start_away() {
    stop_away();
    state().away = g_timeout_add(kAwayMs, +[](gpointer) -> gboolean {
        state().away = 0;
        drop();
        return 0;
    }, nullptr);
}

// Closes and gives the keyboard back to the page when the bar had it.
inline void leave_to_page() {
    WebKitWebView* view = state().keyboard ? state().view : nullptr;
    drop();
    if (view) gtk_widget_grab_focus(reinterpret_cast<GtkWidget*>(view));
}

inline void press(std::size_t index) {
    State& s = state();
    if (!s.view || index >= s.buttons.size()) return;
    WebKitWebView* view = s.view;
    const Host* found = host_of(view);
    if (!found) return drop();
    const Host host = *found;
    const selection_bar::Button button = s.buttons[index];
    const std::string text = s.text;
    ++s.serial;
    g_object_ref(view);
    leave_to_page();
    if (app_alive_flag() && app_alive_flag()->load() && host.act) host.act(view, button, text);
    g_object_unref(view);
}

inline void connect_press(GtkWidget* button, std::size_t index) {
    g_signal_connect_data(button, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
        press(reinterpret_cast<std::uintptr_t>(d));
    }), reinterpret_cast<gpointer>(static_cast<std::uintptr_t>(index)), nullptr, 0);
}

inline void collect_buttons(GtkWidget* box, std::vector<GtkWidget*>& out, GtkWidget** focused) {
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(box));
    GtkWidget* window = gtk_widget_get_toplevel(box);
    for (GList* k = kids; k; k = k->next) {
        auto* w = static_cast<GtkWidget*>(k->data);
        if (!g_object_get_data(w, "pw-selection-button")) continue;
        if (gtk_window_get_focus(reinterpret_cast<GtkWindow*>(window)) == w) *focused = w;
        out.push_back(w);
    }
    g_list_free(kids);
}

// Keys while the keyboard is in the bar: the arrows go round, Escape closes, Enter and Space press the button.
inline gboolean on_bar_key(GtkWidget*, GdkEvent* event, gpointer) {
    State& s = state();
    guint key = 0;
    if (!s.box || !gdk_event_get_keyval(event, &key)) return 0;
    const bool back = key == GDK_KEY_Left || key == GDK_KEY_Up;
    if (back || key == GDK_KEY_Right || key == GDK_KEY_Down) {
        std::vector<GtkWidget*> all;
        GtkWidget* focused = nullptr;
        collect_buttons(s.box, all, &focused);
        if (all.empty()) return 1;
        const std::size_t n = all.size();
        std::size_t at = static_cast<std::size_t>(std::find(all.begin(), all.end(), focused) - all.begin());
        at = at == n ? 0 : (at + (back ? n - 1 : 1)) % n;
        gtk_widget_grab_focus(all[at]);
        start_away();
        return 1;
    }
    const bool modifier = key >= 0xffe1 && key <= 0xffee;  // Shift, Control, Alt, Super
    if (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter || key == ' ' || key == GDK_KEY_Tab ||
        key == GDK_KEY_ISO_Left_Tab || modifier) {
        start_away();
        return 0;
    }
    leave_to_page();
    return key == GDK_KEY_Escape ? 1 : 0;
}

inline GtkWidget* button(std::size_t index, const char* words, const char* css_class, bool keyboard) {
    GtkWidget* b = words ? gtk_button_new_with_label(words) : gtk_button_new();
    GtkStyleContext* style = gtk_widget_get_style_context(b);
    gtk_style_context_add_class(style, css_class);
    gtk_widget_set_can_focus(b, keyboard ? 1 : 0);  // never takes the keyboard unless the action opened the bar
    g_object_set_data(b, "pw-selection-button", b);
    if (keyboard) horeyeus_signal_connect(b, "key-press-event", reinterpret_cast<GCallback>(on_bar_key), nullptr);
    if (index < state().buttons.size()) connect_press(b, index);
    return b;
}

inline GtkWidget* icon(const Host& host, const char* name) {
    GtkWidget* i = gtk_icons::make(name, false, px(host, 18));
    gtk_style_context_add_class(gtk_widget_get_style_context(i), "icon-sm");
    return i;
}

// "More": the bar's content is replaced in the same place (a second popover would close the first).
inline void show_more() {
    State& s = state();
    if (!s.box || !s.view) return;
    const Host* host = host_of(s.view);
    if (!host) return drop();
    GtkWidget* rows = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(rows, px(*host, 200), -1);
    name_for_readers(rows, ui_i18n::say("Tools for the selected text"));
    GtkWidget* first = nullptr;
    for (std::size_t i = 0; i < s.buttons.size(); ++i) {
        const auto what = s.buttons[i].what;
        if (what != selection_bar::Do::Never && what != selection_bar::Do::Off) continue;
        GtkWidget* b = button(i, nullptr, "menu-row", s.keyboard);
        GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, px(*host, 10));
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(line), icon(*host, what == selection_bar::Do::Never ? "x" : "trash"), 0, 0, 0);
        GtkWidget* words = gtk_label_new(ui_i18n::say(s.buttons[i].label).c_str());
        gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(words), 0.0f);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(line), words, 1, 1, 0);
        gtk_container_add(reinterpret_cast<GtkContainer*>(b), line);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(rows), b, 0, 0, 0);
        if (!first) first = b;
    }
    GtkWidget* old = s.box;
    s.box = rows;
    gtk_container_remove(reinterpret_cast<GtkContainer*>(s.pop), old);
    gtk_container_add(reinterpret_cast<GtkContainer*>(s.pop), rows);
    gtk_widget_show_all(rows);
    if (s.keyboard && first) gtk_widget_grab_focus(first);
}

inline GtkWidget* bar(const Host& host, bool keyboard, GtkWidget** focus) {
    using selection_bar::Do;
    State& s = state();
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, px(host, 2));
    name_for_readers(box, ui_i18n::say("Tools for the selected text"));
    auto add = [&](GtkWidget* w) { gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), w, 0, 0, 0); };
    auto named = [](GtkWidget* w, const std::string& name) {
        gtk_widget_set_tooltip_text(w, name.c_str());
        name_for_readers(w, name);
    };
    bool more = false;
    for (std::size_t i = 0; i < s.buttons.size(); ++i) {
        const selection_bar::Button& spec = s.buttons[i];
        if (spec.what == Do::Never || spec.what == Do::Off) {
            more = true;
        } else if (spec.what == Do::Result) {
            // A number with its unit: not translated.
            GtkWidget* b = button(i, spec.label.c_str(), "plain-btn", keyboard);
            gtk_style_context_add_class(gtk_widget_get_style_context(b), "selection-result");
            gtk_widget_set_tooltip_text(b, ui_i18n::say("Copy " + spec.label).c_str());
            add(b);
            add(gtk_separator_new(GTK_ORIENTATION_VERTICAL));
        } else if (spec.what == Do::Link) {
            GtkWidget* b = button(i, nullptr, "plain-btn", keyboard);
            gtk_container_add(reinterpret_cast<GtkContainer*>(b), icon(host, "share"));
            named(b, ui_i18n::say(spec.label));
            add(b);
        } else {
            GtkWidget* b = button(i, ui_i18n::say(spec.label).c_str(), "plain-btn", keyboard);
            if (spec.what == Do::Search) gtk_widget_set_tooltip_text(b, selection_bar::shown(spec.value).c_str());
            if (spec.what == Do::Copy) *focus = b;
            add(b);
        }
    }
    if (more) {
        GtkWidget* b = button(s.buttons.size(), nullptr, "plain-btn", keyboard);
        gtk_container_add(reinterpret_cast<GtkContainer*>(b), icon(host, "ellipsis-vertical"));
        named(b, ui_i18n::say("More"));
        g_signal_connect_data(b, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) {
            g_idle_add(+[](gpointer) -> gboolean { show_more(); return 0; }, nullptr);  // not from inside its own button
            start_away();
        }), nullptr, nullptr, 0);
        add(b);
    }
    return box;
}

// A wheel turn or a key in the page, or the view going away: gone at once; the selection stays.
inline void dismiss() {
    ++state().serial;
    state().asked = nullptr;
    drop();
}

inline void watch_window(GtkWidget* window) {
    if (g_object_get_data(window, kWindow)) return;
    g_object_set_data(window, kWindow, window);
    horeyeus_signal_connect(window, "focus-out-event", reinterpret_cast<GCallback>(+[](GtkWidget* w, GdkEvent*, gpointer) -> gboolean {
        State& s = state();
        if (s.view && gtk_widget_get_toplevel(reinterpret_cast<GtkWidget*>(s.view)) != w) return 0;
        dismiss();
        return 0;
    }), nullptr);
    // A shortcut of the window may move the keyboard out of a bar that has it (the address bar): that closes it too.
    horeyeus_signal_connect(window, "set-focus", reinterpret_cast<GCallback>(+[](GtkWidget*, GtkWidget* to, gpointer) {
        State& s = state();
        if (!to || !s.keyboard || !s.box) return;
        std::vector<GtkWidget*> all;
        GtkWidget* focused = nullptr;
        collect_buttons(s.box, all, &focused);
        if (std::find(all.begin(), all.end(), to) == all.end()) dismiss();
    }), nullptr);
}

// Shows the bar for what the page answered. (x, y): the release point in the view; with the keyboard the top middle.
inline void show(const Ask& ask, const selection_bar::Read& read) {
    WebKitWebView* view = ask.view;
    auto* widget = reinterpret_cast<GtkWidget*>(view);
    const Host* found = host_of(view);
    if (!found || !found->config || !found->place) return;
    const Host host = *found;
    selection_bar::Place place;
    if (!host.place(view, place)) return;
    auto buttons = selection_bar::buttons(*host.config, place, read);
    if (buttons.empty()) return;
    drop();
    State& s = state();
    s.view = view;
    s.keyboard = ask.keyboard;
    s.text = read.text;
    s.buttons = std::move(buttons);

    const int w = std::max(1, static_cast<int>(gtk_widget_get_allocated_width(widget)));
    const int h = std::max(1, static_cast<int>(gtk_widget_get_allocated_height(widget)));
    GtkAllocation at;
    at.x = ask.keyboard ? w / 2 : std::clamp(static_cast<int>(ask.x), 0, w - 1);
    const int y = ask.keyboard ? 0 : std::clamp(static_cast<int>(ask.y), 0, h - 1);
    at.y = ask.keyboard ? 0 : std::max(0, y - px(host, 12));
    at.width = 1;
    at.height = ask.keyboard ? 1 : std::max(1, std::min(h, y + px(host, 12)) - at.y);

    s.pop = gtk_popover_new(widget);
    gtk_widget_set_name(s.pop, "selection-pop");
    GtkStyleContext* style = gtk_widget_get_style_context(s.pop);
    gtk_style_context_add_class(style, "menu-popover");
    gtk_style_context_add_class(style, "selection-bar");
    gtk_popover_set_modal(reinterpret_cast<GtkPopover*>(s.pop), 0);
    gtk_popover_set_pointing_to(reinterpret_cast<GtkPopover*>(s.pop), &at);
    gtk_popover_set_position(reinterpret_cast<GtkPopover*>(s.pop), ask.keyboard ? GTK_POS_BOTTOM : GTK_POS_TOP);
    gtk_widget_add_events(s.pop, kEnterLeaveMask);
    horeyeus_signal_connect(s.pop, "enter-notify-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        stop_away();
        return 0;
    }), nullptr);
    horeyeus_signal_connect(s.pop, "leave-notify-event", reinterpret_cast<GCallback>(+[](GtkWidget* pop, GdkEvent* e, gpointer) -> gboolean {
        double x = -1, y = -1;
        gdk_event_get_coords(e, &x, &y);
        // Going onto one of its own buttons is a "leave" too, with the pointer still inside.
        const bool inside = x >= 1 && y >= 1 && x < gtk_widget_get_allocated_width(pop) - 1 &&
                            y < gtk_widget_get_allocated_height(pop) - 1;
        if (pop == state().pop && !inside) start_away();
        return 0;
    }), nullptr);
    // GTK takes a popover down with its anchor.
    horeyeus_signal_connect(s.pop, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* pop, gpointer) {
        State& now = state();
        if (pop != now.pop) return;
        stop_away();
        now.pop = now.box = nullptr;
        now.view = nullptr;
    }), nullptr);

    GtkWidget* copy = nullptr;
    s.box = bar(host, ask.keyboard, &copy);
    gtk_container_add(reinterpret_cast<GtkContainer*>(s.pop), s.box);
    watch_window(gtk_widget_get_toplevel(widget));
    gtk_widget_show_all(s.box);
    gtk_popover_popup(reinterpret_cast<GtkPopover*>(s.pop));
    if (ask.keyboard && copy) gtk_widget_grab_focus(copy);
    start_away();
}

// Asks the page for its selection. Never run where no bar is offered (goudp tabs and built-in pages get no scripts).
inline void ask_page(std::unique_ptr<Ask> ask) {
    const Host* host = host_of(ask->view);
    if (!host || !host->config || !host->place) return;
    selection_bar::Place place;
    if (!host->place(ask->view, place) || !selection_bar::offered(*host->config, place)) return;
    WebKitWebView* view = ask->view;
    webkit_web_view_evaluate_javascript(
        view, selection_bar::read_script().c_str(), -1, kWorld, nullptr, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer data) {
            std::unique_ptr<Ask> asked(static_cast<Ask*>(data));
            GError* error = nullptr;
            JSCValue* value = webkit_web_view_evaluate_javascript_finish(reinterpret_cast<WebKitWebView*>(source), result, &error);
            if (error) g_error_free(error);
            std::string answer;
            if (value && jsc_value_is_string(value)) {
                if (gchar* s = jsc_value_to_string(value)) { answer = s; g_free(s); }
            }
            if (value) g_object_unref(value);
            if (asked->current()) show(*asked, selection_bar::parse(answer));
        },
        ask.release());
}

inline gboolean on_press(GtkWidget*, GdkEvent* event, gpointer) {
    State& s = state();
    dismiss();
    const gint type = gdk_event_get_event_type(event);
    guint which = 0;
    gdk_event_get_button(event, &which);
    if (which != 1) {
        s.clicks = 0;
    } else if (type == GDK_BUTTON_PRESS) {
        s.clicks = 1;
        gdk_event_get_coords(event, &s.press_x, &s.press_y);
    } else if (type == GDK_2BUTTON_PRESS) {
        s.clicks = 2;
    } else if (type == kTriplePress) {
        s.clicks = 3;
    }
    return 0;  // the page gets every event
}

inline gboolean on_release(GtkWidget* widget, GdkEvent* event, gpointer) {
    State& s = state();
    guint which = 0;
    gdk_event_get_button(event, &which);
    const int clicks = s.clicks;
    if (which != 1 || !clicks) return 0;
    double x = 0, y = 0;
    gdk_event_get_coords(event, &x, &y);
    if (clicks == 1 && std::hypot(x - s.press_x, y - s.press_y) < 4) return 0;  // a plain click selects nothing new
    auto* ask = new Ask(reinterpret_cast<WebKitWebView*>(widget));
    ask->x = x;
    ask->y = y;
    g_timeout_add(kDelayMs, +[](gpointer data) -> gboolean {
        std::unique_ptr<Ask> waited(static_cast<Ask*>(data));
        if (waited->current()) ask_page(std::move(waited));
        return 0;
    }, ask);
    return 0;
}

inline gboolean on_page_event(GtkWidget*, GdkEvent*, gpointer) {
    dismiss();
    return 0;
}

}  // namespace detail

inline void attach(WebKitWebView* view, const Host& host) {
    g_object_set_data_full(view, detail::kHost, new Host(host), +[](gpointer p) { delete static_cast<Host*>(p); });
    auto* widget = reinterpret_cast<GtkWidget*>(view);
    gtk_widget_add_events(widget, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK);
    horeyeus_signal_connect(view, "button-press-event", reinterpret_cast<GCallback>(detail::on_press), nullptr);
    horeyeus_signal_connect(view, "button-release-event", reinterpret_cast<GCallback>(detail::on_release), nullptr);
    horeyeus_signal_connect(view, "scroll-event", reinterpret_cast<GCallback>(detail::on_page_event), nullptr);
    horeyeus_signal_connect(view, "key-press-event", reinterpret_cast<GCallback>(detail::on_page_event), nullptr);
    // The keyboard going elsewhere (the address bar, a dialog) ends a bar opened with the mouse.
    horeyeus_signal_connect(view, "focus-out-event", reinterpret_cast<GCallback>(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        if (!detail::state().keyboard) detail::dismiss();
        return 0;
    }), nullptr);
    for (const char* signal : {"unmap", "destroy"})
        horeyeus_signal_connect(view, signal, reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) { detail::dismiss(); }), nullptr);
}

inline void open_for_keyboard(WebKitWebView* view) {
    if (!view) return;
    detail::dismiss();
    auto ask = std::make_unique<detail::Ask>(view);
    ask->keyboard = true;
    detail::ask_page(std::move(ask));
}

inline void close() { detail::dismiss(); }
inline void close(WebKitWebView* view) {
    if (view && (detail::state().view == view || detail::state().asked == view)) detail::dismiss();
}

}  // namespace horeyeus::gtk_selection_bar
