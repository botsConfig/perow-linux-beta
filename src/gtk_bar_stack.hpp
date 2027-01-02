#pragma once
// The one place for the bars under the toolbar (site mode, question, permission, camera, save login, copycat warning,
// page that does not answer): one order, at most two on the screen, and the buttons of a bar go under its text when the
// natural widths do not fit beside each other. Each bar is still shown and hidden by its own code: it stands in a slot of
// its own, and only the slot says whether the bar has a place now or waits.

#include "app_alive.hpp"
#include "gtk_icons.hpp"
#include "gtk_webkit_abi.hpp"
#include "ui_i18n.hpp"

#include <dlfcn.h>
#include <string>
#include <vector>

namespace horeyeus::bar_stack {

// From top to bottom.
enum Rank { kSiteMode, kAsk, kPermission, kCapture, kSaveLogin, kCopycat, kHung, kRanks };
inline constexpr int kMostShown = 2;
inline constexpr const char* kRow = "bar-row";  // marks the two boxes inside a bar

struct Slot {
    GtkWidget *slot = nullptr, *bar = nullptr, *lead = nullptr, *actions = nullptr;
    bool shown = false;   // it has one of the places
    bool stacked = false; // the buttons are under the text
    bool queued = false;
};

struct Stack {
    GtkWidget* box = nullptr;
    Slot slots[kRanks];
    int pad = 24, gap = 8;  // left and right padding of a bar together, and the gap between text and buttons
};

inline Stack& stack() {
    static Stack s;
    return s;
}

// Once, at the place in `root_box` where the bars belong. `scale` is the interface size.
inline void create(GtkWidget* root_box, double scale) {
    Stack& s = stack();
    if (s.box || !root_box) return;
    s.pad = static_cast<int>(24 * scale + 0.5);
    s.gap = static_cast<int>(8 * scale + 0.5);
    s.box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(s.box, "bar-stack");
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(root_box), s.box, 0, 1, 0);
    gtk_widget_show(s.box);
}

// Who has a place: a bar that is on the screen keeps it, free places go by rank. The site-mode bar never waits: it asks
// about the address the user has just opened, and its keys are read from the window.
inline void update() {
    Stack& s = stack();
    bool wanted[kRanks] = {};
    bool place[kRanks] = {};
    int taken = 0;
    for (int r = 0; r < kRanks; ++r) wanted[r] = s.slots[r].bar && gtk_widget_get_visible(s.slots[r].bar);
    for (int r = 0; r < kRanks; ++r)
        if (wanted[r] && s.slots[r].shown && taken < kMostShown) place[r] = true, ++taken;
    if (wanted[kSiteMode] && !place[kSiteMode]) {
        for (int r = kRanks - 1; r > kSiteMode && taken >= kMostShown; --r)
            if (place[r]) place[r] = false, --taken;
        place[kSiteMode] = true, ++taken;
    }
    for (int r = 0; r < kRanks && taken < kMostShown; ++r)
        if (wanted[r] && !place[r]) place[r] = true, ++taken;
    for (int r = 0; r < kRanks; ++r) {
        Slot& slot = s.slots[r];
        slot.shown = place[r];
        if (!slot.slot) continue;
        if (place[r]) gtk_widget_show(slot.slot);
        else gtk_widget_hide(slot.slot);
    }
}

inline void layout(int rank) {
    Stack& s = stack();
    Slot& slot = s.slots[rank];
    if (!slot.bar || !slot.actions || !gtk_widget_get_visible(slot.bar)) return;
    const int width = gtk_widget_get_allocated_width(slot.bar);
    if (width <= 1) return;
    gint min = 0, lead = 0, actions = 0;
    gtk_widget_get_preferred_width(slot.lead, &min, &lead);
    gtk_widget_get_preferred_width(slot.actions, &min, &actions);
    const bool stacked = lead + s.gap + actions > width - s.pad;
    if (stacked == slot.stacked) return;
    slot.stacked = stacked;
    gtk_orientable_set_orientation(reinterpret_cast<GtkOrientable*>(slot.bar),
                                   stacked ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
}

// A finished bar, all children packed. Its first `lead_children` (icon and text) stay in the first row, the rest are its
// buttons. With 0 the bar arranges itself (copycat, page that does not answer).
inline void add(Rank rank, GtkWidget* bar, int lead_children = 0) {
    Stack& s = stack();
    if (!s.box || !bar) return;
    Slot& slot = s.slots[rank];
    slot = Slot{};
    slot.bar = bar;
    if (lead_children > 0) {
        slot.lead = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, s.gap);
        slot.actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, s.gap);
        gtk_widget_set_halign(slot.actions, GTK_ALIGN_END);
        GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(bar));
        int i = 0;
        for (GList* it = kids; it; it = it->next, ++i) {
            auto* child = static_cast<GtkWidget*>(it->data);
            const bool first = i < lead_children;
            const bool grows = first && i == lead_children - 1;  // the text
            gtk_widget_set_valign(child, GTK_ALIGN_CENTER);
            g_object_ref(child);
            gtk_container_remove(reinterpret_cast<GtkContainer*>(bar), child);
            gtk_box_pack_start(reinterpret_cast<GtkBox*>(first ? slot.lead : slot.actions), child, grows, grows, 0);
            g_object_unref(child);
            if (grows) {  // two lines at most
                auto* label = reinterpret_cast<GtkLabel*>(child);
                gtk_label_set_line_wrap(label, 1);
                gtk_label_set_line_wrap_mode(label, 2);  // PANGO_WRAP_WORD_CHAR
                gtk_label_set_lines(label, 2);
            }
        }
        g_list_free(kids);
        for (GtkWidget* row : {slot.lead, slot.actions}) {
            g_object_set_data(reinterpret_cast<GObject*>(row), kRow, row);
            gtk_widget_show(row);
        }
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(bar), slot.lead, 1, 1, 0);
        gtk_box_pack_start(reinterpret_cast<GtkBox*>(bar), slot.actions, 0, 0, 0);
    }
    slot.slot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_no_show_all(slot.slot, 1);  // only update() shows it
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(slot.slot), bar, 0, 1, 0);
    gtk_box_pack_start(reinterpret_cast<GtkBox*>(s.box), slot.slot, 0, 1, 0);
    int above = 0;
    for (int r = 0; r < rank; ++r)
        if (s.slots[r].slot) ++above;
    gtk_box_reorder_child(reinterpret_cast<GtkBox*>(s.box), slot.slot, above);

    const auto changed = +[](GtkWidget*, gpointer) {
        if (app_alive_flag() && app_alive_flag()->load()) update();
    };
    horeyeus_signal_connect(bar, "show", reinterpret_cast<GCallback>(changed), nullptr);
    horeyeus_signal_connect(bar, "hide", reinterpret_cast<GCallback>(changed), nullptr);
    horeyeus_signal_connect(bar, "destroy", reinterpret_cast<GCallback>(+[](GtkWidget* gone, gpointer) {
        for (Slot& each : stack().slots)
            if (each.bar == gone) each = Slot{};
    }), nullptr);
    if (slot.actions) {
        // The width is known only here; the buttons move after the allocation, not inside it.
        horeyeus_signal_connect(bar, "size-allocate", reinterpret_cast<GCallback>(+[](GtkWidget* allocated, GtkAllocation*, gpointer) {
            for (int r = 0; r < kRanks; ++r) {
                Slot& each = stack().slots[r];
                if (each.bar != allocated || each.queued) continue;
                each.queued = true;
                g_idle_add(+[](gpointer d) -> gboolean {
                    const int i = static_cast<int>(reinterpret_cast<intptr_t>(d));
                    stack().slots[i].queued = false;
                    if (app_alive_flag() && app_alive_flag()->load()) layout(i);
                    return 0;
                }, reinterpret_cast<gpointer>(static_cast<intptr_t>(r)));
            }
        }), nullptr);
    }
    update();
}

// What can take the keyboard in a bar, in its order, through its two rows.
inline void collect(GtkWidget* box, std::vector<GtkWidget*>& out) {
    GList* kids = gtk_container_get_children(reinterpret_cast<GtkContainer*>(box));
    for (GList* it = kids; it; it = it->next) {
        auto* w = static_cast<GtkWidget*>(it->data);
        if (!gtk_widget_get_visible(w)) continue;
        if (g_object_get_data(reinterpret_cast<GObject*>(w), kRow)) collect(w, out);
        else if (gtk_widget_get_can_focus(w)) out.push_back(w);
    }
    g_list_free(kids);
}

// The bar (or toast) a button stands in.
inline GtkWidget* bar_of(GtkWidget* button) {
    GtkWidget* parent = button ? gtk_widget_get_parent(button) : nullptr;
    if (parent && g_object_get_data(reinterpret_cast<GObject*>(parent), kRow)) return gtk_widget_get_parent(parent);
    return parent;
}

// The name screen readers say for a button that shows only an icon.
inline void set_name(GtkWidget* widget, const std::string& name) {
    static const auto accessible = reinterpret_cast<gpointer (*)(GtkWidget*)>(dlsym(RTLD_DEFAULT, "gtk_widget_get_accessible"));
    static const auto rename = reinterpret_cast<void (*)(gpointer, const gchar*)>(dlsym(RTLD_DEFAULT, "atk_object_set_name"));
    if (!accessible || !rename) return;
    if (gpointer a = accessible(widget)) rename(a, name.c_str());
}

// The close button of a bar: the icon "x", 36 by 36, named "Close".
inline GtkWidget* close_button() {
    GtkWidget* b = gtk_button_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "icon-btn");
    gtk_container_add(reinterpret_cast<GtkContainer*>(b), gtk_icons::make("x"));
    set_name(b, ui_i18n::say("Close"));
    return b;
}

}  // namespace horeyeus::bar_stack
