// The Windows menu popup when it is taller than the screen, and its keys (by roman a. s. arco). Members of
// BrowserApp::Impl, included inside it. The scrolling itself is menu_scroll.hpp; the menu is built and painted in
// browser_ui_windows.cpp, where menu_layout() moves the rows by menu_view.offset.

menu_scroll::View menu_view;

int menu_band_h() const { return px(20); }

// The rows as a key sees them, in menu coordinates.
std::vector<menu_scroll::Row> menu_key_rows(std::vector<RECT>& rects) const {
    int total = 0;
    menu_layout(rects, total);
    std::vector<menu_scroll::Row> rows;
    for (size_t i = 0; i < menu_rows.size() && i < rects.size(); ++i) {
        const MenuItem& m = menu_rows[i];
        rows.push_back({m.column ? 1 : 0, static_cast<int>(rects[i].top) + menu_view.offset, !m.header && m.cmd != 0});
    }
    return rows;
}

// The rows moved under a resting pointer: the highlight follows it.
void menu_scrolled() {
    POINT p{};
    RECT rc{};
    GetCursorPos(&p);
    ScreenToClient(menu_wnd, &p);
    GetClientRect(menu_wnd, &rc);
    menu_hover = PtInRect(&rc, p) ? menu_hit(p.x, p.y) : -1;
    InvalidateRect(menu_wnd, nullptr, FALSE);
}

void menu_wheel(int delta) {
    if (menu_view.by(-delta * 3 * menu_item_h() / WHEEL_DELTA)) menu_scrolled();
}

// A click on a "there is more" strip scrolls; the row under it is not chosen.
bool menu_band_click(int y) {
    const int dir = menu_view.band_at(y);
    if (dir == 0) return false;
    if (menu_view.by(dir * 3 * menu_item_h())) menu_scrolled();
    return true;
}

// Arrows, Home and End move the highlight and bring it into view; Return and Space choose it.
bool menu_key(WPARAM vk) {
    if (!menu_wnd || !IsWindowVisible(menu_wnd)) return false;
    if (vk == VK_RETURN || vk == VK_SPACE) {
        if (menu_hover >= 0 && static_cast<size_t>(menu_hover) < menu_rows.size()) {
            const int cmd = menu_rows[static_cast<size_t>(menu_hover)].cmd;
            hide_menu();
            SetForegroundWindow(hwnd);
            PostMessageW(hwnd, WM_COMMAND, MAKEWPARAM(cmd, 0), 0);
        }
        return true;
    }
    using menu_scroll::Key;
    Key key;
    switch (vk) {
        case VK_UP: key = Key::Up; break;
        case VK_DOWN: key = Key::Down; break;
        case VK_LEFT: key = Key::Left; break;
        case VK_RIGHT: key = Key::Right; break;
        case VK_HOME: key = Key::Home; break;
        case VK_END: key = Key::End; break;
        default: return false;
    }
    std::vector<RECT> rects;
    const auto rows = menu_key_rows(rects);
    const int next = menu_scroll::step(rows, menu_hover, key);
    if (next < 0) return true;
    menu_hover = next;
    const int top = rows[static_cast<size_t>(next)].top;
    menu_view.reveal(top, top + static_cast<int>(rects[static_cast<size_t>(next)].bottom - rects[static_cast<size_t>(next)].top));
    InvalidateRect(menu_wnd, nullptr, FALSE);
    return true;
}

// The strips at the top and the bottom while there is more that way: a line and a chevron in the menu's colours.
void paint_menu_hints(HDC dc, const RECT& rc) {
    const int bh = menu_view.band;
    auto strip = [&](const RECT& r, LONG line_y, const wchar_t* glyph, const wchar_t* plain) {
        fill_rc(dc, r, col.panel);
        fill_rc(dc, RECT{r.left + px(8), line_y, r.right - px(8), line_y + 1}, col.border);
        draw_text_rc(dc, std::wstring(icons_fluent ? glyph : plain), r, col.muted, icons_fluent && icon_font ? icon_font : menu_font,
                     DT_CENTER | DT_VCENTER);
    };
    if (menu_view.more_above())
        strip(RECT{rc.left + 1, rc.top + 1, rc.right - 1, rc.top + bh}, rc.top + bh - 1, L"\xE70E", L"\x25B4");
    if (menu_view.more_below())
        strip(RECT{rc.left + 1, rc.bottom - bh, rc.right - 1, rc.bottom - 1}, rc.bottom - bh, L"\xE70D", L"\x25BE");
}
