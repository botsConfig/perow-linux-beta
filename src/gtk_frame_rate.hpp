#pragma once
// Windows that draw as often as their monitor shows a picture (Wayland). Included by browser_ui.cpp only (Linux).
//
// Two things in GTK 3 hold a window back once WebKit draws it with the GPU:
// 1. The frame clock learns the monitor's rate only from frames drawn without OpenGL. With OpenGL it stays at its
//    default, 60 a second, on every monitor. before_paint() tells it the rate.
// 2. GTK fills the whole window with its background in main memory for every frame, also where the page covers it. On a
//    large window that alone takes longer than one picture of a fast monitor. window_draw() leaves the page area out, and
//    view_draw() fills it on the GPU, so that an empty page still shows the background.

#include "frame_rate.hpp"
#include "gtk_webkit_abi.hpp"

#include <algorithm>
#include <dlfcn.h>
#include <vector>

namespace horeyeus::gtk_frame_rate {

// ==================== FUNCTIONS LOOKED UP AT RUN TIME ====================
// A GTK without Wayland support does not have them; then the windows are left as they are.
struct WlListener { void (*done)(void* data, void* callback, uint32_t time); };
struct Wayland {
    void* (*surface)(GdkWindow*) = nullptr;
    void* (*ask)(void* proxy, uint32_t opcode, const void* interface, ...) = nullptr;
    int (*listen)(void* proxy, void (**functions)(void), void* data) = nullptr;
    void (*destroy)(void* proxy) = nullptr;
    const void* callback_interface = nullptr;
    bool ok() const { return surface && ask && listen && destroy && callback_interface; }
};
inline const Wayland& wayland() {
    static const Wayland w = [] {
        Wayland x;
        x.surface = reinterpret_cast<decltype(x.surface)>(dlsym(RTLD_DEFAULT, "gdk_wayland_window_get_wl_surface"));
        x.ask = reinterpret_cast<decltype(x.ask)>(dlsym(RTLD_DEFAULT, "wl_proxy_marshal_constructor"));
        x.listen = reinterpret_cast<decltype(x.listen)>(dlsym(RTLD_DEFAULT, "wl_proxy_add_listener"));
        x.destroy = reinterpret_cast<decltype(x.destroy)>(dlsym(RTLD_DEFAULT, "wl_proxy_destroy"));
        x.callback_interface = dlsym(RTLD_DEFAULT, "wl_callback_interface");
        return x;
    }();
    return w;
}
// libepoxy, which GDK itself draws with, keeps each OpenGL function in a variable of this name.
template <typename Fn>
Fn gl_function(const char* name) {
    void* variable = dlsym(RTLD_DEFAULT, name);
    return variable ? *static_cast<Fn*>(variable) : nullptr;
}

// ==================== STATE ====================
struct Window {
    GtkWidget* widget = nullptr;
    GdkFrameClock* clock = nullptr;
    gulong before_paint = 0;
    bool known_layout = true;
    bool full_page = false;  // a page fills the screen (video, game)
    frame_rate::OnShow on_show;
    void* callback = nullptr;            // the frame request that is not answered yet
    std::vector<GtkWidget*> gpu_filled;  // only while the window draws: the pages left out of its background
    guint texture = 0;                   // the background colour, for these pages
};
inline std::vector<GtkWidget*>& views() {  // every watched page view, until it is destroyed
    static std::vector<GtkWidget*> v;
    return v;
}
inline Window* window_of(GtkWidget* view) {
    return static_cast<Window*>(g_object_get_data(gtk_widget_get_toplevel(view), "perow-frame-rate"));
}

// The setting "Draw less often on battery", read for every frame; nullptr: none given.
inline const bool*& less_drawing_setting() {
    static const bool* setting = nullptr;
    return setting;
}

// ==================== THE FRAME CLOCK ====================
inline void forget_request(Window* w) {
    if (w->callback) wayland().destroy(w->callback);
    w->callback = nullptr;
    w->on_show.answered();
}

inline void ask_if_on_show(Window* w, GdkWindow* window, gint64 now) {
    if (!w->on_show.must_ask()) return;
    void* surface = wayland().surface(window);
    if (!surface) return;
    constexpr uint32_t kSurfaceFrame = 3;  // wl_surface.frame: answered when the next picture of the window is shown
    w->callback = wayland().ask(surface, kSurfaceFrame, wayland().callback_interface, nullptr);
    if (!w->callback) return;
    static WlListener answered{+[](void* data, void*, uint32_t) { forget_request(static_cast<Window*>(data)); }};
    wayland().listen(w->callback, reinterpret_cast<void (**)(void)>(&answered), w);
    w->on_show.asked(now);
}

inline void before_paint(GdkFrameClock* clock, gpointer data) {
    auto* w = static_cast<Window*>(data);
    GdkWindow* window = gtk_widget_get_window(w->widget);
    GdkFrameTimings* timings = gdk_frame_clock_get_current_timings(clock);
    if (!w->known_layout || !window || !timings) return;
    const gint64 now = g_get_monotonic_time();
    const bool on_show = w->on_show.yes(now);
    ask_if_on_show(w, window, now);
    if (!on_show) return;
    GdkMonitor* monitor = gdk_display_get_monitor_at_window(gdk_window_get_display(window), window);
    const bool limited = frame_rate::limits(less_drawing_setting() && *less_drawing_setting(), frame_rate::power(), w->full_page);
    const int64_t interval = frame_rate::interval_us(monitor ? gdk_monitor_get_refresh_rate(monitor) : 0, limited);
    if (interval == 0) return;
    w->known_layout = frame_rate::put_interval(
        reinterpret_cast<int64_t*>(timings), gdk_frame_timings_get_frame_counter(timings),
        gdk_frame_timings_get_frame_time(timings), interval, [&] { return gdk_frame_timings_get_refresh_interval(timings); });
}

// ==================== THE BACKGROUND UNDER THE PAGE ====================
// One pixel in the window's background colour, or 0. Kept with the OpenGL context it belongs to.
inline guint background_texture(GtkWidget* window, GdkGLContext* context) {
    using Gen = void (*)(int, guint*);
    using Bind = void (*)(guint, guint);
    using Image = void (*)(guint, int, int, int, int, int, guint, guint, const void*);
    using Error = guint (*)();
    static const auto gen = gl_function<Gen>("epoxy_glGenTextures");
    static const auto bind = gl_function<Bind>("epoxy_glBindTexture");
    static const auto image = gl_function<Image>("epoxy_glTexImage2D");
    static const auto error = gl_function<Error>("epoxy_glGetError");
    if (!gen || !bind || !image || !error) return 0;
    GtkStyleContext* style = gtk_widget_get_style_context(window);
    GdkRGBA c{0, 0, 0, 1};
    gtk_style_context_get_background_color(style, gtk_style_context_get_state(style), &c);
    if (c.alpha < 1.0) return 0;
    const auto byte = [](double v) { return static_cast<unsigned char>(std::clamp(v, 0.0, 1.0) * 255.0 + 0.5); };
    struct Kept { guint id = 0; unsigned char rgba[4] = {0, 0, 0, 0}; };
    auto* kept = static_cast<Kept*>(g_object_get_data(reinterpret_cast<gpointer>(context), "perow-background"));
    if (!kept) {
        kept = new Kept;  // the texture itself goes with the context
        g_object_set_data_full(reinterpret_cast<gpointer>(context), "perow-background", kept, +[](gpointer p) { delete static_cast<Kept*>(p); });
    }
    const unsigned char rgba[4] = {byte(c.red), byte(c.green), byte(c.blue), 255};
    if (kept->id && std::equal(rgba, rgba + 4, kept->rgba)) return kept->id;
    constexpr guint kTexture2D = 0x0DE1, kRgba = 0x1908, kUnsignedByte = 0x1401;
    constexpr int kRgb8 = 0x8051;  // without alpha: GDK uploads nothing from main memory for it
    for (int i = 0; i < 8 && error() != 0; ++i) {}  // errors of earlier drawing are not ours
    if (!kept->id) gen(1, &kept->id);
    bind(kTexture2D, kept->id);
    image(kTexture2D, 0, kRgb8, 1, 1, 0, kRgba, kUnsignedByte, rgba);
    bind(kTexture2D, 0);
    if (error() != 0) return 0;
    std::copy(rgba, rgba + 4, kept->rgba);
    return kept->id;
}

// Stands in for GtkWindow's own drawing of a window without title bar. Returns 0 to leave it to GTK.
inline gboolean window_draw(GtkWidget* widget, cairo_t* cr, gpointer data) {
    auto* w = static_cast<Window*>(data);
    GdkWindow* window = gtk_widget_get_window(widget);
    GdkDrawingContext* drawing = gdk_cairo_get_drawing_context(cr);
    if (!drawing || gdk_drawing_context_get_window(drawing) != window) return 0;  // a picture of the window, not the window
    GdkGLContext* context = gdk_gl_context_get_current();  // GDK makes its own current before the window draws, if it uses OpenGL
    if (!context || gdk_window_get_toplevel(gdk_gl_context_get_window(context)) != window) return 0;
    const int width = gtk_widget_get_allocated_width(widget), height = gtk_widget_get_allocated_height(widget);
    struct Area { GtkWidget* view; int x, y, w, h; };
    std::vector<Area> pages;
    for (GtkWidget* view : views()) {
        if (!gtk_widget_get_mapped(view) || gtk_widget_get_toplevel(view) != widget || gtk_widget_get_opacity(view) < 1.0) continue;
        Area a{view, 0, 0, gtk_widget_get_allocated_width(view), gtk_widget_get_allocated_height(view)};
        if (a.w < 2 || a.h < 2 || !gtk_widget_translate_coordinates(view, widget, 0, 0, &a.x, &a.y)) continue;
        pages.push_back(a);
    }
    if (pages.empty() || !(w->texture = background_texture(widget, context))) return 0;

    cairo_save(cr);
    for (const Area& a : pages) {
        cairo_rectangle(cr, 0, 0, width, height);
        cairo_rectangle(cr, a.x, a.y, a.w, a.h);
        cairo_set_fill_rule(cr, 1);  // even-odd: everything but the page
        cairo_clip(cr);
        w->gpu_filled.push_back(a.view);
    }
    cairo_set_fill_rule(cr, 0);
    GtkStyleContext* style = gtk_widget_get_style_context(widget);
    gtk_render_background(style, cr, 0, 0, width, height);
    gtk_render_frame(style, cr, 0, 0, width, height);
    cairo_restore(cr);

    struct Draw { GtkWidget* window; cairo_t* cr; } draw{widget, cr};
    gtk_container_forall(reinterpret_cast<GtkContainer*>(widget), +[](GtkWidget* child, gpointer d) {
        auto* x = static_cast<Draw*>(d);
        gtk_container_propagate_draw(reinterpret_cast<GtkContainer*>(x->window), child, x->cr);
    }, &draw);
    w->gpu_filled.clear();
    return 1;
}

// Before WebKit draws the page.
inline gboolean view_draw(GtkWidget* view, cairo_t* cr, gpointer) {
    Window* w = window_of(view);
    if (!w || std::find(w->gpu_filled.begin(), w->gpu_filled.end(), view) == w->gpu_filled.end()) return 0;
    const int scale = gtk_widget_get_scale_factor(view);
    constexpr int kTexture = 0x1702;
    gdk_cairo_draw_from_gl(cr, gtk_widget_get_window(view), static_cast<int>(w->texture), kTexture, scale, 0, 0,
                           gtk_widget_get_allocated_width(view) * scale, gtk_widget_get_allocated_height(view) * scale);
    return 0;
}

// ==================== WHAT THE BROWSER CALLS ====================
// For every page view, when it is made.
inline void watch_view(WebKitWebView* view) {
    views().push_back(reinterpret_cast<GtkWidget*>(view));
    horeyeus_signal_connect(view, "draw", reinterpret_cast<GCallback>(view_draw), nullptr);
    horeyeus_signal_connect(view, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* gone, gpointer) {
        auto& v = views();
        v.erase(std::remove(v.begin(), v.end(), gone), v.end());
    }), nullptr);
}

// When a page of this window starts or stops filling the screen.
inline void set_full_page(GtkWidget* window, bool full) {
    if (!window) return;
    if (auto* w = static_cast<Window*>(g_object_get_data(window, "perow-frame-rate"))) w->full_page = full;
}

// For every window with pages, before it is shown. `own_frame`: GTK draws no title bar and no shadow for it.
inline void watch_window(GtkWidget* widget, bool own_frame) {
    GdkDisplay* display = gdk_display_get_default();
    if (!display || !frame_rate::helps_on(g_type_name_from_instance(display)) || !wayland().ok()) return;
    auto* w = new Window;
    w->widget = widget;
    g_object_set_data_full(widget, "perow-frame-rate", w, +[](gpointer p) { delete static_cast<Window*>(p); });
    horeyeus_signal_connect(widget, "map", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
        auto* x = static_cast<Window*>(d);
        if (x->clock || !(x->clock = gtk_widget_get_frame_clock(x->widget))) return;
        g_object_ref(x->clock);
        x->before_paint = horeyeus_signal_connect(x->clock, "before-paint", reinterpret_cast<GCallback>(before_paint), x);
    }), w);
    // The Wayland surface goes with the unmapping, and the window may be destroyed next.
    horeyeus_signal_connect(widget, "unmap", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
        auto* x = static_cast<Window*>(d);
        forget_request(x);
        if (!x->clock) return;
        g_signal_handler_disconnect(x->clock, x->before_paint);
        g_object_unref(x->clock);
        x->clock = nullptr;
    }), w);
    if (own_frame) horeyeus_signal_connect(widget, "draw", reinterpret_cast<GCallback>(window_draw), w);
}

}  // namespace horeyeus::gtk_frame_rate
