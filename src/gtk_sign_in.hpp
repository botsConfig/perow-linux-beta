#pragma once
// Sign in with one click, the GTK side (by roman a. s. arco). The list under the key button, the dot on it and the
// watcher's messages. Everything a page says is only a reason to look: website, logins and rules come from the browser
// (Host) at that moment. No user name goes to a page, nothing is filled without a click, no form is sent. The master
// password is read once from its field, the copy is overwritten after use and the field is emptied, also on closing.

#include "gtk_sign_in_api.hpp"

#ifdef __linux__
#include "app_alive.hpp"
#include "gtk_icons.hpp"
#include "gtk_page_question.hpp"
#include "passkeys.hpp"
#include "script_set.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>

namespace horeyeus::gtk_sign_in {

namespace detail {

inline constexpr const char* kTab = "pw-sign-in";            // on a view: its Tab
inline constexpr const char* kViewOf = "pw-sign-in-view";    // on a content manager: the view its messages are from
inline constexpr const char* kWatched = "pw-sign-in-world";  // on a content manager: handler and signal are there
inline constexpr const char* kHookOnly = "pw-sign-in-hook-only";  // on a content manager: no list, no dot
inline constexpr const char* kList = "pw-sign-in-list";      // on the popover
inline constexpr const char* kId = "pw-sign-in-id";          // on a row: the id of its login
inline constexpr unsigned kUnlockAfterMs = 40;               // the disabled field is drawn before the key is derived
inline constexpr std::chrono::seconds kTabReaches{2};        // the field Tab went to reports itself within this time

struct Tab {
    WebKitWebView* view = nullptr;
    GtkWidget* key = nullptr;
    Host host;
    bool has_field = false, shown_here = false;
    std::chrono::steady_clock::time_point tabbed_until{};  // Tab closed the list: until then the next field opens it
};

// The open list, one at a time. Owned by its popover.
struct List {
    uint64_t number = 0;
    WebKitWebView* view = nullptr;
    GtkWidget *key = nullptr, *pop = nullptr, *box = nullptr, *entry = nullptr, *unlock = nullptr, *error = nullptr;
    std::vector<GtkWidget*> stops;  // what Up, Down and Tab go through
    Host host;
    std::string site;
    bool by_hand = false, on_key = false, busy = false, had_focus = false, closed = false;
    GtkWidget* armed = nullptr;  // the button a press key went down on, until the key comes up
    guint armed_key = 0;
};

// The key inside the address field: the list hangs on it when the toolbar button is not there, and `saved` says whether
// the page in front has a saved login.
struct AddressKey {
    GtkWidget* key = nullptr;
    std::function<void(bool)> saved;
};
inline AddressKey& address_key() {
    static AddressKey k;
    return k;
}
inline List*& open_list() {
    static List* list = nullptr;
    return list;
}
inline bool& unlock_offered() {  // the locked list came by itself, once per start
    static bool offered = false;
    return offered;
}
inline bool app_is_alive() { return app_alive_flag() && app_alive_flag()->load(); }
inline GtkWidget* widget_of(WebKitWebView* view) { return reinterpret_cast<GtkWidget*>(view); }
inline Tab* tab_of(WebKitWebView* view) { return view ? static_cast<Tab*>(g_object_get_data(view, kTab)) : nullptr; }

inline WebKitUserContentManager* manager_of(WebKitWebView* view) {
    using Fn = WebKitUserContentManager* (*)(WebKitWebView*);
    static const auto get = reinterpret_cast<Fn>(dlsym(RTLD_DEFAULT, "webkit_web_view_get_user_content_manager"));
    return get ? get(view) : nullptr;
}

// The browser's word about this view now. False: it is not the tab in front.
inline bool ask(Tab& tab, sign_in::State& state, std::string& site, const char* word) {
    state = sign_in::State{};
    if (!app_is_alive() || !tab.host.state || !tab.host.state(tab.view, state, site)) return false;
    state.word = word;
    state.shown_here = state.shown_here || tab.shown_here;
    state.unlock_offered = state.unlock_offered || unlock_offered();
    return true;
}

inline void add_class(GtkWidget* w, const char* name) { gtk_style_context_add_class(gtk_widget_get_style_context(w), name); }

inline void set_dot(GtkWidget* key, bool on) {
    if (!key) return;
    GtkStyleContext* style = gtk_widget_get_style_context(key);
    if (on) gtk_style_context_add_class(style, "sign-in-dot");
    else gtk_style_context_remove_class(style, "sign-in-dot");
    gtk_widget_set_tooltip_text(
        key, ui_i18n::say(on ? "Password manager: this page has a sign-in field" : "Password manager").c_str());
}

inline void refresh_dot(Tab& tab) {
    sign_in::State state;
    std::string site;
    if (!ask(tab, state, site, "seen")) return;  // the button shows the tab in front
    if (address_key().saved) address_key().saved(state.logins > 0);
    set_dot(tab.key, tab.has_field && sign_in::decide(state) == sign_in::Show::Dot);
}

// Empties the master password field; GTK overwrites the text it gives up.
inline void empty_field(List& list) {
    if (list.entry) gtk_entry_set_text(reinterpret_cast<GtkEntry*>(list.entry), "");
}

// Closes the list. `to_page` gives the keyboard back to the page (Escape, a row).
inline void close(List* list, bool to_page) {
    if (!list || list->closed) return;
    list->closed = true;
    if (open_list() == list) open_list() = nullptr;
    empty_field(*list);
    if (list->on_key && list->key)
        gtk_style_context_remove_class(gtk_widget_get_style_context(list->key), "panel-active");
    GtkWidget* pop = list->pop;
    GtkWidget* view = widget_of(list->view);
    if (!pop) return;
    g_object_ref(pop);
    g_object_ref(view);
    // Unmapped: it is off the screen already and the window may be going away. A popdown here would then give the
    // keyboard to a widget that is being destroyed.
    if (gtk_widget_get_mapped(pop)) gtk_popover_popdown(reinterpret_cast<GtkPopover*>(pop));
    if (to_page) gtk_widget_grab_focus(view);
    g_object_unref(view);
    g_idle_add(+[](gpointer p) -> gboolean {
        gtk_widget_destroy(static_cast<GtkWidget*>(p));
        g_object_unref(p);
        return 0;
    }, pop);
}
inline void close_open(bool to_page) { close(open_list(), to_page); }

inline GtkWidget* label(const std::string& shown, const char* css_class) {
    GtkWidget* l = gtk_label_new(shown.c_str());
    if (css_class) add_class(l, css_class);
    gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(l), 0.0f);
    return l;
}
inline GtkWidget* wrapped(const std::string& shown, const char* css_class) {
    GtkWidget* l = label(shown, css_class);
    gtk_label_set_line_wrap(reinterpret_cast<GtkLabel*>(l), 1);
    gtk_label_set_line_wrap_mode(reinterpret_cast<GtkLabel*>(l), 2);  // PANGO_WRAP_WORD_CHAR: a long host is never cut
    gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(l), 30);
    return l;
}
inline void pack(GtkWidget* box, GtkWidget* w) { gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), w, 0, 0, 0); }

// A text button with an outline.
inline GtkWidget* text_button(const char* text, bool main) {
    GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(text).c_str());
    add_class(b, "plain-btn");
    if (main) add_class(b, "sign-in-main");
    return b;
}

// Icon and one line, as in the menu. The name of a login is cut in the middle, whole in the tooltip.
inline GtkWidget* row(const char* icon, const std::string& shown, bool muted) {
    GtkWidget* b = gtk_button_new();
    add_class(b, "menu-row");
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget* image = gtk_icons::make(icon, false, 18);
    add_class(image, "icon-sm");
    pack(line, image);
    GtkWidget* text = label(shown, muted ? "menu-key" : nullptr);
    gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(text), 2);  // PANGO_ELLIPSIZE_MIDDLE
    gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(text), 1);  // a long name never widens the list
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(line), text, 1, 1, 0);
    gtk_container_add(reinterpret_cast<GtkContainer*>(b), line);
    return b;
}

inline void on_clicked(GtkWidget* button, void (*fn)(GtkWidget*, List*), List* list) {
    g_object_set_data(button, "pw-sign-in-do", reinterpret_cast<gpointer>(fn));
    g_signal_connect_data(button, "clicked", reinterpret_cast<GCallback>(+[](GtkButton* b, gpointer d) {
        auto* l = static_cast<List*>(d);
        auto run = reinterpret_cast<void (*)(GtkWidget*, List*)>(g_object_get_data(b, "pw-sign-in-do"));
        if (app_is_alive() && !l->closed && run) run(reinterpret_cast<GtkWidget*>(b), l);
    }), list, nullptr, 0);
}

inline void row_chosen(GtkWidget* button, List* list) {
    const auto* id = static_cast<const std::string*>(g_object_get_data(button, kId));
    if (!id) return;
    const std::string chosen = *id;
    const auto fill = list->host.fill;
    Tab* tab = tab_of(list->view);
    sign_in::State state;
    std::string site;
    // Filling works on the tab in front: a list of another tab does nothing.
    const bool front = tab && ask(*tab, state, site, "");
    close(list, true);
    if (front && fill) fill(chosen);
}

inline void set_up_or_manage(GtkWidget*, List* list) {
    const auto go = list->host.open_passwords;
    close(list, false);
    if (go) go();
}

inline void lock_chosen(GtkWidget*, List* list) {
    const auto lock = list->host.lock;
    close(list, true);
    if (lock) lock();
}

inline void submit_unlock(List* list);
inline void contents(List& list, const sign_in::State& state);

// Rows of the saved logins, or the sentence that there are none.
inline void add_logins(List& list) {
    std::vector<sign_in::Row> logins;
    if (list.host.logins) logins = sign_in::rows(list.host.logins(list.by_hand));
    if (logins.empty()) {
        GtkWidget* note = wrapped(ui_i18n::say(sign_in::nothing_for(list.site)), "sign-in-note");
        add_class(note, "menu-key");
        pack(list.box, note);
        return;
    }
    pack(list.box, wrapped(ui_i18n::say(sign_in::title_for(list.site)), "menu-group-lbl"));
    GtkWidget* rows_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    for (const auto& login : logins) {
        const bool unnamed = login.name.empty();
        const std::string shown = unnamed ? ui_i18n::say("(no username)") : login.name;
        GtkWidget* b = row("user", shown, unnamed);
        add_class(b, "sign-in-row");
        g_object_set_data_full(b, kId, new std::string(login.id), +[](gpointer p) { delete static_cast<std::string*>(p); });
        if (!unnamed) gtk_widget_set_tooltip_text(b, shown.c_str());
        page_question_gtk::set_accessible(b, ui_i18n::say("Sign in as " + shown), false);
        on_clicked(b, row_chosen, &list);
        pack(rows_box, b);
        list.stops.push_back(b);
    }
    if (logins.size() <= sign_in::kRowsShown) {
        pack(list.box, rows_box);
        return;
    }
    GtkWidget* scroller = gtk_scrolled_window_new(nullptr, nullptr);
    auto* window = reinterpret_cast<GtkScrolledWindow*>(scroller);
    gtk_scrolled_window_set_policy(window, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(reinterpret_cast<GtkContainer*>(scroller), rows_box);
    pack(list.box, scroller);
    // The focused row scrolls into view.
    using FocusFn = void (*)(GtkContainer*, GtkAdjustment*);
    static const auto follow = reinterpret_cast<FocusFn>(dlsym(RTLD_DEFAULT, "gtk_container_set_focus_vadjustment"));
    if (follow) follow(reinterpret_cast<GtkContainer*>(rows_box), gtk_scrolled_window_get_vadjustment(window));
    // Six rows high, as high as they are in this theme and scale.
    using HeightFn = void (*)(GtkWidget*, gint*, gint*);
    static const auto height_of = reinterpret_cast<HeightFn>(dlsym(RTLD_DEFAULT, "gtk_widget_get_preferred_height"));
    gtk_widget_show_all(scroller);
    gint least = 0, natural = 0;
    if (height_of) height_of(rows_box, &least, &natural);
    const int high = natural > 0 ? natural * static_cast<int>(sign_in::kRowsShown) / static_cast<int>(logins.size()) : 228;
    gtk_scrolled_window_set_propagate_natural_height(window, 1);
    gtk_scrolled_window_set_max_content_height(window, high);
}

inline void add_unlock(List& list) {
    const std::string title = ui_i18n::say("Unlock your passwords to sign in");
    pack(list.box, wrapped(title, "menu-group-lbl"));
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    list.entry = gtk_entry_new();
    auto* entry = reinterpret_cast<GtkEntry*>(list.entry);
    gtk_entry_set_visibility(entry, 0);
    gtk_entry_set_width_chars(entry, 1);
    const std::string name = ui_i18n::say("Master password");
    gtk_entry_set_placeholder_text(entry, name.c_str());
    page_question_gtk::set_accessible(list.entry, name, false);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(line), list.entry, 1, 1, 0);
    list.unlock = text_button("Unlock", true);
    gtk_widget_set_sensitive(list.unlock, 0);
    pack(line, list.unlock);
    pack(list.box, line);
    list.error = wrapped("", "sign-in-error");
    gtk_widget_set_no_show_all(list.error, 1);
    pack(list.box, list.error);
    list.stops.push_back(list.entry);
    list.stops.push_back(list.unlock);
    List* l = &list;
    horeyeus_signal_connect(list.entry, "changed", reinterpret_cast<GCallback>(+[](GtkEditable*, gpointer d) {
        auto* s = static_cast<List*>(d);
        if (s->closed || s->busy || !s->entry) return;
        const gchar* text = gtk_entry_get_text(reinterpret_cast<GtkEntry*>(s->entry));
        const bool typed = text && *text;
        if (s->unlock) gtk_widget_set_sensitive(s->unlock, typed ? 1 : 0);
        if (typed && s->error) gtk_widget_hide(s->error);
    }), l);
    horeyeus_signal_connect(list.entry, "activate", reinterpret_cast<GCallback>(+[](GtkEntry*, gpointer d) {
        submit_unlock(static_cast<List*>(d));
    }), l);
    // A list that came by itself has no keyboard: a click into the field gives it one.
    horeyeus_signal_connect(list.entry, "button-press-event", reinterpret_cast<GCallback>(
        +[](GtkWidget* w, GdkEvent*, gpointer d) -> gboolean {
            auto* s = static_cast<List*>(d);
            if (!s->closed && s->pop && !gtk_widget_has_focus(w)) {
                gtk_popover_set_modal(reinterpret_cast<GtkPopover*>(s->pop), 1);
                gtk_widget_grab_focus(w);
            }
            return 0;
        }), l);
    horeyeus_signal_connect(list.entry, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
        auto* s = static_cast<List*>(d);
        empty_field(*s);
        s->entry = nullptr;
    }), l);
    on_clicked(list.unlock, +[](GtkWidget*, List* s) { submit_unlock(s); }, l);
}

inline void add_foot(List& list, bool unlocked) {
    pack(list.box, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    GtkWidget* manage = row("key", ui_i18n::say("Open passwords"), false);
    on_clicked(manage, set_up_or_manage, &list);
    pack(list.box, manage);
    list.stops.push_back(manage);
    GtkWidget* lock = row("lock", ui_i18n::say("Lock"), false);
    gtk_widget_set_sensitive(lock, unlocked ? 1 : 0);
    on_clicked(lock, lock_chosen, &list);
    pack(list.box, lock);
    if (unlocked) list.stops.push_back(lock);
}

// Fills the box for the state the browser reports. Used again in the same popover after unlocking.
inline void contents(List& list, const sign_in::State& state) {
    empty_field(list);
    GList* parts = gtk_container_get_children(reinterpret_cast<GtkContainer*>(list.box));
    for (GList* it = parts; it; it = it->next) gtk_widget_destroy(static_cast<GtkWidget*>(it->data));
    g_list_free(parts);
    list.entry = list.unlock = list.error = list.armed = nullptr;
    list.stops.clear();
    std::string heading;
    if (!state.vault) {
        heading = ui_i18n::say("No passwords are saved yet.");
        pack(list.box, wrapped(heading, "sign-in-note"));
        GtkWidget* set_up = text_button("Set up", true);
        gtk_widget_set_halign(set_up, GTK_ALIGN_START);
        add_class(set_up, "sign-in-setup");
        on_clicked(set_up, set_up_or_manage, &list);
        pack(list.box, set_up);
        list.stops.push_back(set_up);
    } else {
        if (!state.unlocked) add_unlock(list);
        else add_logins(list);
        if (list.by_hand) add_foot(list, state.unlocked);
        heading = ui_i18n::say(!state.unlocked ? std::string("Unlock your passwords to sign in") : sign_in::title_for(list.site));
    }
    page_question_gtk::set_accessible(list.box, heading, false);
    gtk_widget_show_all(list.box);
}

inline void unlock_now(List& list) {
    const gchar* typed = list.entry ? gtk_entry_get_text(reinterpret_cast<GtkEntry*>(list.entry)) : nullptr;
    if (!typed || !list.host.unlock) return;
    const uint64_t number = list.number;
    std::string master(typed);
    empty_field(list);
    const auto unlock = list.host.unlock;
    const std::string error = unlock(master);
    passkeys::secure_wipe(master);
    List* now = open_list();  // the unlock may have changed the window
    if (!now || now->number != number) return;
    now->busy = false;
    Tab* tab = tab_of(now->view);
    sign_in::State state;
    std::string site;
    if (!tab || !ask(*tab, state, site, "")) {
        close(now, false);
        return;
    }
    if (!error.empty() || !state.unlocked) {
        if (now->entry) gtk_widget_set_sensitive(now->entry, 1);
        if (now->error && !error.empty()) {
            const std::string said = ui_i18n::say(error);
            gtk_label_set_text(reinterpret_cast<GtkLabel*>(now->error), said.c_str());
            page_question_gtk::set_accessible(now->error, said, true);
            gtk_widget_show(now->error);
        }
        if (now->entry) gtk_widget_grab_focus(now->entry);
        return;
    }
    now->site = site;
    contents(*now, state);
    if (now->had_focus && !now->stops.empty()) gtk_widget_grab_focus(now->stops.front());
    refresh_dot(*tab);
}

// Enter or "Unlock": field and button are disabled while the key is derived.
inline void submit_unlock(List* list) {
    if (!app_is_alive() || list->closed || list->busy || !list->entry) return;
    const gchar* typed = gtk_entry_get_text(reinterpret_cast<GtkEntry*>(list->entry));
    if (!typed || !*typed) return;
    list->busy = true;
    list->had_focus = gtk_widget_has_focus(list->entry) || (list->unlock && gtk_widget_has_focus(list->unlock));
    gtk_widget_set_sensitive(list->entry, 0);
    if (list->unlock) gtk_widget_set_sensitive(list->unlock, 0);
    g_timeout_add(kUnlockAfterMs, +[](gpointer d) -> gboolean {
        List* now = open_list();  // closed meanwhile: its field is already empty
        if (app_is_alive() && now && now->number == static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d))) unlock_now(*now);
        return 0;
    }, reinterpret_cast<gpointer>(static_cast<uintptr_t>(list->number)));
}

// Up, Down and Tab through what can be pressed.
inline void move_focus(List& list, bool back) {
    std::vector<GtkWidget*> usable;
    for (GtkWidget* w : list.stops) {  // field and "Unlock" are disabled at times
        if ((w == list.entry || w == list.unlock) && list.busy) continue;
        if (w == list.unlock && list.entry && !*gtk_entry_get_text(reinterpret_cast<GtkEntry*>(list.entry))) continue;
        usable.push_back(w);
    }
    if (usable.empty()) return;
    GtkWidget* window = gtk_widget_get_toplevel(list.pop);
    GtkWidget* focus = gtk_window_get_focus(reinterpret_cast<GtkWindow*>(window));
    const size_t at = static_cast<size_t>(std::find(usable.begin(), usable.end(), focus) - usable.begin());
    const size_t n = usable.size();
    const size_t to = at == n ? (back ? n - 1 : 0) : (at + (back ? n - 1 : 1)) % n;
    gtk_widget_grab_focus(usable[to]);
}

inline sign_in::PressKeys& press_keys() {
    static sign_in::PressKeys keys;
    return keys;
}

// Told of every key before the window or a popover gets it: also of the press that opens the list.
inline void watch_press_keys() {
    using Snooper = gint (*)(GtkWidget*, GdkEvent*, gpointer);
    using Install = guint (*)(Snooper, gpointer);
    static const auto install = reinterpret_cast<Install>(dlsym(RTLD_DEFAULT, "gtk_key_snooper_install"));
    static bool done = false;
    if (done || !install) return;
    done = true;
    install(+[](GtkWidget*, GdkEvent* event, gpointer) -> gint {
        guint keyval = 0;
        gdk_event_get_keyval(event, &keyval);
        if (gdk_event_get_event_type(event) == 8 /* GDK_KEY_PRESS */) press_keys().press(keyval, gdk_event_get_time(event));
        else press_keys().release(keyval);
        return 0;  // only looks
    }, nullptr);
}

// A button of the list (a row, "Open passwords", "Lock", "Unlock", "Set up"): every one made by on_clicked.
inline bool is_action(GtkWidget* w) { return w && g_object_get_data(w, "pw-sign-in-do"); }

// While the list holds the keyboard it sees the keys before the window: no shortcut fires while a password is typed.
inline gboolean on_list_key(GtkWidget*, GdkEvent* event, gpointer data) {
    auto* list = static_cast<List*>(data);
    if (!app_is_alive() || list->closed) return 0;
    guint keyval = 0, state = 0;
    gdk_event_get_keyval(event, &keyval);
    gdk_event_get_state(event, &state);
    const bool chord = (state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) != 0;
    if (keyval == GDK_KEY_Escape && !chord) {
        close(list, true);
        return 1;
    }
    const bool tab = keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab;
    if (!chord && (tab || keyval == GDK_KEY_Up || keyval == GDK_KEY_Down)) {
        move_focus(*list, keyval == GDK_KEY_Up || keyval == GDK_KEY_ISO_Left_Tab || (tab && (state & GDK_SHIFT_MASK)));
        return 1;
    }
    if (chord) return 0;
    GtkWidget* window = gtk_widget_get_toplevel(list->pop);
    GtkWidget* focus = gtk_window_get_focus(reinterpret_cast<GtkWindow*>(window));
    if (!focus || !gtk_widget_is_ancestor(focus, list->pop)) return 0;
    // A button is pressed by the window's key bindings, which never come to this event: done here, on release, as a
    // click does it. The list is gone by then, so a held key does not go on to the page and send its form.
    if (is_action(focus) && sign_in::PressKeys::one_of(keyval)) {
        if (press_keys().fresh(keyval)) {
            list->armed = focus;
            list->armed_key = keyval;
        }
        return 1;
    }
    gtk_widget_event(focus, event);
    return 1;
}

inline gboolean on_list_key_release(GtkWidget*, GdkEvent* event, gpointer data) {
    auto* list = static_cast<List*>(data);
    guint keyval = 0;
    gdk_event_get_keyval(event, &keyval);
    if (app_is_alive() && !list->closed && list->armed && keyval == list->armed_key) {
        GtkWidget* button = list->armed;
        list->armed = nullptr;
        GtkWidget* window = gtk_widget_get_toplevel(list->pop);
        if (gtk_window_get_focus(reinterpret_cast<GtkWindow*>(window)) == button)
            gtk_button_clicked(reinterpret_cast<GtkButton*>(button));
        return 1;
    }
    // A released Shift or Ctrl stays here: the browser never saw the keys in between.
    return (keyval >= 0xffe1 && keyval <= 0xffee) || keyval == 0xfe03;  // Shift .. Hyper, AltGr
}

// A popover or menu inside this window takes over: the list goes. A menu of its own field is in a window of its own.
inline void on_shadowed(GtkWidget* pop, gboolean was_grabbed, gpointer data) {
    if (was_grabbed) return;
    using GrabFn = GtkWidget* (*)();
    static const auto current = reinterpret_cast<GrabFn>(dlsym(RTLD_DEFAULT, "gtk_grab_get_current"));
    GtkWidget* grab = current ? current() : nullptr;
    if (!grab || grab == pop || gtk_widget_is_ancestor(grab, pop)) return;
    if (gtk_widget_get_toplevel(grab) == gtk_widget_get_toplevel(pop)) close(static_cast<List*>(data), false);
}

inline void show(Tab& tab, const sign_in::State& state, const std::string& site, bool by_hand) {
    close_open(false);
    static uint64_t numbers = 0;
    const auto there = [](GtkWidget* w) { return w && gtk_widget_get_visible(w) && gtk_widget_get_mapped(w); };
    GtkWidget* key = there(tab.key) ? tab.key : address_key().key;
    const bool on_key = there(key);
    auto* list = new List;
    list->number = ++numbers;
    list->view = tab.view;
    list->key = key;
    list->host = tab.host;
    list->site = site;
    list->by_hand = by_hand;
    list->on_key = on_key;
    list->pop = gtk_popover_new(on_key ? key : widget_of(tab.view));
    auto* popover = reinterpret_cast<GtkPopover*>(list->pop);
    g_object_set_data_full(list->pop, kList, list, +[](gpointer p) { delete static_cast<List*>(p); });
    gtk_widget_set_name(list->pop, "sign-in-pop");
    add_class(list->pop, "menu-popover");
    gtk_popover_set_position(popover, GTK_POS_BOTTOM);
    if (!on_key) {  // the button has no room: the upper right corner of the page
        const GtkAllocation corner{std::max(0, gtk_widget_get_allocated_width(widget_of(tab.view)) - 24), 0, 1, 1};
        gtk_popover_set_pointing_to(popover, &corner);
    }
    gtk_popover_set_modal(popover, by_hand ? 1 : 0);  // by itself it takes neither the keyboard nor the next click
    list->box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    add_class(list->box, "sign-in-box");
    gtk_container_add(reinterpret_cast<GtkContainer*>(list->pop), list->box);
    open_list() = list;
    contents(*list, state);
    horeyeus_signal_connect(list->pop, "key-press-event", reinterpret_cast<GCallback>(on_list_key), list);
    horeyeus_signal_connect(list->pop, "key-release-event", reinterpret_cast<GCallback>(on_list_key_release), list);
    horeyeus_signal_connect(list->pop, "grab-notify", reinterpret_cast<GCallback>(on_shadowed), list);
    // A click elsewhere, or the button or view it belongs to goes away.
    for (const char* signal : {"closed", "unmap"}) {
        horeyeus_signal_connect(list->pop, signal, reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
            close(static_cast<List*>(d), false);
        }), list);
    }
    gtk_popover_popup(popover);
    if (on_key) add_class(key, "panel-active");
    tab.shown_here = true;
    if (by_hand) {
        if (!list->stops.empty()) gtk_widget_grab_focus(list->stops.front());
    } else if (state.vault && !state.unlocked) {
        unlock_offered() = true;
    }
}

// A word from the watcher of the view that owns this content manager.
inline void on_message(WebKitUserContentManager* manager, WebKitJavascriptResult* result, gpointer) {
    if (!app_is_alive() || !result) return;
    auto* view = static_cast<WebKitWebView*>(g_object_get_data(manager, kViewOf));
    Tab* tab = tab_of(view);
    JSCValue* value = webkit_javascript_result_get_js_value(result);
    if (!tab || !value || !jsc_value_is_string(value)) return;
    std::string word;
    if (gchar* s = jsc_value_to_string(value)) {
        word.assign(s, strnlen(s, 8));
        g_free(s);
    }
    if (!sign_in::page_word(word)) return;
    if (field_hook()) field_hook()(view);
    if (g_object_get_data(manager, kHookOnly)) return;
    tab->has_field = true;
    sign_in::State state;
    std::string site;
    if (!ask(*tab, state, site, word.c_str())) return;
    if (word == "field" && std::chrono::steady_clock::now() < tab->tabbed_until) {
        tab->tabbed_until = {};
        state.shown_here = state.unlock_offered = false;  // the person did not turn the list down, they went on
    }
    const sign_in::Show what = sign_in::decide(state);
    if ((what == sign_in::Show::List || what == sign_in::Show::Unlock) && !open_list()) show(*tab, state, site, false);
    refresh_dot(*tab);
}

// A list that came by itself goes when the person goes on with the page. With Tab (`by_tab`) it may come again for the
// field Tab reaches; after typing, Escape or a click it stays away until the page is left.
inline void close_by_itself(WebKitWebView* view, bool by_tab) {
    List* list = open_list();
    if (!list || list->by_hand || list->view != view) return;
    close(list, false);
    Tab* tab = by_tab ? tab_of(view) : nullptr;
    if (tab) tab->tabbed_until = std::chrono::steady_clock::now() + kTabReaches;
}

inline void connect_view(WebKitWebView* view) {
    horeyeus_signal_connect(view, "load-changed", reinterpret_cast<GCallback>(
        +[](WebKitWebView* v, WebKitLoadEvent event, gpointer) {
            Tab* tab = tab_of(v);
            if (!app_is_alive() || !tab || event != WEBKIT_LOAD_COMMITTED) return;
            tab->has_field = tab->shown_here = false;
            tab->tabbed_until = {};
            if (open_list() && open_list()->view == v) close_open(false);
            refresh_dot(*tab);
        }), nullptr);
    horeyeus_signal_connect(view, "key-press-event", reinterpret_cast<GCallback>(
        +[](GtkWidget* w, GdkEvent* event, gpointer) -> gboolean {
            guint keyval = 0, state = 0;
            gdk_event_get_keyval(event, &keyval);
            gdk_event_get_state(event, &state);
            const bool modifier = (keyval >= 0xffe1 && keyval <= 0xffee) || keyval == 0xfe03;
            const bool by_tab = (keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) &&
                                !(state & (GDK_CONTROL_MASK | GDK_MOD1_MASK));
            if (app_is_alive() && !modifier) close_by_itself(reinterpret_cast<WebKitWebView*>(w), by_tab);
            return 0;  // the key still goes to the page
        }), nullptr);
    horeyeus_signal_connect(view, "button-press-event", reinterpret_cast<GCallback>(
        +[](GtkWidget* w, GdkEvent*, gpointer) -> gboolean {
            if (app_is_alive()) close_by_itself(reinterpret_cast<WebKitWebView*>(w), false);
            return 0;
        }), nullptr);
    // The keyboard went to another part of the window (the address bar, say), not to the list.
    horeyeus_signal_connect(view, "focus-out-event", reinterpret_cast<GCallback>(
        +[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
            g_idle_add(+[](gpointer) -> gboolean {
                List* list = open_list();
                if (!app_is_alive() || !list || list->by_hand) return 0;
                GtkWidget* window = gtk_widget_get_toplevel(list->pop);
                GtkWidget* focus = gtk_window_get_focus(reinterpret_cast<GtkWindow*>(window));
                if (focus && focus != widget_of(list->view) && !gtk_widget_is_ancestor(focus, list->pop)) close(list, false);
                return 0;
            }, nullptr);
            return 0;
        }), nullptr);
    horeyeus_signal_connect(view, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* w, gpointer) {
        auto* v = reinterpret_cast<WebKitWebView*>(w);
        if (open_list() && open_list()->view == v) close_open(false);
        WebKitUserContentManager* manager = manager_of(v);
        if (manager && g_object_get_data(manager, kViewOf) == v) g_object_set_data(manager, kViewOf, nullptr);
    }), nullptr);
}

}  // namespace detail

// The watcher of a tab: a user script of the main frame in a world of its own. Called whenever the scripts of a content
// manager are built anew.
inline void watch(WebKitUserContentManager* manager) {
    if (!g_object_get_data(manager, detail::kWatched)) {
        // The handler also holds the world: WebKit throws a named script world away once nothing holds it.
        webkit_user_content_manager_register_script_message_handler_in_world(manager, sign_in::kHandler, sign_in::kWorld);
        const std::string signal = std::string("script-message-received::") + sign_in::kHandler;
        horeyeus_signal_connect(manager, signal.c_str(), reinterpret_cast<GCallback>(detail::on_message), nullptr);
        g_object_set_data(manager, detail::kWatched, manager);
    }
    g_object_set_data(manager, detail::kHookOnly, nullptr);
    const std::string source = sign_in::watch_script();
    if (script_set::collect({source, false, false, sign_in::kWorld, {}, {}})) return;
    WebKitUserScript* script = webkit_user_script_new_for_world(source.c_str(), WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
        WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, sign_in::kWorld, nullptr, nullptr);
    webkit_user_content_manager_add_script(manager, script);
    webkit_user_script_unref(script);
}

inline void watch_for_hook(WebKitUserContentManager* manager) {
    watch(manager);
    g_object_set_data(manager, detail::kHookOnly, manager);
}

inline void attach(WebKitWebView* view, GtkWidget* key_button, Host host) {
    if (!view) return;
    detail::watch_press_keys();
    detail::Tab* tab = detail::tab_of(view);
    if (!tab) {
        tab = new detail::Tab;
        g_object_set_data_full(view, detail::kTab, tab, +[](gpointer p) { delete static_cast<detail::Tab*>(p); });
        detail::connect_view(view);
    }
    tab->view = view;
    tab->key = key_button;
    tab->host = std::move(host);
    if (WebKitUserContentManager* manager = detail::manager_of(view)) g_object_set_data(manager, detail::kViewOf, view);
}

inline detail::AddressKey& address_key() { return detail::address_key(); }

// The page in this view has a saved login (false while the passwords are locked or off).
inline bool saved_here(WebKitWebView* view) {
    detail::Tab* tab = detail::tab_of(view);
    if (!tab) return false;
    sign_in::State state;
    std::string site;
    return detail::ask(*tab, state, site, "") && state.logins > 0;
}

// The key button or the shortcut: always opens, with the keyboard in the list.
inline void open(WebKitWebView* view) {
    detail::Tab* tab = detail::tab_of(view);
    if (!tab) return;
    sign_in::State state;
    std::string site;
    if (!detail::ask(*tab, state, site, "")) return;
    detail::show(*tab, state, site, true);
}

// Another tab came to the front, the address changed or the passwords were locked or unlocked: the dot follows.
inline void page_changed(WebKitWebView* view) {
    detail::Tab* tab = detail::tab_of(view);
    if (!tab) return;
    sign_in::State state;
    std::string site;
    if (!detail::ask(*tab, state, site, "seen")) return;  // not in front: the button shows another tab
    if (detail::open_list() && detail::open_list()->view != view) detail::close_open(false);
    detail::refresh_dot(*tab);
}

}  // namespace horeyeus::gtk_sign_in
#endif  // __linux__
