// Tests of fix 21 of 2.9.0 (crash at start when the accessibility bridge failed). Included by tests/test_suite.cpp
// after the CHECK macro. No bus is needed: the two hooks of the bridge are put into ATK by hand.
#include "test_shared.hpp"
#if defined(__linux__)
#include "../src/gtk_a11y_guard.hpp"

static int g_fix_21_embeds = 0;
static void fix_21_embed_hook(void*, const gchar*) { ++g_fix_21_embeds; }  // the bridge's hook, which must not run without a bus
static bool g_fix_21_connected = false;
static gchar* fix_21_plug_id_hook(void*) {
    static const auto copy = horeyeus::a11y_guard::symbol<gchar* (*)(const gchar*)>("g_strdup");
    return g_fix_21_connected ? copy(":1.1:/plug") : nullptr;
}

static int run_fix_21_tests() {
    namespace guard = horeyeus::a11y_guard;
    void** embed = guard::own_method("atk_socket_get_type");
    void** plug_id = guard::own_method("atk_plug_get_type");
    const auto socket_new = guard::symbol<void* (*)()>("atk_socket_new");
    const auto socket_embed = guard::symbol<void (*)(void*, const gchar*)>("atk_socket_embed");
    CHECK(embed && plug_id && socket_new && socket_embed, "fix 21: ATK's socket and plug classes are found");
    void* const old_embed = *embed;
    void* const old_plug_id = *plug_id;

    *embed = nullptr;
    CHECK(!guard::install() && !*embed, "fix 21: without a bridge nothing is hooked");

    *embed = reinterpret_cast<void*>(&fix_21_embed_hook);
    *plug_id = reinterpret_cast<void*>(&fix_21_plug_id_hook);
    const bool installed = guard::install() && guard::install();  // twice: the guard must not guard itself
    void* socket = socket_new();
    g_fix_21_connected = false;
    socket_embed(socket, ":1.2:/page");
    const int failed = g_fix_21_embeds;
    g_fix_21_connected = true;
    socket_embed(socket, ":1.2:/page");
    const int working = g_fix_21_embeds - failed;
    g_object_unref(socket);
    *embed = old_embed;
    *plug_id = old_plug_id;
    CHECK(installed, "fix 21: the embed hook is guarded");
    CHECK(failed == 0, "fix 21: a bridge without its bus is not asked to embed");
    CHECK(working == 1, "fix 21: a working bridge embeds as before, once");
    CHECK(fix_01_source("main.cpp").find("gtk_init(&argc, &argv);\n    horeyeus::a11y_guard::install();") != std::string::npos,
          "fix 21: the guard is set right after gtk_init");
    return 0;
}
#else
static int run_fix_21_tests() { return 0; }
#endif
