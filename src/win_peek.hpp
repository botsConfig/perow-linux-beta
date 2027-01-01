// The link preview on Windows (by roman a. s. arco): Alt+click, Alt+Enter or "Preview Link" show a link's page in a card
// over the present one. The rules are in peek.hpp. The card holds a real background tab: its view is moved into the card
// and moved back when the card goes. Members of BrowserApp::Impl, included inside it.
#pragma once

int pk_tab = 0;                          // the tab whose view is in the card; 0: no card
HWND pk_wnd = nullptr, pk_dim = nullptr;
RECT pk_area{};                          // the page area
bool pk_loading = false, pk_shown = false, pk_tracking = false;
int pk_hot = 0;
UINT_PTR pk_timer = 0;
std::wstring pk_painted;                 // what the line shows, to repaint only on a change
KitTips pk_tips;

int pk_line_h() const { return px(48); }

peek::Place pk_place(bool goudp) const {
    peek::Place place;
    place.goudp_tab = goudp;
    place.split_open = split != nullptr;
    const int one = std::max(1, px(100));  // the limits are meant at normal size
    place.width = (pk_area.right - pk_area.left) * 100 / one;
    place.height = (pk_area.bottom - pk_area.top) * 100 / one;
    return place;
}
bool pk_offered(WinTab* src, const std::string& url) const { return src && src == cur && !pk_tab && peek::offered(url, pk_place(src->goudp_view)); }

// A link of the page in front (or of the card) is to be looked at.
void pk_open(WinTab* src, const std::string& url) {
    if (!src) return;
    if (pk_tab) {
        if (src->id == pk_tab && peek::offered(url, pk_place(false))) navigate_tab(src, url);  // only one card
        return;
    }
    if (!pk_offered(src, url)) return;
    const ui_life::TabMode m = ui_life::inherited_tab_mode(src->isolated, src->tor, config.tor_whole_browser);
    WinTab* t = open_tab(url, false, m.isolated, m.tor);
    if (!t) return;
    kit_register(L"PerowPeekDim", pk_dim_proc);
    kit_register(L"PerowPeek", pk_proc);
    pk_dim = CreateWindowExW(WS_EX_LAYERED, L"PerowPeekDim", L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 10, 10, hwnd, nullptr,
                             GetModuleHandleW(nullptr), this);
    pk_wnd = CreateWindowExW(0, L"PerowPeek", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10, 10, hwnd, nullptr,
                             GetModuleHandleW(nullptr), this);
    if (!pk_wnd) {  // no card: the link's tab in front
        if (pk_dim) DestroyWindow(pk_dim);
        pk_dim = nullptr;
        select_tab(t);
        return;
    }
    if (pk_dim) SetLayeredWindowAttributes(pk_dim, 0, 96, LWA_ALPHA);
    pk_tab = t->id;
    pk_loading = true;
    pk_shown = false;
    pk_painted.clear();
    sb_close();
    layout();
    pk_refresh();
}

// Where the card stands in the page area, and its view in it. Called after the pages were placed.
void pk_arrange() {
    if (!pk_tab || !pk_wnd) return;
    const RECT a = pk_area;
    const int width = a.right - a.left;
    RECT card = a;
    if (!is_fullscreen) {  // a video of the card in full screen takes it all
        const int side = px(peek::side_margin(width * 100 / std::max(1, px(100))));
        card = RECT{a.left + side, a.top + px(peek::kEdge), a.right - side, a.bottom - px(peek::kEdge)};
    }
    const int cw = std::max<int>(10, card.right - card.left), ch = std::max<int>(10, card.bottom - card.top);
    const int line = is_fullscreen ? 0 : pk_line_h(), rim = is_fullscreen ? 0 : 1;
    if (pk_dim) SetWindowPos(pk_dim, HWND_TOP, a.left, a.top, width, a.bottom - a.top, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    SetWindowPos(pk_wnd, HWND_TOP, card.left, card.top, cw, ch, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    const int r = is_fullscreen ? 0 : menu_radius(line);
    SetWindowRgn(pk_wnd, r > 0 ? CreateRoundRectRgn(0, 0, cw + 1, ch + 1, 2 * r, 2 * r) : nullptr, TRUE);
    if (WinTab* t = find_tab_id(pk_tab); t && t->controller) {
        t->controller->put_ParentWindow(pk_wnd);
        t->controller->put_Bounds(RECT{rim, line, cw - rim, ch - std::max(rim, r)});
        t->controller->put_IsVisible(TRUE);
    }
    std::vector<std::pair<RECT, std::wstring>> tips;
    if (line) {
        tips.push_back({pk_open_rect(), to_wide(ui_i18n::say("Open as tab (Ctrl+Enter)"))});
        tips.push_back({pk_close_rect(), to_wide(ui_i18n::say("Close the preview (Esc)"))});
    }
    pk_tips.set(pk_wnd, tips);
    InvalidateRect(pk_wnd, nullptr, FALSE);
}

void pk_place_pages(const RECT& area) {
    pk_area = area;
    pk_arrange();
}

// The title and address change without telling: looked at a few times a second while the card is open.
void pk_refresh() {
    kit_cancel(pk_timer);
    WinTab* t = pk_tab ? find_tab_id(pk_tab) : nullptr;
    if (!t) return;
    const peek::Line line = peek::line_of(t->title == "New Tab" ? std::string() : t->title, tab_web_uri(t).empty() ? t->url : tab_web_uri(t), pk_loading);
    const std::wstring now = to_wide(line.title + "\n" + line.address + (pk_loading ? "\n." : "\n"));
    if (now != pk_painted) {
        pk_painted = now;
        InvalidateRect(pk_wnd, nullptr, FALSE);
    }
    pk_timer = kit_later(250, [this, ia = alive]() {
        if (!*ia) return;
        pk_timer = 0;
        pk_refresh();
    });
}

// Takes the card down; its view goes back to the window.
void pk_release() {
    if (!pk_tab) return;
    WinTab* t = find_tab_id(pk_tab);
    pk_tab = 0;
    kit_cancel(pk_timer);
    pk_tips.close();
    if (t && t->controller) {
        t->controller->put_IsVisible(FALSE);
        t->controller->put_ParentWindow(hwnd);
    }
    if (pk_wnd) DestroyWindow(pk_wnd);
    if (pk_dim) DestroyWindow(pk_dim);
    pk_wnd = pk_dim = nullptr;
    pk_hot = 0;
}

// The card and its tab go.
void pk_close() {
    WinTab* t = pk_tab ? find_tab_id(pk_tab) : nullptr;
    pk_release();
    if (t) close_tab(t);
    if (cur && cur->controller) cur->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

// The card's page becomes an ordinary tab in front.
void pk_keep() {
    WinTab* t = pk_tab ? find_tab_id(pk_tab) : nullptr;
    pk_release();
    if (t) select_tab(t);
}

// A shortcut while the card is open: closing the tab closes the card (true); anything else makes a tab of it first.
bool pk_shortcut(const std::string& action) {
    if (!pk_tab) return false;
    if (peek::for_action(action) == peek::Next::Close) { pk_close(); return true; }
    pk_keep();
    return false;
}

// Escape closes the card, unless a field of its page or of the toolbar has the keyboard; Ctrl+Enter on the card's line
// opens it as a tab. True = used up.
bool pk_key(unsigned vk, bool ctrl, bool alt, bool shift) {
    if (!pk_tab || alt || shift) return false;
    const HWND focus = GetFocus();
    if (vk == VK_RETURN && ctrl && focus == pk_wnd) { pk_keep(); return true; }
    if (vk != VK_ESCAPE || ctrl || is_fullscreen) return false;
    if (focus == url_edit || focus == cmd_edit || (focus && focus == fl_edit)) return false;
    WinTab* t = find_tab_id(pk_tab);
    if (t && t->webview && focus && IsChild(pk_wnd, focus)) {  // the page gets the key too
        const int tab = pk_tab;
        pt_worlds.run(t->webview.Get(), "perow-peek", peek::field_js(), [this, tab, ia = alive](bool, std::string answer) {
            if (*ia && pk_tab == tab && answer != "field") post_ui([this, tab, ia]() { if (*ia && pk_tab == tab) pk_close(); });
        });
        return false;
    }
    post_ui([this, ia = alive]() { if (*ia) pk_close(); });
    return true;
}

// ---- the card's line ----
RECT pk_close_rect() const {
    RECT rc{};
    GetClientRect(pk_wnd, &rc);
    const int side = px(30), top = (pk_line_h() - side) / 2;
    return RECT{rc.right - px(9) - side, top, rc.right - px(9), top + side};
}
RECT pk_open_rect() const {
    const RECT x = pk_close_rect();
    const int w = kit_text_width(pk_wnd, menu_font, to_wide(ui_i18n::say("Open as tab"))) + px(20);
    return RECT{x.left - px(8) - w, x.top, x.left - px(8), x.bottom};
}

void pk_paint() {
    KitPaint p(pk_wnd);
    const HDC dc = p.dc;
    fill_rc(dc, p.rc, col.panel);
    if (is_fullscreen) return;
    frame_rc(dc, p.rc, col.border, 1);
    WinTab* t = find_tab_id(pk_tab);
    if (!t) return;
    const peek::Line line = peek::line_of(t->title == "New Tab" ? std::string() : t->title, tab_web_uri(t).empty() ? t->url : tab_web_uri(t), pk_loading);
    const int h = pk_line_h();
    const RECT open = pk_open_rect(), close = pk_close_rect();
    int x = px(12);
    draw_text_rc(dc, std::wstring(icons_fluent ? (pk_loading ? L"\xE72C" : L"\xE774") : (pk_loading ? L"\x21BB" : L"\x25CB")),
                 RECT{x, 0, x + px(20), h}, col.muted, icon_font, DT_CENTER | DT_VCENTER);
    x += px(28);
    if (line.not_secure) {
        const std::wstring badge = to_wide(ui_i18n::say("Not secure"));
        const int w = kit_text_width(pk_wnd, menu_key_font, badge) + px(14);
        const RECT r{x, h / 2 - px(10), x + w, h / 2 + px(10)};
        round_box(dc, r, ctl_radius(px(20)), col.panel, col.danger, 1, col.panel);
        draw_text_rc(dc, badge, r, col.danger, menu_key_font, DT_CENTER | DT_VCENTER);
        x += w + px(8);
    }
    const int right = open.left - px(10);
    const std::wstring title = line.waiting ? to_wide(ui_i18n::say("Loading\xE2\x80\xA6")) : to_wide(line.title);
    const bool two = !line.address.empty();
    draw_text_rc(dc, title, RECT{x, two ? px(5) : 0, right, two ? h / 2 + px(2) : h}, col.fg, tab_font_active, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    if (two) {
        std::wstring address = to_wide(line.address);
        std::wstring host = to_wide(line.host);
        // A host too long for the line stands alone, cut at its start: the end names the website.
        if (!host.empty() && kit_text_width(pk_wnd, menu_key_font, host) > right - x) {
            while (host.size() > 8 && kit_text_width(pk_wnd, menu_key_font, L"\x2026" + host) > right - x) host.erase(0, 1);
            address = L"\x2026" + host;
        }
        draw_text_rc(dc, address, RECT{x, h / 2, right, h - px(5)}, col.muted, menu_key_font, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    round_box(dc, open, ctl_radius(open.bottom - open.top), pk_hot == 1 ? col.card : col.panel, col.border, 1, col.panel);
    draw_text_rc(dc, to_wide(ui_i18n::say("Open as tab")), open, col.fg, menu_font, DT_CENTER | DT_VCENTER);
    if (pk_hot == 2) round_box(dc, close, ctl_radius(close.bottom - close.top), col.card, col.card, 1, col.panel);
    draw_text_rc(dc, std::wstring(icons_fluent ? L"\xE711" : L"\x2715"), close, col.fg, icon_font, DT_CENTER | DT_VCENTER);
    fill_rc(dc, RECT{0, h - 1, p.rc.right, h}, col.border);
}

int pk_part_at(LPARAM lp) const {
    const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    const RECT open = pk_open_rect(), close = pk_close_rect();
    return PtInRect(&open, pt) ? 1 : PtInRect(&close, pt) ? 2 : 0;
}

static LRESULT CALLBACK pk_dim_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_ERASEBKGND) {
        RECT rc{};
        GetClientRect(h, &rc);
        FillRect(reinterpret_cast<HDC>(wp), &rc, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        return 1;
    }
    if (self && *self->alive && msg == WM_LBUTTONDOWN) {  // a click beside the card closes it
        self->post_ui([self, ia = self->alive]() { if (*ia) self->pk_close(); });
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static LRESULT CALLBACK pk_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !*self->alive || self->pk_wnd != h) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: self->pk_paint(); return 0;
        case WM_MOUSEMOVE: {
            const int at = self->pk_part_at(lp);
            if (at != self->pk_hot) { self->pk_hot = at; InvalidateRect(h, nullptr, FALSE); }
            if (!self->pk_tracking) { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); self->pk_tracking = true; }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->pk_tracking = false;
            self->pk_hot = 0;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN: SetFocus(h); return 0;  // a click on the line takes the keyboard there, for Ctrl+Enter
        case WM_LBUTTONUP: {
            const int at = self->pk_part_at(lp);
            if (at) self->post_ui([self, at, ia = self->alive]() {
                if (!*ia) return;
                if (at == 1) self->pk_keep();
                else self->pk_close();
            });
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
