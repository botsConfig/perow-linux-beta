// Linux only: keeps a failed accessibility bridge from crashing the browser.
//
// gtk_init starts the bridge of at-spi2-atk (seen with 2.62.2). The bridge first puts its hooks into ATK and then
// connects to the accessibility bus. When that connection fails (no address yet, no reply), it frees its data but
// leaves the hooks in place. WebKit then hands a web page's accessibility tree to AtkSocket's embed hook, which
// reads the freed (null) data: segmentation fault shortly after start.
//
// The guard stands in front of that one hook and calls it only while the bridge really has its connection. With a
// working bridge nothing changes for screen readers. With a failed one the page has no accessibility tree in this
// run, as before, but the browser stays open. It does not start the bridge again, it does not switch accessibility
// off, and it protects from no other fault of the library.
#pragma once

#include "gtk_webkit_abi.hpp"
#include <cstdio>
#include <dlfcn.h>

namespace horeyeus::a11y_guard {

using Embed = void (*)(void* socket, const gchar* plug_id);

template <class F> F symbol(const char* name) { return reinterpret_cast<F>(dlsym(RTLD_DEFAULT, name)); }

// The one method an ATK class adds to AtkObject (AtkSocket: embed, AtkPlug: get_object_id), looked up without ATK's
// headers: it follows AtkObject's class struct. nullptr when ATK is not there or the classes are not laid out so.
inline void** own_method(const char* type_getter) {
    struct Query { GType type; const gchar* name; guint class_size; guint instance_size; };  // GTypeQuery
    static const auto object_type = symbol<GType (*)()>("atk_object_get_type");
    static const auto query = symbol<void (*)(GType, Query*)>("g_type_query");
    static const auto class_ref = symbol<void* (*)(GType)>("g_type_class_ref");
    const auto type = symbol<GType (*)()>(type_getter);
    if (!object_type || !type || !query || !class_ref) return nullptr;
    Query base{}, own{};
    query(object_type(), &base);
    query(type(), &own);
    if (!base.class_size || own.class_size < base.class_size + sizeof(void*)) return nullptr;
    char* klass = static_cast<char*>(class_ref(type()));  // kept for the whole run, so the hook stays
    return reinterpret_cast<void**>(klass + base.class_size);
}

// The bridge has a second hook, the id of an AtkPlug, and that one answers nothing while there is no connection.
// Asked at every embed, so a connection lost later in the run is covered as well.
inline bool bridge_up() {
    static const auto plug_new = symbol<void* (*)()>("atk_plug_new");
    static const auto plug_id = symbol<gchar* (*)(void*)>("atk_plug_get_id");
    void* plug = plug_new && plug_id ? plug_new() : nullptr;
    if (!plug) return false;
    gchar* id = plug_id(plug);
    const bool up = id != nullptr;
    g_free(id);
    g_object_unref(plug);
    return up;
}

inline Embed& guarded() {
    static Embed original = nullptr;
    return original;
}

inline void embed(void* socket, const gchar* plug_id) {
    if (bridge_up()) guarded()(socket, plug_id);
    else std::fputs("perow: no accessibility bus, this page is not offered to screen readers\n", stderr);
}

// Call once, right after gtk_init. Connects to nothing and waits for nothing. False: there is no hook to guard
// (no bridge loaded, NO_AT_BRIDGE=1, or an ATK that is not laid out as expected).
inline bool install() {
    void** slot = own_method("atk_socket_get_type");
    if (!slot || !*slot) return false;
    if (*slot != reinterpret_cast<void*>(&embed)) {
        guarded() = reinterpret_cast<Embed>(*slot);
        *slot = reinterpret_cast<void*>(&embed);
    }
    return true;
}

}  // namespace horeyeus::a11y_guard
