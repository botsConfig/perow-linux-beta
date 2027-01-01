// "What is playing" on Windows (by roman a. s. arco): the music button of the toolbar and its list, where a tab with
// sound is paused, muted or gone to. The page scripts, the rules and the texts are in playing.hpp; nothing is stored.
// Members of BrowserApp::Impl, included inside it.
#pragma once

static constexpr int kIdPlaying = 1071;      // the music button of the toolbar
static constexpr int kIdMenuPlaying = 2071;  // "What is playing" in the menu of a window with no room for the button

struct PlPlayed { playing::Since since; playing::Info info; bool refused = false; };  // refused: Play left it paused
struct PlRow {
    int tab = 0;
    std::string title, site, note;
    bool paused = false, muted = false, can_pause = true, video = false, in_corner = false;
    bool operator==(const PlRow&) const = default;
};
struct PlPlace { RECT title{}, play{}, mute{}, corner{}, note{}; };

std::map<int, PlPlayed> pl_tabs;  // what is known about a tab's sound, by tab id
UINT_PTR pl_timer = 0;
int pl_ticks = 0;
bool pl_wanted = false, pl_in_bar = false;  // some tab has a row; the button stands in the toolbar

HWND pl_wnd = nullptr;  // the list
std::vector<PlRow> pl_list;
int pl_row = 0, pl_col = 0, pl_hot_row = -1, pl_hot_col = -1;  // where the keyboard and the mouse are
int pl_scroll = 0;
bool pl_tracking = false;
ULONGLONG pl_closed_at = 0;
KitTips pl_tips;

static std::int64_t pl_now() { return static_cast<std::int64_t>(GetTickCount64()); }

// ==================== WHAT THE TABS PLAY ====================
// WebView2 says that a tab's sound started or stopped (WinTab::audible).
void pl_audio_changed(WinTab* t) {
    const bool sound = t->audible;
    auto found = pl_tabs.find(t->id);
    if (found == pl_tabs.end()) {
        if (!sound) return;
        found = pl_tabs.emplace(t->id, PlPlayed{}).first;
    }
    PlPlayed& p = found->second;
    if (sound) {
        p.since.silent = 0;
        p.refused = false;
        if (!p.since.started) p.since.started = pl_now();
    } else {
        if (p.since.started && !p.since.silent && pl_now() - p.since.started >= playing::kListAfter) p.since.heard = true;
        if (!p.since.heard) p.since.started = 0;  // too short to be listed: the two seconds count anew
        else if (!p.since.silent) p.since.silent = pl_now();
    }
    pl_wake();
    pl_read(t);
    pl_update();
}

// The pages are asked only while something can change: sound, an open list, a row on its way out.
void pl_wake() {
    if (pl_timer) return;
    pl_ticks = 0;
    pl_tick_later();
}
void pl_tick_later() {
    pl_timer = kit_later(500, [this, ia = alive]() { if (*ia) pl_tick(); });
}
void pl_tick() {
    pl_timer = 0;
    const bool read = ++pl_ticks % 2 == 0;  // the pages are asked once a second
    const std::int64_t now = pl_now();
    // The box's page is asked with or without a row: it may take its video back at any time.
    WinTab* corner = find_tab_id(vc_tab);
    bool more = corner != nullptr;
    if (corner && read) pl_read(corner);
    for (const auto& t : tabs) {
        if (t.get() == corner) continue;
        const auto known = pl_tabs.find(t->id);
        if (known == pl_tabs.end() || !playing::ask_again(known->second.since, known->second.info, now, pl_list_open())) continue;
        more = true;
        if (read) pl_read(t.get());
    }
    pl_update();
    if (more) pl_tick_later();
}

void pl_read(WinTab* t) {
    if (!t || !vt_scripted(*t)) return;
    vt_eval(t, playing::info_script(), [this](WinTab* x, const std::string& json) {
        const playing::Info info = playing::parse_info(json);
        if (info.unfilled && vc_holds(x)) vc_page_left(x);
        const auto known = pl_tabs.find(x->id);
        if (known == pl_tabs.end()) return;
        known->second.info = info;
        if (known->second.info.ok && !known->second.info.paused) known->second.refused = false;
        pl_update();
    });
}

// A new document, or the tab is closed: what was known about its sound is gone.
void pl_forget(const WinTab* t) {
    if (pl_tabs.erase(t->id)) post_ui([this, ia = alive]() { if (*ia) pl_update(); });
}

// The name of the piece with its artist when the website gives one, else the name of the tab. From the page: cut short.
std::string pl_title(const WinTab& t, const playing::Info& info) const {
    if (!info.title.empty()) return info.artist.empty() ? info.title : info.title + " \xE2\x80\x94 " + info.artist;
    const std::string name = t.title.empty() ? t.url : t.title;
    std::size_t end = 0;
    for (int chars = 0; end < name.size() && chars < 200; ++chars) end += std::max<std::size_t>(1, ui_life::utf8_len_at(name, end));
    return name.substr(0, std::min(end, name.size()));
}

std::vector<PlRow> pl_rows() const {
    std::vector<PlRow> rows;
    const std::int64_t now = pl_now();
    for (const auto& t : tabs) {
        const auto known = pl_tabs.find(t->id);
        if (!t->webview || known == pl_tabs.end() || !playing::listed(known->second.since, known->second.info, now)) continue;
        const PlPlayed& p = known->second;
        const bool scripted = vt_scripted(*t);
        const std::string engine_url = tab_web_uri(t.get());  // the page that plays, not one still loading
        PlRow row;
        row.tab = t->id;
        row.title = playing::clean_text(pl_title(*t, p.info));
        row.site = playing::clean_text(PrivacyManager::extract_site_host(engine_url.empty() ? t->url : engine_url));
        row.muted = is_muted(t.get());
        row.can_pause = scripted && !p.info.foreign;
        row.paused = row.can_pause && p.info.ok ? p.info.paused || p.info.ended : !t->audible;
        row.in_corner = vc_holds(t.get());
        row.video = row.in_corner || (scripted && p.info.video && !p.info.foreign && t.get() != split);
        if (row.can_pause && p.refused) row.note = "Press Play on the page itself.";
        row.note = playing::row_note(row.can_pause, row.note);
        rows.push_back(std::move(row));
    }
    return rows;
}

void pl_update() {
    const std::int64_t now = pl_now();
    for (auto it = pl_tabs.begin(); it != pl_tabs.end();) {
        PlPlayed& p = it->second;
        if (p.since.started && !p.since.silent && now - p.since.started >= playing::kListAfter) p.since.heard = true;
        // Ended or removed long enough ago: a new sound of this page has to last two seconds again.
        if (p.since.heard && p.since.silent && !playing::listed(p.since, p.info, now)) it = pl_tabs.erase(it);
        else ++it;
    }
    const bool wanted = !pl_rows().empty();
    if (wanted != pl_wanted) {
        pl_wanted = wanted;
        layout();
    }
    pl_list_refresh();
}

void pl_play_pause(WinTab* t) {
    const auto known = t ? pl_tabs.find(t->id) : pl_tabs.end();
    if (known == pl_tabs.end() || !vt_scripted(*t)) return;
    const playing::Info& info = known->second.info;
    const bool play = info.ok ? info.paused || info.ended : !t->audible;
    known->second.refused = false;
    vt_eval(t, playing::play_script(play));
    // A website may refuse or undo it: the state read back after half a second decides.
    kit_later(500, [this, ia = alive, tab = t->id, play]() {
        if (!*ia) return;
        vt_eval(find_tab_id(tab), playing::info_script(), [this, play](WinTab* x, const std::string& json) {
            const auto it = pl_tabs.find(x->id);
            if (it == pl_tabs.end()) return;
            it->second.info = playing::parse_info(json);
            it->second.refused = play && it->second.info.paused;
            pl_update();
        });
    });
}

// ==================== THE BUTTON ====================
// The place in the toolbar's order where the button stands: right of the downloads button, else left of the menu.
static std::size_t pl_slot(const chrome::ToolbarPlan& plan) {
    std::size_t at = 0, menu = 0;
    for (const auto& sl : plan.order) {
        if (sl.item == chrome::Item::Downloads) return at + 1;
        if (sl.item == chrome::Item::Menu) menu = at;
        ++at;
    }
    return menu;
}
void pl_show_button(bool show) {
    if (HWND b = GetDlgItem(hwnd, kIdPlaying)) {
        ShowWindow(b, show ? SW_SHOW : SW_HIDE);
        if (show) InvalidateRect(b, nullptr, FALSE);
    }
}

// ==================== THE LIST ====================
bool pl_list_open() const { return pl_wnd && IsWindowVisible(pl_wnd); }
int pl_width() const { return px(370); }
int pl_head_h() const { return px(32); }

// Where everything of the rows stands, unscrolled; the height of the whole content.
int pl_geometry(std::vector<PlPlace>& out) const {
    out.clear();
    const int w = pl_width(), side = px(34), gap = px(6), left = px(5), right = w - px(5);
    int y = pl_head_h();
    HDC dc = GetDC(pl_wnd);
    HGDIOBJ old = dc ? SelectObject(dc, menu_key_font) : nullptr;
    for (const PlRow& row : pl_list) {
        PlPlace p;
        const int top = y + (px(44) - side) / 2;
        p.mute = RECT{right - side, top, right, top + side};
        p.play = RECT{p.mute.left - gap - side, top, p.mute.left - gap, top + side};
        p.title = RECT{left, y, p.play.left - gap, y + px(44)};
        y += px(44);
        if (!row.note.empty() && dc) {
            RECT m{0, 0, right - px(48), 0};
            DrawTextW(dc, to_wide(ui_i18n::say(row.note)).c_str(), -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
            p.note = RECT{px(43), y, right - px(5), y + static_cast<int>(m.bottom)};
            y = p.note.bottom + px(4);
        }
        if (row.video) {
            const int bw = kit_text_width(pl_wnd, menu_font, to_wide(ui_i18n::say(playing::corner_label(row.in_corner)))) + px(24);
            p.corner = RECT{px(43), y + px(1), std::min(px(43) + bw, right), y + px(31)};
            y += px(34);
        }
        y += px(4);
        out.push_back(p);
    }
    if (dc) { SelectObject(dc, old); ReleaseDC(pl_wnd, dc); }
    return y + px(4);
}

// Under its button, or under the menu button when the window has no room for one. It scrolls from 400 px of rows on.
void pl_place_list() {
    HWND anchor = GetDlgItem(hwnd, kIdPlaying);
    if (!anchor || !IsWindowVisible(anchor)) anchor = GetDlgItem(hwnd, kIdMenu);
    RECT br{}, wr{};
    GetWindowRect(anchor, &br);
    GetWindowRect(hwnd, &wr);
    std::vector<PlPlace> places;
    const int content = pl_geometry(places), w = pl_width(), y = br.bottom + px(4);
    const int most = pl_head_h() + std::clamp<int>(static_cast<int>(wr.bottom) - y - px(16) - pl_head_h(), px(100), px(400));
    const int h = std::min(content, most);
    const int x = std::clamp<int>(br.right - w, wr.left + px(8), std::max<int>(wr.left + px(8), wr.right - w - px(8)));
    pl_scroll = std::clamp(pl_scroll, 0, content - h);
    SetWindowPos(pl_wnd, HWND_TOP, x, y, w, h, SWP_SHOWWINDOW);
    const int r = menu_radius(px(36));
    SetWindowRgn(pl_wnd, r > 0 ? CreateRoundRectRgn(0, 0, w + 1, h + 1, 2 * r, 2 * r) : nullptr, TRUE);
    pl_set_tips();
    InvalidateRect(pl_wnd, nullptr, FALSE);
}

void pl_set_tips() {
    std::vector<PlPlace> places;
    pl_geometry(places);
    std::vector<std::pair<RECT, std::wstring>> tips;
    for (std::size_t i = 0; i < places.size(); ++i) {
        const PlRow& row = pl_list[i];
        auto add = [&](RECT r, const std::wstring& text) {
            OffsetRect(&r, 0, -pl_scroll);
            if (r.top >= pl_head_h()) tips.push_back({r, text});
        };
        add(places[i].title, to_wide(row.title + "\n" + row.site));
        add(places[i].play, to_wide(ui_i18n::say(playing::play_label(row.paused))));
        add(places[i].mute, to_wide(ui_i18n::say(playing::mute_label(row.muted))));
    }
    pl_tips.set(pl_wnd, tips);
}

void pl_close_list() {
    if (!pl_list_open()) return;
    ShowWindow(pl_wnd, SW_HIDE);
    pl_closed_at = GetTickCount64();
    pl_tips.close();
    if (HWND b = GetDlgItem(hwnd, kIdPlaying)) InvalidateRect(b, nullptr, FALSE);
}

void pl_toggle_list() {
    if (pl_list_open()) { pl_close_list(); return; }
    if (GetTickCount64() - pl_closed_at < 250) return;  // the click on the button that just closed it
    pl_list = pl_rows();
    if (pl_list.empty()) return;
    if (!pl_wnd) {
        kit_register(L"PerowPlaying", pl_proc);
        pl_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"PerowPlaying", L"", WS_POPUP, 0, 0, 10, 10, hwnd, nullptr, GetModuleHandleW(nullptr), this);
    }
    if (!pl_wnd) return;
    hide_menu();
    hide_suggestions();
    pl_row = pl_col = pl_scroll = 0;
    pl_hot_row = pl_hot_col = -1;
    pl_place_list();
    SetForegroundWindow(pl_wnd);
    SetFocus(pl_wnd);
    if (HWND b = GetDlgItem(hwnd, kIdPlaying)) InvalidateRect(b, nullptr, FALSE);
    for (const auto& t : tabs)  // the rows may be old: ask the pages
        if (pl_tabs.count(t->id)) pl_read(t.get());
    pl_wake();
}

void pl_list_refresh() {
    if (!pl_list_open()) return;
    std::vector<PlRow> rows = pl_rows();
    if (rows.empty()) { pl_close_list(); return; }
    if (rows == pl_list) return;
    // The same row as before; one that went gives the keyboard to the row now in its place.
    const int was = pl_row >= 0 && pl_row < static_cast<int>(pl_list.size()) ? pl_list[static_cast<std::size_t>(pl_row)].tab : 0;
    pl_list = std::move(rows);
    pl_row = std::min(pl_row, static_cast<int>(pl_list.size()) - 1);
    for (std::size_t i = 0; i < pl_list.size(); ++i)
        if (pl_list[i].tab == was) pl_row = static_cast<int>(i);
    if (!pl_has_stop(pl_row, pl_col)) pl_col = 0;
    pl_hot_row = pl_hot_col = -1;
    pl_place_list();
}

// Columns of a row: 0 title, 1 play, 2 mute, 3 the corner.
bool pl_has_stop(int row, int col) const {
    if (row < 0 || row >= static_cast<int>(pl_list.size()) || col < 0 || col > 3) return false;
    const PlRow& r = pl_list[static_cast<std::size_t>(row)];
    return col == 1 ? r.can_pause : col == 3 ? r.video : true;
}

void pl_press(int row, int col) {
    if (!pl_has_stop(row, col)) return;
    const PlRow r = pl_list[static_cast<std::size_t>(row)];  // a copy: the calls below may build the list again
    WinTab* t = find_tab_id(r.tab);
    if (!t) return;
    if (col == 0 || (col == 3 && r.in_corner)) {
        pl_close_list();
        select_tab(t);
        return;
    }
    if (col == 1) pl_play_pause(t);
    else if (col == 2) toggle_mute_tab(t);
    else vc_to_corner(t->id, true);
    pl_update();
}

void pl_paint() {
    KitPaint p(pl_wnd);
    const HDC dc = p.dc;
    fill_rc(dc, p.rc, col.panel);
    std::vector<PlPlace> places;
    pl_geometry(places);
    SaveDC(dc);
    IntersectClipRect(dc, 0, pl_head_h(), p.rc.right, p.rc.bottom);
    const bool keys = GetFocus() == pl_wnd;
    auto back = [&](const RECT& r, int row, int column) {
        const bool hot = pl_hot_row == row && pl_hot_col == column, focused = keys && pl_row == row && pl_col == column;
        const COLORREF fill = hot ? col.card : col.panel;
        round_box(dc, r, ctl_radius(r.bottom - r.top), fill, focused ? col.accent : fill, 1, col.panel);
    };
    for (std::size_t i = 0; i < places.size(); ++i) {
        const PlRow& row = pl_list[i];
        PlPlace at = places[i];
        for (RECT* r : {&at.title, &at.play, &at.mute, &at.corner, &at.note}) OffsetRect(r, 0, -pl_scroll);
        const int n = static_cast<int>(i), mid = (at.title.top + at.title.bottom) / 2;
        back(at.title, n, 0);
        draw_text_rc(dc, std::wstring(icons_fluent ? L"\xE8D6" : L"\x266B"), RECT{at.title.left + px(8), at.title.top, at.title.left + px(30), at.title.bottom},
                     col.fg, icon_font, DT_CENTER | DT_VCENTER);
        const int x = at.title.left + px(38);
        draw_text_rc(dc, to_wide(row.title), RECT{x, at.title.top + px(4), at.title.right - px(6), mid + px(2)}, col.fg, menu_font,
                     DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        draw_text_rc(dc, to_wide(row.site), RECT{x, mid, at.title.right - px(6), at.title.bottom - px(3)}, col.muted, menu_key_font,
                     DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        back(at.play, n, 1);
        draw_text_rc(dc, std::wstring(icons_fluent ? (row.paused ? L"\xE768" : L"\xE769") : (row.paused ? L"\x25B6" : L"||")), at.play,
                     row.can_pause ? col.fg : mix_color(col.muted, col.panel, 0.5), icon_font, DT_CENTER | DT_VCENTER);
        back(at.mute, n, 2);
        draw_text_rc(dc, std::wstring(icons_fluent ? (row.muted ? L"\xE74F" : L"\xE767") : (row.muted ? L"x" : L"\x266A")), at.mute,
                     col.fg, icon_font, DT_CENTER | DT_VCENTER);
        if (!row.note.empty()) {
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, col.muted);
            HGDIOBJ old = SelectObject(dc, menu_key_font);
            DrawTextW(dc, to_wide(ui_i18n::say(row.note)).c_str(), -1, &at.note, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, old);
        }
        if (row.video) {
            const bool hot = pl_hot_row == n && pl_hot_col == 3, focused = keys && pl_row == n && pl_col == 3;
            round_box(dc, at.corner, ctl_radius(at.corner.bottom - at.corner.top), hot ? col.card : col.panel,
                      focused ? col.accent : col.border, 1, col.panel);
            draw_text_rc(dc, to_wide(ui_i18n::say(playing::corner_label(row.in_corner))), at.corner, col.fg, menu_font, DT_CENTER | DT_VCENTER);
        }
    }
    RestoreDC(dc, -1);
    draw_text_rc(dc, to_wide(ui_i18n::say("What is playing")), RECT{px(17), px(4), p.rc.right - px(8), pl_head_h()}, col.muted,
                 menu_head_font, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    pl_rim(dc, p.rc);
}
// The rim of the list, over whatever scrolled under it.
void pl_rim(HDC dc, const RECT& rc) const {
    HPEN pen = CreatePen(PS_SOLID, 1, col.border);
    HGDIOBJ old_pen = SelectObject(dc, pen), old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    const int r = menu_radius(px(36));
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, 2 * r, 2 * r);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

bool pl_hit(LPARAM lp, int& row, int& column) const {
    const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp) + pl_scroll};
    if (GET_Y_LPARAM(lp) < pl_head_h()) return false;
    std::vector<PlPlace> places;
    pl_geometry(places);
    for (std::size_t i = 0; i < places.size(); ++i) {
        const RECT* cells[4] = {&places[i].title, &places[i].play, &places[i].mute, &places[i].corner};
        for (int c = 0; c < 4; ++c)
            if (pl_has_stop(static_cast<int>(i), c) && PtInRect(cells[c], pt)) { row = static_cast<int>(i); column = c; return true; }
    }
    return false;
}

void pl_scroll_by(int dy) {
    std::vector<PlPlace> places;
    const int content = pl_geometry(places);
    RECT rc{};
    GetClientRect(pl_wnd, &rc);
    const int to = std::clamp(pl_scroll + dy, 0, std::max(0, content - static_cast<int>(rc.bottom)));
    if (to == pl_scroll) return;
    pl_scroll = to;
    pl_set_tips();
    InvalidateRect(pl_wnd, nullptr, FALSE);
}

// Up and Down go from row to row, Left and Right within one, Tab through everything; Enter and Space press.
void pl_key(WPARAM key) {
    const int rows = static_cast<int>(pl_list.size());
    if (key == VK_ESCAPE) { pl_close_list(); SetForegroundWindow(hwnd); return; }
    if (key == VK_RETURN || key == VK_SPACE) {
        post_ui([this, ia = alive, row = pl_row, column = pl_col]() { if (*ia && pl_list_open()) pl_press(row, column); });
        return;
    }
    if (key == VK_UP || key == VK_DOWN) {
        const int to = pl_row + (key == VK_UP ? -1 : 1);
        if (to >= 0 && to < rows) pl_row = to;
        if (!pl_has_stop(pl_row, pl_col)) pl_col = 0;
    } else if (key == VK_LEFT || key == VK_RIGHT) {
        for (int c = pl_col + (key == VK_LEFT ? -1 : 1); c >= 0 && c <= 3; c += key == VK_LEFT ? -1 : 1)
            if (pl_has_stop(pl_row, c)) { pl_col = c; break; }
    } else if (key == VK_TAB) {
        const int step = (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1, all = rows * 4;
        for (int i = 1; i <= all; ++i) {
            const int at = ((pl_row * 4 + pl_col + step * i) % all + all) % all;
            if (pl_has_stop(at / 4, at % 4)) { pl_row = at / 4; pl_col = at % 4; break; }
        }
    } else {
        return;
    }
    std::vector<PlPlace> places;
    pl_geometry(places);
    RECT rc{};
    GetClientRect(pl_wnd, &rc);
    if (pl_row >= 0 && pl_row < static_cast<int>(places.size())) {  // the keyboard scrolls the list with it
        const PlPlace& at = places[static_cast<std::size_t>(pl_row)];
        const int top = at.title.top, bottom = std::max(at.title.bottom, pl_col == 3 ? at.corner.bottom : at.title.bottom);
        if (top - pl_scroll < pl_head_h()) pl_scroll_by(top - pl_scroll - pl_head_h());
        else if (bottom - pl_scroll > rc.bottom) pl_scroll_by(bottom - pl_scroll - rc.bottom);
    }
    InvalidateRect(pl_wnd, nullptr, FALSE);
}

static LRESULT CALLBACK pl_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !*self->alive || self->pl_wnd != h) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: self->pl_paint(); return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) self->pl_close_list();  // a click anywhere else closes it
            return 0;
        case WM_KEYDOWN: self->pl_key(wp); return 0;
        case WM_MOUSEWHEEL: self->pl_scroll_by(-GET_WHEEL_DELTA_WPARAM(wp) * self->px(48) / WHEEL_DELTA); return 0;
        case WM_MOUSEMOVE: {
            int row = -1, column = -1;
            self->pl_hit(lp, row, column);
            if (row != self->pl_hot_row || column != self->pl_hot_col) {
                self->pl_hot_row = row;
                self->pl_hot_col = column;
                InvalidateRect(h, nullptr, FALSE);
            }
            if (!self->pl_tracking) { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); self->pl_tracking = true; }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->pl_tracking = false;
            self->pl_hot_row = self->pl_hot_col = -1;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP: {
            int row = -1, column = -1;
            if (self->pl_hit(lp, row, column))
                self->post_ui([self, row, column, ia = self->alive]() { if (*ia && self->pl_list_open()) self->pl_press(row, column); });
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
