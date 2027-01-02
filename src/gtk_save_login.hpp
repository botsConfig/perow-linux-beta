#pragma once
// Offer to save a password at sign-in, browser side of the Linux port: the guard of the held form, the login that waits
// for an answer, and the question bar. The scripts that find the sent form, the choice of fields and the words come from
// save_login.hpp. Nothing is asked of the engine's form request but to send it: it crashes on a form without a text field.
// A password is held in memory only and wiped when the question ends; it is never logged, stored in a setting or shown.

#include "save_login_api.hpp"
#include "save_login_waiting.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

#ifdef __linux__
#include "app_alive.hpp"
#include "gtk_bar_stack.hpp"
#include "gtk_committed_uri.hpp"
#include "gtk_webkit_abi.hpp"
#include "script_set.hpp"
#include "ui_i18n.hpp"

#include <cstring>
#include <memory>
#include <vector>
#endif

namespace horeyeus::save_login_ui {

inline constexpr unsigned kScanWaitMs = 400;       // longest a sign-in waits for the page to be read
inline constexpr const char* kWorld = "horeyeus_vault";  // the script world of the listener and of the scan

// Lets a held form go exactly once: on the answer of the scan, on the timeout or, through the destructor, on an error path.
class SubmitGuard {
public:
    explicit SubmitGuard(std::function<void()> submit) : submit_(std::move(submit)) {}
    SubmitGuard(const SubmitGuard&) = delete;
    SubmitGuard& operator=(const SubmitGuard&) = delete;
    ~SubmitGuard() { fire(); }
    bool fire() {  // true only for the call that submitted
        if (!submit_) return false;
        std::function<void()> go;
        go.swap(submit_);
        go();
        return true;
    }

private:
    std::function<void()> submit_;
};

// The answer of the scan is there, or its error: the sign-in goes on. An offer needs a scan that came while the form was
// still held (not after the 400 ms fallback) and that has a text.
inline bool may_offer(SubmitGuard& guard, const std::string& scan_json) {
    const bool in_time = guard.fire();
    return in_time && !scan_json.empty();
}

#ifdef __linux__
// What the browser window gives this file. All calls run on the GTK thread.
struct Host {
    UserConfig* config = nullptr;
    GtkWidget* root_box = nullptr;
    std::function<GtkWidget*()> bar_above;  // the bar goes right under this one
    std::function<Vault*()> vault;
    std::function<void(const std::string&)> toast;
    std::function<void()> open_passwords;
    // The tab box of a view's tab and what kind of tab it is; nullptr when the view is not a tab's.
    std::function<GtkWidget*(WebKitWebView*, bool& isolated, bool& tor, bool& udp)> tab_of;
    // The views on the screen: that of the tab in front and, with split screen, the one beside it.
    std::function<std::vector<WebKitWebView*>()> in_front;
};

struct Prompt {
    Host host;
    Questions questions;
    GtkWidget* bar = nullptr;
    GtkWidget* label = nullptr;
    GtkWidget* yes = nullptr;
};
inline Prompt& prompt() {
    static Prompt p;
    return p;
}
inline bool app_is_alive() { return app_alive_flag() && app_alive_flag()->load(); }
inline int64_t now_ms() { return g_get_monotonic_time() / 1000; }
inline uint64_t key_of(GtkWidget* tab_box) { return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(tab_box)); }

inline void bar_hide() {
    Prompt& p = prompt();
    if (p.label) gtk_label_set_text(reinterpret_cast<GtkLabel*>(p.label), "");  // it names the user
    if (p.bar) gtk_widget_hide(p.bar);
}
inline void show_bar();
// The login that waited for a tab on the screen becomes the question, when there is one.
inline void promote() {
    Prompt& p = prompt();
    if (!p.host.in_front || p.questions.aside.empty()) return;
    for (WebKitWebView* view : p.host.in_front()) {
        bool isolated = false, tor = false, udp = false;
        GtkWidget* tab_box = view ? p.host.tab_of(view, isolated, tor, udp) : nullptr;
        if (!tab_box) continue;
        const auto now = [&p](const save_login::Login& login) { return offer_now(*p.host.config, p.host.vault(), login); };
        if (p.questions.next(key_of(tab_box), now_ms(), now)) {
            show_bar();
            return;
        }
    }
}
// Another tab came to the front.
inline void front_changed() {
    if (app_is_alive()) promote();
}
// The question is over: answered or closed.
inline void end() {
    prompt().questions.end();
    bar_hide();
    promote();
}
// Wipes what is past its five minutes; the timers call it.
inline void expire() {
    Prompt& p = prompt();
    p.questions.expire(now_ms());
    if (!app_is_alive() || !p.questions.asked.empty()) return;
    bar_hide();
    promote();
}
inline void expire_after_life() {
    g_timeout_add(static_cast<guint>(kLifeMs), +[](gpointer) -> gboolean {
        expire();
        return 0;
    }, nullptr);
}

// Save or Update, from the bar or from quick find. false = there is nothing to save.
inline bool answer() {
    Prompt& p = prompt();
    if (!p.questions.asked.live(now_ms())) {
        bar_hide();
        return false;
    }
    if (!p.host.config->password_manager_enabled) {
        end();
        p.host.toast("Password Manager is turned off.");
        return true;
    }
    Vault* vault = p.host.vault();
    if (vault && vault->unlocked()) {
        const std::string said = store(*vault, p.questions.asked.login);
        end();
        p.host.toast(said);
        return true;
    }
    p.questions.wait_for_unlock(now_ms());
    expire_after_life();
    bar_hide();
    p.host.open_passwords();
    p.host.toast("Unlock your passwords to finish saving.");
    return true;
}

// After the vault was unlocked or created: the login chosen for saving goes in.
inline void vault_opened() {
    Prompt& p = prompt();
    if (!p.questions.asked.live(now_ms()) || !p.questions.asked.for_unlock) return;
    Vault* vault = p.host.vault();
    if (!vault || !vault->unlocked()) return;
    const std::string said = store(*vault, p.questions.asked.login);
    end();
    p.host.toast(said);
}

inline void never_for_site() {
    Prompt& p = prompt();
    if (p.questions.asked.live(now_ms())) {
        if (save_login::never_ask(*p.host.config, p.questions.asked.login.host)) p.host.config->save();
        else p.host.toast("This site could not be added to the list.");
    }
    end();
}

inline void show_bar() {
    Prompt& p = prompt();
    if (!p.bar) {
        if (!p.host.root_box) return;
        p.bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_set_name(p.bar, "site-bar");
        p.label = gtk_label_new("");
        gtk_widget_set_name(p.label, "site-bar-lbl");
        gtk_label_set_xalign(reinterpret_cast<GtkLabel*>(p.label), 0.0f);
        gtk_label_set_ellipsize(reinterpret_cast<GtkLabel*>(p.label), 2);  // middle: a long user name never hides the site
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(p.bar), p.label, 1, 1, 0);
        const auto button = [&p](const char* text, GCallback clicked) {
            GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(text).c_str());
            gtk_style_context_add_class(gtk_widget_get_style_context(b), "plain-btn");
            gtk_style_context_add_class(gtk_widget_get_style_context(b), "soft-btn");
            g_signal_connect_data(b, "clicked", clicked, nullptr, nullptr, 0);
            gtk_box_pack_start(reinterpret_cast<GtkBox*>(p.bar), b, 0, 0, 0);
            return b;
        };
        p.yes = button("Save", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { if (app_is_alive()) answer(); }));
        gtk_style_context_remove_class(gtk_widget_get_style_context(p.yes), "soft-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(p.yes), "main-btn");
        button("Never for this site",
               reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { if (app_is_alive()) never_for_site(); }));
        GtkWidget* close = bar_stack::close_button();
        g_signal_connect_data(close, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { if (app_is_alive()) end(); }),
                              nullptr, nullptr, 0);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(p.bar), close, 0, 0, 0);
        gtk_widget_set_tooltip_text(close, ui_i18n::say("Close").c_str());
        horeyeus_signal_connect(p.bar, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer) {
            prompt().bar = prompt().label = prompt().yes = nullptr;
        }), nullptr);
        bar_stack::add(bar_stack::kSaveLogin, p.bar, 1);
    }
    gtk_button_set_label(reinterpret_cast<GtkButton*>(p.yes),
                         ui_i18n::say(p.questions.asked.offer.kind == save_login::Offer::Update ? "Update" : "Save").c_str());
    gtk_label_set_text(reinterpret_cast<GtkLabel*>(p.label), ui_i18n::say(p.questions.asked.offer.text).c_str());
    gtk_widget_set_no_show_all(p.bar, 0);
    gtk_widget_show_all(p.bar);
    gtk_widget_set_no_show_all(p.bar, 1);
}

// A sign-in was read from this view: ask, unless the vault already holds it. A new question replaces the old one; the
// one of a tab that is not on the screen waits until it is.
inline void ask(WebKitWebView* view, const save_login::Login& login) {
    Prompt& p = prompt();
    bool isolated = false, tor = false, udp = false;
    GtkWidget* tab_box = p.host.tab_of(view, isolated, tor, udp);
    if (!tab_box) return;  // the tab closed meanwhile
    const save_login::Offer offer = offer_now(*p.host.config, p.host.vault(), login);
    if (offer.kind == save_login::Offer::None) return;
    bool in_front = false;
    for (WebKitWebView* shown : p.host.in_front()) in_front = in_front || shown == view;
    if (p.questions.sign_in(key_of(tab_box), login, offer, in_front, now_ms())) show_bar();
    if (!g_object_get_data(reinterpret_cast<GObject*>(tab_box), "pw-save-question")) {
        g_object_set_data(reinterpret_cast<GObject*>(tab_box), "pw-save-question", tab_box);
        g_signal_connect_data(tab_box, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* w, gpointer) {
            Prompt& q = prompt();
            q.questions.tab_closed(key_of(w));
            if (app_is_alive() && q.questions.asked.empty()) bar_hide();
        }), nullptr, nullptr, 0);
    }
    expire_after_life();
}

// A form that is held while the page is asked which of its fields are passwords.
struct Scan {
    std::shared_ptr<SubmitGuard> guard;
    std::shared_ptr<std::atomic<bool>> alive;
};

// The address a sign-in on this view is judged by: that of the page shown, never one still loading (that one may be the
// https version of an http page, or another website). The browser's word, never the page's. "" = no offer.
inline std::string sign_in_address(const UserConfig& cfg, WebKitWebView* view, bool isolated, bool tor, bool udp) {
    const std::string shown = committed_uri(view);
    return save_login::may_ask(cfg, shown, isolated, tor, udp) ? shown : std::string();
}

// Runs for the main frame of the sending view, in the script world "horeyeus_vault". The answer holds the password: it
// is never logged and our two copies of it are wiped here, whatever comes of it.
inline void on_scanned(GObject* source, GAsyncResult* result, gpointer data) {
    std::unique_ptr<Scan> scan(static_cast<Scan*>(data));
    auto* view = reinterpret_cast<WebKitWebView*>(source);
    GError* err = nullptr;
    JSCValue* value = webkit_web_view_evaluate_javascript_finish(view, result, &err);
    std::string json;
    if (value && jsc_value_is_string(value)) {
        if (gchar* s = jsc_value_to_string(value)) {
            json.assign(s, strnlen(s, 64 * 1024));
            passkeys::secure_wipe(s, std::strlen(s));
            g_free(s);
        }
    }
    if (value) g_object_unref(value);
    if (err) g_error_free(err);
    const bool offer = may_offer(*scan->guard, json) && scan->alive && scan->alive->load();
    save_login::Login login;
    // The tab's address as it is now: the values have to be of exactly that website.
    Prompt& p = prompt();
    bool isolated = false, tor = false, udp = false;
    const bool found = offer && p.host.tab_of(view, isolated, tor, udp) &&
                       save_login::pick(sign_in_address(*p.host.config, view, isolated, tor, udp), json, login);
    Vault::wipe(json);
    if (found) ask(view, login);
    Vault::wipe(login.user);
    Vault::wipe(login.password);
}

// A form is about to be sent. The request submits itself when nobody keeps a reference, so every early return lets it go.
inline void on_submit_form(WebKitWebView* view, WebKitFormSubmissionRequest* request) {
    Prompt& p = prompt();
    bool isolated = false, tor = false, udp = false;
    if (!p.host.tab_of(view, isolated, tor, udp)) return;
    if (sign_in_address(*p.host.config, view, isolated, tor, udp).empty()) return;
    auto scan = std::make_unique<Scan>();
    scan->alive = app_alive_flag();
    g_object_ref(request);
    scan->guard = std::make_shared<SubmitGuard>([request]() {
        webkit_form_submission_request_submit(request);
        g_object_unref(request);
    });
    g_timeout_add(kScanWaitMs, +[](gpointer d) -> gboolean {
        std::unique_ptr<std::shared_ptr<SubmitGuard>> guard(static_cast<std::shared_ptr<SubmitGuard>*>(d));
        (*guard)->fire();
        return 0;
    }, new std::shared_ptr<SubmitGuard>(scan->guard));
    const std::string script = save_login::scan_script();
    webkit_web_view_evaluate_javascript(view, script.c_str(), -1, kWorld, nullptr, nullptr, on_scanned, scan.release());
}

// The listener of the sign-in, for a tab that may be asked: a user script of the main frame in the vault's script world.
// Called whenever the scripts of a content manager are built anew.
inline void watch(WebKitUserContentManager* manager) {
    // WebKit throws a named script world away, with everything a script left in it, once nothing holds it. A message
    // handler (never used; page scripts cannot reach it) holds the world for as long as the tab lives.
    if (!g_object_get_data(manager, "pw-vault-world")) {
        webkit_user_content_manager_register_script_message_handler_in_world(manager, "perowVault", kWorld);
        g_object_set_data(manager, "pw-vault-world", manager);
    }
    const std::string source = save_login::listen_script();
    if (script_set::collect({source, false, false, kWorld, {}, {}})) return;
    WebKitUserScript* script = webkit_user_script_new_for_world(source.c_str(), WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
        WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, kWorld, nullptr, nullptr);
    webkit_user_content_manager_add_script(manager, script);
    webkit_user_script_unref(script);
}

inline void attach(WebKitWebView* view, Host host) {
    prompt().host = std::move(host);
    horeyeus_signal_connect(view, "submit-form", reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitFormSubmissionRequest* r, gpointer) {
        if (app_is_alive()) on_submit_form(v, r);
    }), nullptr);
}
#endif  // __linux__

}  // namespace horeyeus::save_login_ui
