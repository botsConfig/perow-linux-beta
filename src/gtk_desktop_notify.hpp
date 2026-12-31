#pragma once
// Save dialog, window flag and desktop notifications of the Linux port. Included by browser_ui.cpp only.

#include "app_alive.hpp"
#include "gtk_webkit_abi.hpp"
#include "ui_gaps.hpp"
#include "ui_save.hpp"
#include "ui_i18n.hpp"

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus {

// [save] A56/A65: Save page as (MHTML) and Save as PDF. Both ask for the file with a save dialog that confirms an overwrite;
// the suggested name is made from the title through port::sanitize_filename (page_save_name).
static std::string save_dialog_pick(GtkWidget* window, const char* title, const std::string& folder, const std::string& name) {
    GtkFileChooserNative* dlg = gtk_file_chooser_native_new(horeyeus::ui_i18n::say(title).c_str(), reinterpret_cast<GtkWindow*>(window),
                                                            1 /* GTK_FILE_CHOOSER_ACTION_SAVE */, horeyeus::ui_i18n::say("_Save").c_str(), horeyeus::ui_i18n::say("_Cancel").c_str());
    auto* chooser = reinterpret_cast<GtkFileChooser*>(dlg);
    gtk_file_chooser_set_do_overwrite_confirmation(chooser, 1);
    gtk_file_chooser_set_current_folder(chooser, folder.c_str());
    gtk_file_chooser_set_current_name(chooser, name.c_str());
    std::string picked;
    if (gtk_native_dialog_run(reinterpret_cast<GtkNativeDialog*>(dlg)) == -3 /* GTK_RESPONSE_ACCEPT */) {
        if (gchar* n = gtk_file_chooser_get_filename(chooser)) { picked = n; g_free(n); }
    }
    g_object_unref(dlg);
    return picked;
}

// [save] A66/B91: a notice for a window that is not the focused one: the window manager is asked to flag it (urgency hint, shown
// in the task bar or tab bar); the flag is cleared again as soon as the window becomes active. Nothing when it is focused.
static void notice_window_if_unfocused(GtkWidget* window) {
    if (!window || gtk_window_is_active(reinterpret_cast<GtkWindow*>(window))) return;
    static bool connected = false;
    if (!connected) {
        connected = true;
        horeyeus_signal_connect(window, "notify::is-active", reinterpret_cast<GCallback>(+[](GObject* w, void*, gpointer) {
            if (gtk_window_is_active(reinterpret_cast<GtkWindow*>(w))) gtk_window_set_urgency_hint(reinterpret_cast<GtkWindow*>(w), 0);
        }), nullptr);
    }
    gtk_window_set_urgency_hint(reinterpret_cast<GtkWindow*>(window), 1);
}

// [save] A66/B91: a desktop notification through the freedesktop notification service on the session bus (GIO, no new library, no
// GApplication). Everything is asynchronous. `on_click` runs when the user clicks the notice (the "default" action), `on_unavailable`
// when there is no bus or no service (the caller then falls back to the toast and the window flag). Both run on the main thread and
// only while the app is alive. The texts come from web_notice_text/download_notice_text (plain, capped, body escaped).
inline std::map<guint, std::function<void()>>& notice_click_map() {
    static std::map<guint, std::function<void()>> m;
    return m;
}

// [gaps] B91: labelled buttons of a notice (the D-Bus `actions` array): key (what ActionInvoked reports), label, what to run.
struct NoticeAction { std::string key, label; std::function<void()> run; };
inline std::map<guint, std::vector<NoticeAction>>& notice_action_map() {
    static std::map<guint, std::vector<NoticeAction>> m;
    return m;
}

static void desktop_notify(const NoticeText& text, std::function<void()> on_click, std::function<void()> on_unavailable,
                           std::vector<NoticeAction> actions = {}) {
    struct Ctx {
        std::shared_ptr<std::atomic<bool>> alive;
        NoticeText text;
        std::function<void()> click, unavailable;
        std::vector<NoticeAction> actions;  // [gaps] B91
    };
    auto* ctx = new Ctx{app_alive_flag(), text, std::move(on_click), std::move(on_unavailable), std::move(actions)};
    g_bus_get(2 /* G_BUS_TYPE_SESSION */, nullptr, +[](GObject*, GAsyncResult* res, gpointer d) {
        std::unique_ptr<Ctx> c(static_cast<Ctx*>(d));
        GError* err = nullptr;
        GDBusConnection* conn = g_bus_get_finish(res, &err);
        if (err) g_error_free(err);
        const bool alive = c->alive && c->alive->load();
        if (!conn) { if (alive && c->unavailable) c->unavailable(); return; }
        if (!alive) return;
        static bool subscribed = false;
        if (!subscribed) {
            subscribed = true;  // one subscription for the whole run: a click on a notice, and a notice that went away
            g_dbus_connection_signal_subscribe(conn, "org.freedesktop.Notifications", "org.freedesktop.Notifications", "ActionInvoked",
                "/org/freedesktop/Notifications", nullptr, 0,
                +[](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* params, gpointer) {
                    guint id = 0;
                    const gchar* key = nullptr;
                    g_variant_get(params, "(u&s)", &id, &key);
                    // [gaps] B91: "Open" / "Show in folder" buttons: only ids and keys we handed out are acted on, once
                    auto ait = notice_action_map().find(id);
                    if (ait != notice_action_map().end() && key && ui_gaps::notice_action_kind(key) != 0) {
                        std::function<void()> run;
                        for (const auto& a : ait->second) if (a.key == key) run = a.run;
                        notice_action_map().erase(ait);
                        notice_click_map().erase(id);
                        if (run && app_alive_flag() && app_alive_flag()->load()) run();
                        return;
                    }
                    auto it = notice_click_map().find(id);
                    if (it == notice_click_map().end()) return;
                    auto fn = std::move(it->second);
                    notice_click_map().erase(it);
                    if (key && std::string(key) == "default" && app_alive_flag() && app_alive_flag()->load() && fn) fn();
                }, nullptr, nullptr);
            g_dbus_connection_signal_subscribe(conn, "org.freedesktop.Notifications", "org.freedesktop.Notifications", "NotificationClosed",
                "/org/freedesktop/Notifications", nullptr, 0,
                +[](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* params, gpointer) {
                    guint id = 0, reason = 0;
                    g_variant_get(params, "(uu)", &id, &reason);
                    notice_click_map().erase(id);
                    notice_action_map().erase(id);  // [gaps] B91
                }, nullptr, nullptr);
        }
        // [gaps] B91: "default" (a click on the notice) first, then key/label pairs of the buttons
        std::vector<const gchar*> action_strv;
        if (c->click) { action_strv.push_back("default"); action_strv.push_back(""); }
        for (const auto& a : c->actions) { action_strv.push_back(a.key.c_str()); action_strv.push_back(a.label.c_str()); }
        action_strv.push_back(nullptr);
        GVariantBuilder* hints = g_variant_builder_new(reinterpret_cast<const GVariantType*>("a{sv}"));
        g_variant_builder_add(hints, "{sv}", "desktop-entry", g_variant_new_string("perow"));
        GVariant* hints_v = g_variant_builder_end(hints);
        g_variant_builder_unref(hints);
        GVariant* args = g_variant_new("(susss@as@a{sv}i)", "PEROW", 0u, "perow", c->text.summary.c_str(), c->text.body.c_str(),
                                       g_variant_new_strv(action_strv.data(), static_cast<gssize>(action_strv.size() - 1)), hints_v, -1);
        auto* keep = c.release();
        g_dbus_connection_call(conn, "org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
            "Notify", args, reinterpret_cast<const GVariantType*>("(u)"), 0, 5000, nullptr,
            +[](GObject* src, GAsyncResult* r, gpointer d2) {
                std::unique_ptr<Ctx> k(static_cast<Ctx*>(d2));
                GError* e2 = nullptr;
                GVariant* reply = g_dbus_connection_call_finish(reinterpret_cast<GDBusConnection*>(src), r, &e2);
                if (e2) g_error_free(e2);
                const bool alive2 = k->alive && k->alive->load();
                if (!reply) { if (alive2 && k->unavailable) k->unavailable(); return; }
                guint id = 0;
                g_variant_get(reply, "(u)", &id);
                g_variant_unref(reply);
                if (alive2 && k->click && id) {
                    auto& m = notice_click_map();
                    if (m.size() >= 32) m.erase(m.begin());  // the oldest notice ids are the smallest
                    m[id] = std::move(k->click);
                }
                if (alive2 && !k->actions.empty() && id) {  // [gaps] B91
                    auto& am = notice_action_map();
                    if (am.size() >= 32) am.erase(am.begin());
                    am[id] = std::move(k->actions);
                }
            }, keep);
    }, ctx);
}

}  // namespace horeyeus
