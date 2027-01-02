#pragma once
// Whether the computer runs on its battery, from UPower on the system bus. Read only, asynchronous, no polling:
// asked once, then only its change signals. Anything missing or failing means "no battery". Linux only, included by
// browser_ui.cpp. PEROW_TEST_BATTERY=1 (on battery) or 0 (battery, plugged in) stands in for the bus.

#include "frame_rate.hpp"
#include "gtk_webkit_abi.hpp"

#include <cstdlib>
#include <cstring>

extern "C" {
gboolean g_variant_lookup(GVariant* dictionary, const gchar* key, const gchar* format_string, ...);
gboolean g_variant_is_of_type(GVariant* value, const GVariantType* type);
}

namespace horeyeus::gtk_power {

constexpr const char* kService = "org.freedesktop.UPower";
constexpr const char* kRoot = "/org/freedesktop/UPower";
constexpr const char* kDisplay = "/org/freedesktop/UPower/devices/DisplayDevice";

struct Seen {
    gboolean present = 0, on_battery = 0;
    guint type = 0;
};
inline Seen& seen() {
    static Seen s;
    return s;
}

// The properties in `dictionary` (a{sv}) of one of the two objects; those it does not name stay as they were.
inline void take(const char* path, GVariant* dictionary) {
    Seen& s = seen();
    if (std::strcmp(path, kRoot) == 0) {
        g_variant_lookup(dictionary, "OnBattery", "b", &s.on_battery);
    } else if (std::strcmp(path, kDisplay) == 0) {
        g_variant_lookup(dictionary, "IsPresent", "b", &s.present);
        g_variant_lookup(dictionary, "Type", "u", &s.type);
    } else {
        return;
    }
    constexpr guint kBattery = 2;
    frame_rate::power() = {s.present && s.type == kBattery, s.on_battery != 0};
}

inline void ask(GDBusConnection* bus, const char* path, const char* interface_name) {
    g_dbus_connection_call(bus, kService, path, "org.freedesktop.DBus.Properties", "GetAll",
        g_variant_new("(s)", interface_name), reinterpret_cast<const GVariantType*>("(a{sv})"), 0, 5000, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer object) {
            GError* error = nullptr;
            GVariant* reply = g_dbus_connection_call_finish(reinterpret_cast<GDBusConnection*>(source), result, &error);
            if (error) g_error_free(error);
            if (!reply) return;
            GVariant* dictionary = nullptr;
            g_variant_get(reply, "(@a{sv})", &dictionary);
            take(static_cast<const char*>(object), dictionary);
            g_variant_unref(dictionary);
            g_variant_unref(reply);
        }, const_cast<char*>(path));
}

// After the window is shown; later calls do nothing.
inline void start() {
    static bool started = false;
    if (started) return;
    started = true;
    if (const char* test = std::getenv("PEROW_TEST_BATTERY"); test && (std::strcmp(test, "0") == 0 || std::strcmp(test, "1") == 0)) {
        frame_rate::power() = {true, test[0] == '1'};
        return;
    }
    g_bus_get(1 /* G_BUS_TYPE_SYSTEM */, nullptr, +[](GObject*, GAsyncResult* result, gpointer) {
        GError* error = nullptr;
        GDBusConnection* bus = g_bus_get_finish(result, &error);
        if (error) g_error_free(error);
        if (!bus) return;
        // listening first, so that no change falls between the answer and the signals
        g_dbus_connection_signal_subscribe(bus, kService, "org.freedesktop.DBus.Properties", "PropertiesChanged", nullptr, nullptr, 0,
            +[](GDBusConnection*, const gchar*, const gchar* path, const gchar*, const gchar*, GVariant* parameters, gpointer) {
                if (!path || !g_variant_is_of_type(parameters, reinterpret_cast<const GVariantType*>("(sa{sv}as)"))) return;
                const gchar* name = nullptr;
                GVariant* changed = nullptr;
                GVariant* invalidated = nullptr;
                g_variant_get(parameters, "(&s@a{sv}@as)", &name, &changed, &invalidated);
                take(path, changed);
                g_variant_unref(changed);
                g_variant_unref(invalidated);
            }, nullptr, nullptr);
        ask(bus, kRoot, "org.freedesktop.UPower");
        ask(bus, kDisplay, "org.freedesktop.UPower.Device");
    }, nullptr);
}

}  // namespace horeyeus::gtk_power
