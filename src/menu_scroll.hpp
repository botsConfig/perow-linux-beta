#pragma once
// A menu taller than the room it has (by roman a. s. arco): how far it is scrolled, where the "there is more" strips
// are, and which row a key goes to. Pure logic in the menu's own pixels, used by the Windows menu (win_menu.hpp).

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <vector>

namespace horeyeus::menu_scroll {

struct View {
    int content = 0;  // height of the whole menu
    int view = 0;     // height of its window
    int band = 0;     // height of the strip that says there is more, at the top or the bottom
    int offset = 0;   // how much of the menu is above the window

    int max_offset() const { return std::max(0, content - view); }
    bool more_above() const { return offset > 0; }
    bool more_below() const { return offset < max_offset(); }

    bool to(int at) {  // true when it moved
        const int next = std::clamp(at, 0, max_offset());
        if (next == offset) return false;
        offset = next;
        return true;
    }
    bool by(int dy) { return to(offset + dy); }

    void set(int content_h, int view_h, int band_h) {
        content = content_h;
        view = view_h;
        band = band_h;
        offset = std::clamp(offset, 0, max_offset());
    }

    // Brings the row from `top` to `bottom` (menu coordinates) into view, clear of both strips. A row that shows with the
    // menu at its very start or end scrolls all the way there, so no heading stays half hidden.
    bool reveal(int top, int bottom) {
        if (top - offset < (more_above() ? band : 0)) return to(bottom + band <= view ? 0 : top - band);
        if (bottom - offset > view - (more_below() ? band : 0))
            return to(top - band >= max_offset() ? max_offset() : bottom + band - view);
        return false;
    }

    // The strip under this height of the window: -1 the top one, 1 the bottom one, 0 none.
    int band_at(int y) const {
        if (more_above() && y < band) return -1;
        if (more_below() && y >= view - band) return 1;
        return 0;
    }
};

struct Row {
    int column = 0;
    int top = 0;
    bool pick = false;  // a heading or a line of text cannot be chosen
};

enum class Key { Up, Down, Left, Right, Home, End };

// The row a key goes to from row `from` (-1: none yet): Up and Down in the order of the menu, around the ends; Home and
// End the first and the last; Left and Right the row of that column nearest in height. -1 when nothing can be chosen.
inline int step(const std::vector<Row>& rows, int from, Key key) {
    const int n = static_cast<int>(rows.size());
    const bool on = from >= 0 && from < n && rows[static_cast<size_t>(from)].pick;
    auto scan = [&](int start, int dir) {  // the first row that can be chosen, from `start` on, around the ends
        for (int i = 0; i < n; ++i) {
            const int at = ((start + dir * i) % n + n) % n;
            if (rows[static_cast<size_t>(at)].pick) return at;
        }
        return -1;
    };
    if (n == 0) return -1;
    switch (key) {
        case Key::Down: return scan(on ? from + 1 : 0, 1);
        case Key::Up: return scan(on ? from - 1 : n - 1, -1);
        case Key::Home: return scan(0, 1);
        case Key::End: return scan(n - 1, -1);
        default: break;
    }
    if (!on) return scan(0, 1);
    const int column = key == Key::Left ? 0 : 1, y = rows[static_cast<size_t>(from)].top;
    if (rows[static_cast<size_t>(from)].column == column) return from;
    int best = from;
    for (int i = 0; i < n; ++i) {
        const Row& r = rows[static_cast<size_t>(i)];
        if (r.pick && r.column == column && (best == from || std::abs(r.top - y) < std::abs(rows[static_cast<size_t>(best)].top - y)))
            best = i;
    }
    return best;
}

}  // namespace horeyeus::menu_scroll
