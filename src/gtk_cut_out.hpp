#pragma once
// "Screenshot of a part", the Linux window (by roman a. s. arco): a layer over the page with the picture of it, the drag,
// the marks and the small bar, then cutting, copying and saving. The rules are in cut_out.hpp. Included by
// browser_ui.cpp only.
//
// The layer is a child of the page's overlay and goes away with the mode. The mode ends without a picture when the view
// it shows is hidden (another tab), loads or changes its address, or when the window or the page changes its width.

#include "app_alive.hpp"
#include "config.hpp"
#include "cut_out.hpp"
#include "gtk_icons.hpp"
#include "gtk_webkit_abi.hpp"
#include "platform.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <dlfcn.h>

namespace horeyeus::gtk_cut_out {

// ==================== SAVE AND COPY ====================
// Used by this mode and by the screenshots of the visible and of the whole page.
struct Put {
    bool saved = false, copied = false;
};

// Writes the PNG when `save_to` is given, then puts the picture on the clipboard when `copy`; nothing is copied after a
// failed write.
inline Put put_picture(cairo_surface_t* surf, const std::filesystem::path* save_to, bool copy) {
    Put out;
    if (save_to) {
        out.saved = cairo_surface_write_to_png(surf, save_to->string().c_str()) == 0;
        if (!out.saved) return out;
    }
    if (!copy) return out;
    const int w = cairo_image_surface_get_width(surf), h = cairo_image_surface_get_height(surf);
    if (GdkPixbuf* pb = gdk_pixbuf_get_from_surface(surf, 0, 0, w, h)) {
        if (GtkClipboard* cb = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0))) {
            gtk_clipboard_set_image(cb, pb);
            out.copied = true;
        }
        g_object_unref(pb);
    }
    return out;
}

// ==================== STATE ====================
// What the mode asks of the browser window.
struct Host {
    GtkWidget* window = nullptr;
    GtkWidget* overlay = nullptr;  // the overlay over the tabs' pages
    std::string url;
    bool private_tab = false;  // isolated or Tor: no site name in the file name
    std::function<std::filesystem::path()> folder;
    std::function<void(const std::string&, int)> toast;
    std::function<void(const std::string&, std::function<void()>, int)> toast_show;  // with the button "Show"
    std::function<void(const std::filesystem::path&)> show_file;
    ThemePalette palette;
    double ui_scale = 1.0;
};

inline constexpr int kBarShadow = 8;  // the bar's CSS margin: room for its shadow

struct Mode {
    Host host;
    unsigned generation = 0;

    GtkWidget* view = nullptr;  // our reference
    bool view_gone = false;
    int window_w = 0, window_h = 0, view_alloc_w = 0;
    gulong on_unmap = 0, on_load = 0, on_uri = 0, on_destroy = 0, on_view_size = 0, on_window_size = 0;

    cairo_surface_t* picture = nullptr;
    int picture_w = 0, picture_h = 0;
    int view_w = 0, view_h = 0;  // the page in window pixels, as the picture shows it
    int x = 0, y = 0;            // where the page stands in the layer
    int layer_w = 0, layer_h = 0;
    cutout::Scale scale;
    std::unique_ptr<cutout::Session> session;

    GtkWidget* layer = nullptr;  // our reference
    GtkWidget *area = nullptr, *hint = nullptr, *size = nullptr, *bar = nullptr;
    GtkWidget* tools[3] = {nullptr, nullptr, nullptr};
    GtkWidget *undo = nullptr, *copy = nullptr, *save = nullptr, *cancel = nullptr;
    bool syncing = false;  // the tool buttons are being set to the session's tool
    std::string cursor;

    std::string said;
    gint64 said_at = 0;
    guint say_timer = 0;
};

inline std::unique_ptr<Mode> g_mode;
inline unsigned g_generation = 0;
inline GtkCssProvider* g_css = nullptr;

inline constexpr cutout::Tool kTools[3] = {cutout::Tool::Frame, cutout::Tool::Arrow, cutout::Tool::Cover};

// Open, or waiting for the picture of the page.
inline bool busy() { return g_mode != nullptr; }

// ==================== SMALL HELPERS ====================
template <typename F>
inline F symbol(const char* name) {
    return reinterpret_cast<F>(dlsym(RTLD_DEFAULT, name));
}

inline gpointer accessible_of(GtkWidget* widget) {
    static const auto accessible = symbol<gpointer (*)(GtkWidget*)>("gtk_widget_get_accessible");
    return accessible ? accessible(widget) : nullptr;
}

inline void set_name(GtkWidget* widget, const std::string& name) {
    static const auto rename = symbol<void (*)(gpointer, const gchar*)>("atk_object_set_name");
    gpointer a = accessible_of(widget);
    if (a && rename) rename(a, name.c_str());
}

inline std::string pixels(const cutout::Rect& r) { return std::to_string(r.w) + " \xC3\x97 " + std::to_string(r.h) + " px"; }

// The part in picture pixels: what is shown as its size and what is saved.
inline cutout::Rect picture_part(const Mode& m) {
    return cutout::to_picture(m.session->part(), m.scale, m.picture_w, m.picture_h);
}

inline void set_cursor(Mode& m, const char* name) {
    if (m.cursor == name) return;
    static const auto make = symbol<gpointer (*)(GdkDisplay*, const gchar*)>("gdk_cursor_new_from_name");
    static const auto set = symbol<void (*)(GdkWindow*, gpointer)>("gdk_window_set_cursor");
    GdkWindow* window = m.area ? gtk_widget_get_window(m.area) : nullptr;
    if (!window || !make || !set) return;
    gpointer cursor = make(gdk_window_get_display(window), name);
    set(window, cursor);
    if (cursor) g_object_unref(cursor);
    m.cursor = name;
}

// ==================== END OF THE MODE ====================
// Everything goes; no message. A keyboard that is on the layer goes back to the page. The widgets are destroyed later,
// because one of them may have asked for this.
inline void close() {
    if (!g_mode) return;
    const std::unique_ptr<Mode> m = std::move(g_mode);
    bool had_focus = false;
    if (m->layer) {
        GtkWidget* focus = gtk_window_get_focus(reinterpret_cast<GtkWindow*>(m->host.window));
        had_focus = focus && (focus == m->layer || gtk_widget_is_ancestor(focus, m->layer));
    }
    if (m->say_timer) g_source_remove(m->say_timer);
    if (m->on_window_size) g_signal_handler_disconnect(m->host.window, m->on_window_size);
    if (m->view) {
        if (!m->view_gone)
            for (const gulong id : {m->on_unmap, m->on_load, m->on_uri, m->on_destroy, m->on_view_size})
                if (id) g_signal_handler_disconnect(m->view, id);
        if (had_focus && !m->view_gone && gtk_widget_get_mapped(m->view)) gtk_widget_grab_focus(m->view);
        g_object_unref(m->view);
    }
    if (m->picture) cairo_surface_destroy(m->picture);
    if (m->layer) {
        gtk_widget_hide(m->layer);
        g_idle_add(+[](gpointer layer) -> gboolean {
            gtk_widget_destroy(static_cast<GtkWidget*>(layer));
            g_object_unref(layer);
            return 0;
        }, m->layer);
    }
}

inline gpointer generation_data() { return reinterpret_cast<gpointer>(static_cast<uintptr_t>(g_mode->generation)); }
inline bool current(gpointer data) { return g_mode && g_mode->generation == static_cast<unsigned>(reinterpret_cast<uintptr_t>(data)); }

// A new width of the page or a new size of the window. A toast at the bottom changes the page's height only: the mode stays.
inline void size_changed(GtkWidget*, GtkAllocation*, gpointer data) {
    if (!current(data)) return;
    GtkAllocation window{}, view{};
    gtk_widget_get_allocation(g_mode->host.window, &window);
    gtk_widget_get_allocation(g_mode->view, &view);
    if (window.width == g_mode->window_w && window.height == g_mode->window_h && view.width == g_mode->view_alloc_w) return;
    g_idle_add(+[](gpointer d) -> gboolean {  // not while GTK lays the window out
        if (current(d)) close();
        return 0;
    }, data);
}

inline void watch(Mode& m) {
    const gpointer data = generation_data();
    m.on_unmap = horeyeus_signal_connect(m.view, "unmap", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
        if (current(d)) close();
    }), data);
    m.on_destroy = horeyeus_signal_connect(m.view, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget*, gpointer d) {
        if (!current(d)) return;
        g_mode->view_gone = true;
        close();
    }), data);
    m.on_load = horeyeus_signal_connect(m.view, "load-changed", reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitLoadEvent, gpointer d) {
        if (current(d)) close();
    }), data);
    m.on_uri = horeyeus_signal_connect(m.view, "notify::uri", reinterpret_cast<GCallback>(+[](GObject*, void*, gpointer d) {
        if (current(d)) close();
    }), data);
    m.on_view_size = horeyeus_signal_connect(m.view, "size-allocate", reinterpret_cast<GCallback>(size_changed), data);
    m.on_window_size = horeyeus_signal_connect(m.host.window, "size-allocate", reinterpret_cast<GCallback>(size_changed), data);
}

// ==================== DRAWING ====================
// Fixed colours: the page under them can have any colour. Lengths are window pixels; `s` turns them into those of `cr`.
inline void draw_mark(cairo_t* cr, const cutout::Mark& mark, const cutout::Scale& s, int target_w, int target_h) {
    const auto red = [cr]() { cairo_set_source_rgba(cr, 0xE5 / 255.0, 0x48 / 255.0, 0x4D / 255.0, 1.0); };
    const auto white = [cr]() { cairo_set_source_rgba(cr, 1, 1, 1, 1); };
    cairo_save(cr);
    cairo_new_path(cr);
    cairo_set_line_join(cr, 0);  // miter
    cairo_set_line_cap(cr, 0);   // butt
    if (mark.tool == cutout::Tool::Cover) {
        // Whole pixels of the target, rounded outwards: nothing of what is covered shows through.
        const cutout::Rect r = cutout::to_picture_cover(mark.box(), s, target_w, target_h);
        cairo_set_source_rgba(cr, 0, 0, 0, 1);
        cairo_rectangle(cr, r.x, r.y, r.w, r.h);
        cairo_fill_preserve(cr);
        cairo_new_path(cr);
    } else if (mark.tool == cutout::Tool::Frame) {
        cairo_scale(cr, s.x, s.y);
        const cutout::Rect r = mark.box();
        cairo_rectangle(cr, r.x, r.y, r.w, r.h);
        white();
        cairo_set_line_width(cr, 6);
        cairo_stroke(cr);
        cairo_rectangle(cr, r.x, r.y, r.w, r.h);
        red();
        cairo_set_line_width(cr, 4);
        cairo_stroke(cr);
    } else if (mark.tool == cutout::Tool::Arrow) {
        cairo_scale(cr, s.x, s.y);
        const double dx = mark.x2 - mark.x1, dy = mark.y2 - mark.y1, length = std::sqrt(dx * dx + dy * dy);
        if (length >= 1) {
            const double ux = dx / length, uy = dy / length, head = (std::min)(16.0, length);
            const double bx = mark.x2 - ux * head, by = mark.y2 - uy * head, half = head / 2;
            const auto shaft = [&](double width) {
                cairo_set_line_width(cr, width);
                cairo_move_to(cr, mark.x1, mark.y1);
                cairo_line_to(cr, bx + ux * 2, by + uy * 2);
                cairo_stroke(cr);
            };
            const auto point = [&]() {
                cairo_move_to(cr, mark.x2, mark.y2);
                cairo_line_to(cr, bx - uy * half, by + ux * half);
                cairo_line_to(cr, bx + uy * half, by - ux * half);
                cairo_close_path(cr);
            };
            white();
            shaft(6);
            point();
            cairo_set_line_width(cr, 2);
            cairo_stroke(cr);
            red();
            shaft(4);
            point();
            cairo_fill_preserve(cr);
            cairo_new_path(cr);
        }
    }
    cairo_restore(cr);
}

inline gboolean on_draw(GtkWidget* area, cairo_t* cr, gpointer) {
    if (!g_mode || g_mode->area != area || !g_mode->session) return 0;
    const Mode& m = *g_mode;
    const cutout::Session& s = *m.session;
    const cutout::Rect part = s.part();
    const int lw = gtk_widget_get_allocated_width(area), lh = gtk_widget_get_allocated_height(area);
    cairo_save(cr);
    cairo_new_path(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 1);  // a strip the picture does not reach (a toast that went) shows no live page
    cairo_paint(cr);
    cairo_translate(cr, m.x, m.y);

    cairo_save(cr);
    cairo_rectangle(cr, 0, 0, m.view_w, m.view_h);
    cairo_clip(cr);
    cairo_new_path(cr);
    cairo_scale(cr, 1.0 / m.scale.x, 1.0 / m.scale.y);
    cairo_set_source_surface(cr, m.picture, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);

    cairo_save(cr);  // darker outside the part
    cairo_set_fill_rule(cr, 1);  // even-odd
    cairo_rectangle(cr, -m.x, -m.y, lw, lh);
    cairo_rectangle(cr, part.x, part.y, part.w, part.h);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.55);
    cairo_fill_preserve(cr);
    cairo_new_path(cr);
    cairo_restore(cr);

    cairo_save(cr);  // the marks, cut off at the part
    cairo_rectangle(cr, part.x, part.y, part.w, part.h);
    cairo_clip(cr);
    cairo_new_path(cr);
    for (const cutout::Mark& mark : s.marks()) draw_mark(cr, mark, cutout::Scale{}, m.view_w, m.view_h);
    if (s.draft()) draw_mark(cr, *s.draft(), cutout::Scale{}, m.view_w, m.view_h);
    cairo_restore(cr);

    cairo_set_line_join(cr, 0);
    cairo_rectangle(cr, part.x, part.y, part.w, part.h);  // 2 px white, 1 px dark on both sides
    cairo_set_source_rgba(cr, 0, 0, 0, 0.6);
    cairo_set_line_width(cr, 4);
    cairo_stroke(cr);
    cairo_rectangle(cr, part.x, part.y, part.w, part.h);
    cairo_set_source_rgba(cr, 1, 1, 1, 1);
    cairo_set_line_width(cr, 2);
    cairo_stroke(cr);

    for (const cutout::Hit h : cutout::kHandles) {
        if (!cutout::handle_shown(part, h)) continue;
        const cutout::Point c = cutout::handle_point(part, h);
        const double half = cutout::kHandleSize / 2.0;
        cairo_rectangle(cr, c.x - half + 0.5, c.y - half + 0.5, cutout::kHandleSize - 1, cutout::kHandleSize - 1);
        cairo_set_source_rgba(cr, 1, 1, 1, 1);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0, 0, 0, 1);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
    }
    cairo_restore(cr);
    return 0;
}

// The part of the picture with its marks. The caller destroys it.
inline cairo_surface_t* render(const Mode& m) {
    const cutout::Rect cut = picture_part(m);
    cairo_surface_t* out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, cut.w, cut.h);
    cairo_t* cr = cairo_create(out);
    cairo_set_source_surface(cr, m.picture, -cut.x, -cut.y);
    cairo_paint(cr);
    cairo_translate(cr, -cut.x, -cut.y);
    for (const cutout::Mark& mark : m.session->marks()) draw_mark(cr, mark, m.scale, m.picture_w, m.picture_h);
    cairo_destroy(cr);
    return out;
}

// ==================== LABELS, BAR AND SCREEN READER ====================
// Size of an overlay child without its own margins. It has to be visible.
inline cutout::Point natural_size(GtkWidget* widget) {
    static const auto height = symbol<void (*)(GtkWidget*, gint*, gint*)>("gtk_widget_get_preferred_height");
    gtk_widget_set_margin_start(widget, 0);
    gtk_widget_set_margin_top(widget, 0);
    gint minimum = 0, w = 0, h = 0;
    gtk_widget_get_preferred_width(widget, &minimum, &w);
    if (height) height(widget, &minimum, &h);
    return {w, h};
}

inline void put_at(GtkWidget* widget, int x, int y) {
    gtk_widget_set_margin_start(widget, (std::max)(x, 0));
    gtk_widget_set_margin_top(widget, (std::max)(y, 0));
}

// The page that can be seen now: a toast at the bottom takes a little of it.
inline int seen_w(const Mode& m) { return m.layer_w > 0 ? (std::min)(m.view_w, m.layer_w - m.x) : m.view_w; }
inline int seen_h(const Mode& m) { return m.layer_h > 0 ? (std::min)(m.view_h, m.layer_h - m.y) : m.view_h; }

// The size label where cut_out.hpp puts it; where the bar stands there (a part at the lower edge has the bar above it),
// inside the part, else over or under the bar.
inline cutout::Point label_beside_bar(const Mode& m, cutout::Point label, const cutout::Rect& bar) {
    const cutout::Rect part = m.session->part();
    const cutout::Point first = cutout::label_place(part, label.x, label.y, seen_w(m), seen_h(m));
    const auto free = [&](const cutout::Point& p) {
        return p.y >= 0 && p.y + label.y <= seen_h(m) &&
               (p.x >= bar.right() || p.x + label.x <= bar.x || p.y >= bar.bottom() || p.y + label.y <= bar.y);
    };
    if (free(first)) return first;
    const cutout::Point inside{part.x + cutout::kGap, part.y + cutout::kGap};
    if (part.w >= label.x + 2 * cutout::kGap && part.h >= label.y + 2 * cutout::kGap && free(inside)) return inside;
    const cutout::Point over{first.x, (std::min)(bar.y, part.y) - cutout::kGap - label.y};
    if (free(over)) return over;
    return {first.x, (std::max)(bar.bottom(), part.bottom()) + cutout::kGap};
}

inline void place(Mode& m) {
    const cutout::Session& s = *m.session;
    const cutout::Rect part = s.part();

    gtk_widget_set_visible(m.hint, !s.chosen());
    if (!s.chosen()) {
        const cutout::Point size = natural_size(m.hint);
        put_at(m.hint, m.x + (seen_w(m) - size.x) / 2, m.y + 24);
    }

    cutout::Rect bar;  // empty while it is hidden
    gtk_widget_set_visible(m.bar, !s.dragging());
    if (!s.dragging()) {
        const cutout::Point size = natural_size(m.bar);
        bar.w = size.x - 2 * kBarShadow;
        bar.h = size.y - 2 * kBarShadow;
        const cutout::Point p = cutout::bar_place(part, bar.w, bar.h, seen_w(m), seen_h(m));
        bar.x = p.x;
        bar.y = p.y;
        put_at(m.bar, m.x + p.x - kBarShadow, m.y + p.y - kBarShadow);
    }

    gtk_label_set_text(reinterpret_cast<GtkLabel*>(m.size), ui_i18n::say(pixels(picture_part(m))).c_str());
    const cutout::Point label = natural_size(m.size);
    const cutout::Point at = s.dragging() ? cutout::label_place(part, label.x, label.y, seen_w(m), seen_h(m))
                                          : label_beside_bar(m, label, bar);
    put_at(m.size, m.x + at.x, m.y + at.y);
}

// The size for a screen reader, at most once a second.
inline void announce(Mode& m) {
    const cutout::Rect r = picture_part(m);
    const std::string text = ui_i18n::say(std::to_string(r.w) + " by " + std::to_string(r.h) + " pixels");
    if (text == m.said || m.say_timer) return;
    const gint64 since = g_get_monotonic_time() - m.said_at;
    if (since >= 1000000) {
        m.said = text;
        m.said_at = g_get_monotonic_time();
        set_name(m.area, text);
        return;
    }
    m.say_timer = g_timeout_add(static_cast<guint>((1000000 - since) / 1000 + 1), +[](gpointer d) -> gboolean {
        if (current(d)) {
            g_mode->say_timer = 0;
            announce(*g_mode);
        }
        return 0;
    }, reinterpret_cast<gpointer>(static_cast<uintptr_t>(m.generation)));
}

// After every change of the session.
inline void refresh() {
    if (!g_mode || !g_mode->session) return;
    Mode& m = *g_mode;
    const cutout::Session& s = *m.session;
    m.syncing = true;
    for (int i = 0; i < 3; ++i)
        gtk_toggle_button_set_active(reinterpret_cast<GtkToggleButton*>(m.tools[i]), s.tool() == kTools[i]);
    m.syncing = false;
    gtk_widget_set_sensitive(m.undo, s.can_undo());
    place(m);
    gtk_widget_queue_draw(m.area);
    announce(m);
}

// ==================== WHAT THE MODE DOES ====================
inline void choose_tool(cutout::Tool tool, bool by_keyboard) {
    if (!g_mode || !g_mode->session) return;
    g_mode->session->set_tool(tool, by_keyboard);
    gtk_widget_grab_focus(g_mode->area);  // Enter sets the offered mark
    refresh();
}

inline void undo() {
    if (!g_mode || !g_mode->session) return;
    g_mode->session->undo();
    if (!g_mode->session->can_undo()) gtk_widget_grab_focus(g_mode->area);  // the button goes grey
    refresh();
}

// Copy (no `save`) or save. A mark that is offered and on the screen goes into the picture: what is seen is what is kept,
// above all a cover.
inline void finish(bool save) {
    if (!g_mode || !g_mode->session || g_mode->session->dragging()) return;
    Mode& m = *g_mode;
    if (m.session->draft()) {
        m.session->enter();
        refresh();
    }
    const std::string size = pixels(picture_part(m));
    const Host host = m.host;
    std::filesystem::path dest;
    if (save) {
        std::time_t now = std::time(nullptr);
        std::tm when{};
        platform::local_time_safe(now, when);
        dest = port::unique_download_path(host.folder(), cutout::file_name(host.url, host.private_tab, when));
    }
    cairo_surface_t* out = render(m);
    const Put put = put_picture(out, save ? &dest : nullptr, !save);
    cairo_surface_destroy(out);
    if (save && !put.saved) {
        std::error_code ec;
        std::filesystem::remove(dest, ec);  // a full disk leaves half a file
        host.toast("The picture could not be saved. Is there room on the disk?", 4000);
        return;
    }
    if (!save && !put.copied) {
        host.toast("The picture could not be copied.", 4000);
        return;
    }
    close();
    if (save)
        host.toast_show("Saved as " + dest.filename().string() + ".", [show = host.show_file, dest]() { show(dest); }, 4000);
    else
        host.toast("Copied. " + size + ".", 4000);
}

// ==================== POINTER ====================
inline bool event_point(const GdkEvent* event, int& x, int& y) {
    double ex = 0, ey = 0;
    if (!g_mode || !g_mode->session || !gdk_event_get_coords(event, &ex, &ey)) return false;
    x = static_cast<int>(std::lround(ex)) - g_mode->x;
    y = static_cast<int>(std::lround(ey)) - g_mode->y;
    return true;
}

inline void update_cursor(int x, int y) {
    set_cursor(*g_mode, cutout::cursor_name(g_mode->session->hover(x, y), g_mode->session->tool()));
}

inline gboolean on_press(GtkWidget*, GdkEvent* event, gpointer) {
    guint button = 0;
    int x = 0, y = 0;
    if (gdk_event_get_event_type(event) != GDK_BUTTON_PRESS || !gdk_event_get_button(event, &button) || button != 1 ||
        !event_point(event, x, y))
        return 1;
    gtk_widget_grab_focus(g_mode->area);
    g_mode->session->press(x, y);
    update_cursor(x, y);
    refresh();
    return 1;
}

inline gboolean on_motion(GtkWidget*, GdkEvent* event, gpointer) {
    int x = 0, y = 0;
    if (!event_point(event, x, y)) return 1;
    const bool dragging = g_mode->session->dragging();
    if (dragging) g_mode->session->motion(x, y);
    update_cursor(x, y);
    if (dragging) refresh();
    return 1;
}

inline gboolean on_release(GtkWidget*, GdkEvent* event, gpointer) {
    guint button = 0;
    int x = 0, y = 0;
    if (!gdk_event_get_button(event, &button) || button != 1 || !event_point(event, x, y)) return 1;
    g_mode->session->release(x, y);
    update_cursor(x, y);
    refresh();
    return 1;
}

// ==================== KEYBOARD ====================
// Tab goes from the part through the bar and back to the part, Shift+Tab the other way.
inline void cycle_focus(Mode& m, GtkWidget* focus, bool back) {
    std::vector<GtkWidget*> order = {m.area, m.tools[0], m.tools[1], m.tools[2]};
    if (m.session->can_undo()) order.push_back(m.undo);
    order.insert(order.end(), {m.copy, m.save, m.cancel});
    const auto found = std::find(order.begin(), order.end(), focus);
    const std::size_t at = found == order.end() ? 0 : static_cast<std::size_t>(found - order.begin());
    static const auto visible = symbol<void (*)(GtkWindow*, gboolean)>("gtk_window_set_focus_visible");
    if (visible) visible(reinterpret_cast<GtkWindow*>(m.host.window), 1);
    gtk_widget_grab_focus(order[(at + (back ? order.size() - 1 : 1)) % order.size()]);
}

// A key press of the browser window, before its shortcuts. True: used up. Keys for the address bar or a menu, and
// shortcuts the mode has no use for (another tab, reload), are left to the window.
inline bool key(guint keyval, guint state) {
    if (!g_mode) return false;
    const bool ctrl = (state & GDK_CONTROL_MASK) != 0, shift = (state & GDK_SHIFT_MASK) != 0;
    const bool other = (state & (GDK_MOD1_MASK | GDK_SUPER_MASK)) != 0;
    if (!g_mode->session) {  // the picture is not there yet
        if (keyval != GDK_KEY_Escape || ctrl || other) return false;
        close();
        return true;
    }
    Mode& m = *g_mode;
    GtkWidget* focus = gtk_window_get_focus(reinterpret_cast<GtkWindow*>(m.host.window));
    if (!focus || focus == m.view) {  // a closed menu gave the keyboard back to the page
        gtk_widget_grab_focus(m.area);
        focus = m.area;
    }
    const bool on_bar = focus != m.area && gtk_widget_is_ancestor(focus, m.bar);
    if ((focus != m.area && !on_bar) || other) return false;

    const bool enter = keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter;
    const guint letter = gdk_keyval_to_lower(keyval);
    if (ctrl) {
        if (letter == 's' && !shift) { finish(true); return true; }
        if (letter == 'z' && !shift) { undo(); return true; }
    } else {
        if (keyval == GDK_KEY_Escape) { close(); return true; }
        if (keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) {
            cycle_focus(m, focus, shift || keyval == GDK_KEY_ISO_Left_Tab);
            return true;
        }
        if (on_bar && (enter || keyval == 0x20 /* space */)) {
            for (int i = 0; i < 3; ++i)
                if (focus == m.tools[i]) { choose_tool(kTools[i], true); return true; }
            if (focus == m.undo) undo();
            else if (focus == m.copy) finish(false);
            else if (focus == m.save) finish(true);
            else if (focus == m.cancel) close();
            return true;
        }
        if (enter) {
            if (m.session->enter() == cutout::Enter::Copy) finish(false);
            else refresh();
            return true;
        }
        if (letter == 'm') { choose_tool(cutout::Tool::Frame, true); return true; }
        if (letter == 'a') { choose_tool(cutout::Tool::Arrow, true); return true; }
        if (letter == 'c') { choose_tool(cutout::Tool::Cover, true); return true; }
    }
    const int dx = keyval == GDK_KEY_Left ? -1 : keyval == GDK_KEY_Right ? 1 : 0;
    const int dy = keyval == GDK_KEY_Up ? -1 : keyval == GDK_KEY_Down ? 1 : 0;
    if (!dx && !dy) return false;
    gtk_widget_grab_focus(m.area);
    m.session->arrow_key(dx, dy, shift, ctrl);
    refresh();
    return true;
}

// ==================== BUILDING ====================
inline void load_css(const ThemePalette& pal, double ui_scale) {
    GdkScreen* screen = gdk_screen_get_default();
    if (!screen) return;
    const double sc = std::clamp(ui_scale, 0.75, 2.0);
    const auto px = [sc](int base) { return std::to_string((std::max)(1, static_cast<int>(std::lround(base * sc)))) + "px"; };
    const std::string css =
        "#cut-bar { background-color: " + pal.panel + "; color: " + pal.fg + "; border-radius: " + px(12) + "; padding: " + px(8) +
        "; margin: " + std::to_string(kBarShadow) + "px; box-shadow: 0px 2px 8px rgba(0,0,0,0.35); }\n"
        "#cut-bar .icon-btn { min-height: " + px(34) + "; min-width: " + px(34) + "; padding: 0px " + px(8) +
        "; border-radius: " + px(8) + "; }\n"
        "#cut-bar .icon-btn:checked { background-color: " + pal.accent + "; color: " + pal.accent_fg + "; }\n"
        "#cut-bar button:focus { outline: " + px(2) + " solid " + pal.focus + "; outline-offset: 1px; }\n"
        "#cut-bar button.main-btn:focus { outline-color: " + pal.accent_fg + "; outline-offset: -" + px(4) + "; }\n"
        "#cut-size, #cut-hint { background-color: rgba(0,0,0,0.8); color: #FFFFFF; border-radius: " + px(8) + "; padding: " +
        px(4) + " " + px(8) + "; font-weight: 600; font-size: " + px(12) + "; }\n"
        "#cut-hint { font-size: " + px(14) + "; }\n";
    if (g_css) {
        gtk_style_context_remove_provider_for_screen(screen, reinterpret_cast<GtkStyleProvider*>(g_css));
        g_object_unref(g_css);
    }
    g_css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(g_css, css.c_str(), -1, nullptr);
    gtk_style_context_add_provider_for_screen(screen, reinterpret_cast<GtkStyleProvider*>(g_css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
}

inline void add_class(GtkWidget* widget, const char* name) {
    gtk_style_context_add_class(gtk_widget_get_style_context(widget), name);
}

inline GtkWidget* add_to_bar(Mode& m, GtkWidget* button, const char* name, const std::string& tip) {
    gtk_widget_set_focus_on_click(button, 0);
    gtk_widget_set_valign(button, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(button, tip.c_str());
    set_name(button, ui_i18n::say(name));
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(m.bar), button, 0, 0, 0);
    return button;
}

// `words` receives the labels of the tools, which go when the page is narrow.
inline void build_bar(Mode& m, GtkWidget* (&words)[3]) {
    static const auto toggle = symbol<GtkWidget* (*)()>("gtk_toggle_button_new");
    const auto tip = [](const char* text, const char* keys) {
        return ui_i18n::say(text) + " (" + ui_i18n::say_keys(keys) + ")";
    };
    m.bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_name(m.bar, "cut-bar");
    struct Tool { const char *icon, *name, *text, *keys; bool filled; };
    const Tool tools[3] = {{"frame", "Mark", "Draw a frame", "M", false},
                           {"arrow-up-right", "Arrow", "Draw an arrow", "A", false},
                           {"cover", "Cover", "Cover an area", "C", true}};
    for (int i = 0; i < 3; ++i) {
        GtkWidget* b = toggle ? toggle() : gtk_button_new();
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), gtk_icons::make(tools[i].icon, tools[i].filled), 0, 0, 0);
        words[i] = gtk_label_new(ui_i18n::say(tools[i].name).c_str());
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(box), words[i], 0, 0, 0);
        gtk_container_add(reinterpret_cast<GtkContainer*>(b), box);
        add_class(b, "icon-btn");
        m.tools[i] = add_to_bar(m, b, tools[i].name, tip(tools[i].text, tools[i].keys));
        horeyeus_signal_connect(b, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer d) {
            if (g_mode && !g_mode->syncing) choose_tool(kTools[reinterpret_cast<uintptr_t>(d)], false);
        }), reinterpret_cast<gpointer>(static_cast<uintptr_t>(i)));
    }
    const auto icon_button = [](const char* icon) {
        GtkWidget* b = gtk_button_new();
        gtk_container_add(reinterpret_cast<GtkContainer*>(b), gtk_icons::make(icon));
        add_class(b, "icon-btn");
        return b;
    };
    const auto text_button = [](const char* text, const char* kind) {
        GtkWidget* b = gtk_button_new_with_label(ui_i18n::say(text).c_str());
        add_class(b, "plain-btn");
        add_class(b, kind);
        return b;
    };
    m.undo = add_to_bar(m, icon_button("undo"), "Undo", tip("Undo", "Ctrl+Z"));
    m.copy = add_to_bar(m, text_button("Copy", "soft-btn"), "Copy", tip("Copy", "Enter"));
    m.save = add_to_bar(m, text_button("Save", "main-btn"), "Save", tip("Save as PNG", "Ctrl+S"));
    m.cancel = add_to_bar(m, icon_button("x"), "Cancel", tip("Cancel", "Esc"));
    horeyeus_signal_connect(m.undo, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { undo(); }), nullptr);
    horeyeus_signal_connect(m.copy, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { finish(false); }), nullptr);
    horeyeus_signal_connect(m.save, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { finish(true); }), nullptr);
    horeyeus_signal_connect(m.cancel, "clicked", reinterpret_cast<GCallback>(+[](GtkButton*, gpointer) { close(); }), nullptr);
}

inline GtkWidget* floating_label(GtkWidget* layer, const char* name, const std::string& text) {
    GtkWidget* l = gtk_label_new(text.c_str());
    gtk_widget_set_name(l, name);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    gtk_widget_set_valign(l, GTK_ALIGN_START);
    gtk_overlay_add_overlay(layer, l);
    gtk_overlay_set_overlay_pass_through(layer, l, 1);
    return l;
}

// The picture is there: the layer goes over the page.
inline void build_layer(Mode& m) {
    GtkAllocation view{};
    gtk_widget_get_allocation(m.view, &view);
    // The picture is what the page is: its scale is read from the width. A docked inspector makes the page smaller
    // than its widget.
    const int factor = (std::max)(gtk_widget_get_scale_factor(m.view), 1);
    m.view_w = (std::max)(view.width, 1);
    if (m.picture_w < (m.view_w - 1) * factor) m.view_w = (std::max)(m.picture_w / factor, 1);
    const double across = static_cast<double>(m.picture_w) / m.view_w;
    m.view_h = (std::max)(static_cast<int>(std::lround(m.picture_h / across)), 1);
    m.scale = cutout::scale_of(m.view_w, m.view_h, m.picture_w, m.picture_h);
    m.session = std::make_unique<cutout::Session>(m.view_w, m.view_h);
    gtk_widget_translate_coordinates(m.view, m.host.overlay, 0, 0, &m.x, &m.y);
    load_css(m.host.palette, m.host.ui_scale);

    m.layer = gtk_overlay_new();
    g_object_ref(m.layer);
    m.area = gtk_drawing_area_new();
    gtk_widget_set_can_focus(m.area, 1);
    gtk_widget_add_events(m.area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | (1 << 2) /* pointer motion */);
    gtk_container_add(reinterpret_cast<GtkContainer*>(m.layer), m.area);
    horeyeus_signal_connect(m.area, "draw", reinterpret_cast<GCallback>(on_draw), nullptr);
    horeyeus_signal_connect(m.area, "button-press-event", reinterpret_cast<GCallback>(on_press), nullptr);
    horeyeus_signal_connect(m.area, "button-release-event", reinterpret_cast<GCallback>(on_release), nullptr);
    horeyeus_signal_connect(m.area, "motion-notify-event", reinterpret_cast<GCallback>(on_motion), nullptr);

    m.hint = floating_label(m.layer, "cut-hint",
                            ui_i18n::say("Drag over the part you want. A click takes the whole visible page."));
    gtk_label_set_line_wrap(reinterpret_cast<GtkLabel*>(m.hint), 1);
    gtk_label_set_max_width_chars(reinterpret_cast<GtkLabel*>(m.hint), 60);
    m.size = floating_label(m.layer, "cut-size", "");
    GtkWidget* words[3] = {nullptr, nullptr, nullptr};
    build_bar(m, words);
    gtk_widget_set_halign(m.bar, GTK_ALIGN_START);
    gtk_widget_set_valign(m.bar, GTK_ALIGN_START);
    gtk_overlay_add_overlay(m.layer, m.bar);

    gtk_overlay_add_overlay(m.host.overlay, m.layer);
    gtk_widget_show_all(m.layer);
    if (!cutout::tool_words(m.view_w, natural_size(m.bar).x - 2 * kBarShadow))
        for (GtkWidget* word : words) gtk_widget_hide(word);

    horeyeus_signal_connect(m.layer, "size-allocate", reinterpret_cast<GCallback>(+[](GtkWidget*, GtkAllocation* a, gpointer d) {
        if (!current(d) || (a->width == g_mode->layer_w && a->height == g_mode->layer_h)) return;
        g_mode->layer_w = a->width;
        g_mode->layer_h = a->height;
        g_idle_add(+[](gpointer data) -> gboolean {
            if (current(data)) place(*g_mode);
            return 0;
        }, d);
    }), reinterpret_cast<gpointer>(static_cast<uintptr_t>(m.generation)));

    gtk_widget_grab_focus(m.area);
    m.said = ui_i18n::say(std::to_string(picture_part(m).w) + " by " + std::to_string(picture_part(m).h) + " pixels");
    m.said_at = g_get_monotonic_time();
    set_name(m.area, ui_i18n::say("Choose a part of the page. Arrow keys move it, Shift and arrow keys change its size, "
                                  "Enter copies, Escape cancels."));
    refresh();
    set_cursor(m, "crosshair");
}

// ==================== START ====================
// Asks the engine for a picture of what `view` shows; the layer follows when it comes. A mode that is open stays as it is.
inline void open(WebKitWebView* view, Host host) {
    if (g_mode || !view || !host.window || !host.overlay) return;
    g_mode = std::make_unique<Mode>();
    Mode& m = *g_mode;
    m.host = std::move(host);
    m.generation = ++g_generation;
    m.view = reinterpret_cast<GtkWidget*>(view);
    g_object_ref(m.view);
    GtkAllocation window{}, page{};
    gtk_widget_get_allocation(m.host.window, &window);
    gtk_widget_get_allocation(m.view, &page);
    m.window_w = window.width;
    m.window_h = window.height;
    m.view_alloc_w = page.width;
    watch(m);
    webkit_web_view_get_snapshot(view, WEBKIT_SNAPSHOT_REGION_VISIBLE, WEBKIT_SNAPSHOT_OPTIONS_NONE, nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer d) {
            GError* err = nullptr;
            cairo_surface_t* surf = webkit_web_view_get_snapshot_finish(reinterpret_cast<WebKitWebView*>(src), res, &err);
            if (err) g_error_free(err);
            if (!app_alive_flag() || !app_alive_flag()->load() || !current(d)) {  // ended while the engine drew
                if (surf) cairo_surface_destroy(surf);
                return;
            }
            const int w = surf ? cairo_image_surface_get_width(surf) : 0, h = surf ? cairo_image_surface_get_height(surf) : 0;
            if (w <= 0 || h <= 0 || !gtk_widget_get_mapped(g_mode->view)) {
                const auto toast = g_mode->host.toast;
                const char* why = !surf ? "Screenshot failed: the page could not be captured."
                                        : w <= 0 || h <= 0 ? "Screenshot failed: the page is empty." : nullptr;
                if (surf) cairo_surface_destroy(surf);
                close();
                if (why) toast(why, 4000);
                return;
            }
            cairo_surface_set_device_scale(surf, 1, 1);  // counted in its own pixels from here on
            g_mode->picture = surf;
            g_mode->picture_w = w;
            g_mode->picture_h = h;
            build_layer(*g_mode);
        },
        generation_data());
}

}  // namespace horeyeus::gtk_cut_out
