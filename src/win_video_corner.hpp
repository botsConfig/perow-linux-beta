// The video in the corner on Windows (by roman a. s. arco): the playing video stays in a small box over the page area
// while other tabs are used. The tab keeps its view: it is moved into the box and moved back, and the video fills it
// (video_tools.hpp). Members of BrowserApp::Impl, included inside it.
#pragma once

int vc_tab = 0;  // the tab whose video is in the box; 0: no box
HWND vc_wnd = nullptr;
RECT vc_area{};  // the page area
playing::Size vc_size;  // the picture, at normal size
bool vc_left = false, vc_full = false, vc_offered = false, vc_tracking = false;  // the offer is made once per start
int vc_hot = 0;
std::wstring vc_title;
std::map<int, unsigned long long> vc_seen;  // when each tab was last brought to the front
unsigned long long vc_seq = 0;
KitTips vc_tips;

bool vc_holds(const WinTab* t) const { return t && vc_tab && t->id == vc_tab; }

// The picture of a box in this window; 0 x 0 when the page area is too small.
playing::Size vc_room() const {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const int one = std::max(1, px(100));  // the limits are meant at normal size
    return playing::box_size((vc_area.right - vc_area.left) * 100 / one, (vc_area.bottom - vc_area.top) * 100 / one,
                             static_cast<int>(rc.right) * 100 / one);
}

void vc_to_corner(int tab, bool say_why) {
    WinTab* t = find_tab_id(tab);
    if (!t || !t->webview || t == split || vc_holds(t)) return;
    if (pk_tab == t->id) pk_keep();  // the card becomes a tab in front, then as for any tab
    if (!vt_scripted(*t)) {
        if (say_why) vt_say("There is no video on this page.");
        return;
    }
    if (!vc_room().w) {
        if (say_why) vt_say("The window is too small for that.");
        return;
    }
    vt_leave(t);  // a video that fills the tab is put back first
    vt_eval(t, video_tools::fill_script(), [this, say_why](WinTab* x, const std::string& code) {
        if (code != "filled") {
            if (say_why) vt_say(video_tools::result_text(code));
            return;
        }
        vt_filled.insert(x->id);
        if (x == split || vc_holds(x)) { vt_leave(x); return; }
        if (x == cur) {  // the corner is for watching beside another tab: show the one used before
            if (!say_why) { vt_leave(x); return; }  // by itself: the user is back already and stays
            WinTab* other = nullptr;
            for (const auto& o : tabs)
                if (o.get() != x && o.get() != split && (!other || vc_seen[o->id] > vc_seen[other->id])) other = o.get();
            if (other) select_tab(other);
            else run_action("new_tab");
            if (cur == x) { vt_leave(x); return; }
        }
        if (!vc_open(x)) vt_leave(x);
    });
}

void vc_action() {
    if (WinTab* t = find_tab_id(vc_tab)) select_tab(t);
    else if (cur) vc_to_corner(cur->id, true);
}

// A filled tab's view goes into a new box. A second video replaces the first.
bool vc_open(WinTab* t) {
    const playing::Size size = vc_room();
    if (!t->controller || !size.w) return false;
    vc_close();
    kit_register(L"PerowCorner", vc_proc);
    vc_wnd = CreateWindowExW(0, L"PerowCorner", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10, 10, hwnd,
                             nullptr, GetModuleHandleW(nullptr), this);
    if (!vc_wnd) return false;
    vc_tab = t->id;
    vc_size = size;
    vc_hot = 0;
    const auto known = pl_tabs.find(t->id);
    vc_title = to_wide(playing::clean_text(pl_title(*t, known == pl_tabs.end() ? playing::Info{} : known->second.info)));
    vt_eval(t, video_tools::box_script());  // the video's own full screen button may work from here
    layout();
    if (cur && cur->controller && GetFocus() != url_edit) cur->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    pl_wake();
    pl_update();
    return true;
}

// Takes the box down without laying the window out: the view goes back to the window and the video to its place.
void vc_drop() {
    if (!vc_tab) return;
    WinTab* t = find_tab_id(vc_tab);
    vc_tab = 0;
    if (vc_full) {
        vc_full = false;
        if (t) vt_eval(t, video_tools::leave_full_screen_script());
        post_ui([this, ia = alive]() { if (*ia) set_fullscreen(false, false); });
    }
    if (t && t->controller) {
        t->controller->put_IsVisible(FALSE);
        t->controller->put_ParentWindow(hwnd);
    }
    vt_leave(t);
    vc_tips.close();
    if (vc_wnd) DestroyWindow(vc_wnd);
    vc_wnd = nullptr;
}

void vc_close() {
    if (!vc_tab) return;
    vc_drop();
    layout();
    pl_update();
}

// A new document, or the page took its video back (pushState, a new video element): an ordinary tab again.
void vc_page_left(const WinTab* t) {
    if (vc_holds(t)) vc_close();
}
void vc_closing(const WinTab* t) {
    vc_seen.erase(t->id);
    if (!vc_holds(t)) return;
    vt_forget(t);  // no script for a view that closes
    vc_drop();
}

// ==================== LEAVING A TAB ====================
// select_tab, before the tab in front changes.
void vc_leaving(const WinTab* next) {
    if (!next) return;
    vc_seen[next->id] = ++vc_seq;
    if (vc_full && next != cur) vc_leave_full();
    if (!cur || cur == next) return;
    // After the switch: only then is it known which tab is in front.
    post_ui([this, ia = alive, tab = cur->id]() { if (*ia) vc_left_behind(tab); });
}

bool vc_still_left(const WinTab* t) const {
    return t && t != cur && t != split && t->id != pk_tab && vt_scripted(*t) && !vc_holds(t) && t->audible;
}

void vc_left_behind(int tab) {
    WinTab* t = find_tab_id(tab);
    if (!vc_still_left(t) || (vc_offered && !config.video_corner)) return;
    vt_eval(t, playing::info_script(), [this](WinTab* x, const std::string& json) {
        const playing::Info info = playing::parse_info(json);
        if (!info.ok || !info.video || info.paused || info.ended || info.foreign || !vc_still_left(x)) return;
        if (config.video_corner) { vc_to_corner(x->id, false); return; }
        if (vc_offered || !vc_room().w) return;
        vc_offered = true;
        show_status_toast_action(ui_i18n::say("The video keeps playing."), ui_i18n::say("Show in the corner"),
                                 [this, id = x->id]() { vc_to_corner(id, true); }, 7000);
    });
}

// ==================== FULL SCREEN ====================
// The video's own button in the box: the box takes the whole window and comes back. True: the tab is the box's.
bool vc_full_changed(const WinTab* t, ICoreWebView2* view) {
    if (!vc_holds(t)) return false;
    BOOL full = FALSE;
    if (!view || FAILED(view->get_ContainsFullScreenElement(&full))) return true;
    vc_full = full != FALSE;
    set_fullscreen(vc_full, false);
    layout();
    return true;
}

// The browser left full screen by itself (tab switch, F11): the page leaves it too.
void vc_leave_full() {
    vc_full = false;
    if (WinTab* t = find_tab_id(vc_tab)) vt_eval(t, video_tools::leave_full_screen_script());
    set_fullscreen(false, false);
}

// ==================== THE BOX ====================
int vc_line_h() const { return px(32); }

// Before the pages are placed: a held tab that is shown as a tab again gets its view back.
void vc_check() {
    if (!vc_tab) return;
    WinTab* t = find_tab_id(vc_tab);
    if (!t || t == cur || t == split) { vc_drop(); return; }
    if (vc_full && !is_fullscreen) {
        vc_full = false;
        vt_eval(t, video_tools::leave_full_screen_script());
    }
}

// After the pages are placed: at the lower right or left of the page area, or over all of it in full screen.
void vc_place_pages(const RECT& area) {
    vc_area = area;
    WinTab* t = find_tab_id(vc_tab);
    if (!t || !t->controller || !vc_wnd) return;
    const int rim = vc_full ? 0 : 1, line = vc_full ? 0 : vc_line_h();
    int x = area.left, y = area.top, w = area.right - area.left, h = area.bottom - area.top;
    if (!vc_full) {
        w = px(vc_size.w) + 2 * rim;
        h = px(vc_size.h) + line + 2 * rim;
        x = vc_left ? area.left + px(16) : area.right - px(16) - w;
        y = area.bottom - px(vc_left ? 48 : 16) - h;  // at the left the address of a hovered link shows below
    }
    SetWindowPos(vc_wnd, HWND_TOP, x, y, w, h, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    t->controller->put_ParentWindow(vc_wnd);
    t->controller->put_Bounds(RECT{rim, rim + line, w - rim, h - rim});
    t->controller->put_IsVisible(TRUE);
    std::vector<std::pair<RECT, std::wstring>> tips;
    if (line) {
        tips.push_back({vc_title_rect(), vc_title});
        tips.push_back({vc_part(2), to_wide(ui_i18n::say("Move to the other side"))});
        tips.push_back({vc_part(3), to_wide(ui_i18n::say("Close"))});
    }
    vc_tips.set(vc_wnd, tips);
    InvalidateRect(vc_wnd, nullptr, FALSE);
}

// The buttons of the box's line, from the right: 3 close, 2 other side, 1 back to the tab.
RECT vc_part(int part) const {
    RECT rc{};
    GetClientRect(vc_wnd, &rc);
    const int side = px(28), top = 1 + (vc_line_h() - side) / 2;
    const int close = static_cast<int>(rc.right) - px(3) - side, other = close - px(4) - side;
    if (part == 3) return RECT{close, top, close + side, top + side};
    if (part == 2) return RECT{other, top, other + side, top + side};
    const int w = kit_text_width(vc_wnd, menu_key_font, to_wide(ui_i18n::say(playing::corner_label(true)))) + px(18);
    return RECT{other - px(4) - w, top, other - px(4), top + side};
}
RECT vc_title_rect() const { return RECT{px(12), 1, std::max<LONG>(px(12), vc_part(1).left - px(6)), 1 + vc_line_h()}; }

void vc_paint() {
    KitPaint p(vc_wnd);
    const HDC dc = p.dc;
    fill_rc(dc, p.rc, vc_full ? RGB(0, 0, 0) : col.bar);
    if (vc_full) return;
    frame_rc(dc, p.rc, col.strong, 1);
    fill_rc(dc, RECT{1, vc_line_h(), p.rc.right - 1, vc_line_h() + 1}, col.border);
    draw_text_rc(dc, vc_title, vc_title_rect(), col.fg, menu_head_font, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    const RECT back = vc_part(1);
    round_box(dc, back, ctl_radius(back.bottom - back.top), vc_hot == 1 ? col.card : col.bar, col.border, 1, col.bar);
    draw_text_rc(dc, to_wide(ui_i18n::say(playing::corner_label(true))), back, col.fg, menu_key_font, DT_CENTER | DT_VCENTER);
    for (int part = 2; part <= 3; ++part) {
        const RECT r = vc_part(part);
        if (vc_hot == part) round_box(dc, r, ctl_radius(r.bottom - r.top), col.card, col.card, 1, col.bar);
        const wchar_t* glyph = part == 3 ? (icons_fluent ? L"\xE711" : L"\x2715")
                             : vc_left ? (icons_fluent ? L"\xE72A" : L"\x2192") : (icons_fluent ? L"\xE72B" : L"\x2190");
        draw_text_rc(dc, std::wstring(glyph), r, col.fg, icon_font, DT_CENTER | DT_VCENTER);
    }
}

int vc_part_at(LPARAM lp) const {
    const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    for (int part = 1; !vc_full && part <= 3; ++part) {
        const RECT r = vc_part(part);
        if (PtInRect(&r, pt)) return part;
    }
    return 0;
}

void vc_press(int part) {
    WinTab* t = find_tab_id(vc_tab);
    if (!t) return;
    if (part == 1) {
        select_tab(t);  // selecting the tab puts the view back
    } else if (part == 2) {
        vc_left = !vc_left;
        layout();
    } else {
        vt_eval(t, playing::play_script(false));
        vc_close();
    }
}

static LRESULT CALLBACK vc_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !*self->alive || self->vc_wnd != h) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: self->vc_paint(); return 0;
        case WM_MOUSEMOVE: {
            const int at = self->vc_part_at(lp);
            if (at != self->vc_hot) { self->vc_hot = at; InvalidateRect(h, nullptr, FALSE); }
            if (!self->vc_tracking) { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); self->vc_tracking = true; }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->vc_tracking = false;
            self->vc_hot = 0;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP: {  // the keyboard stays in the page
            const int at = self->vc_part_at(lp);
            if (at) self->post_ui([self, at, ia = self->alive]() { if (*ia) self->vc_press(at); });
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
