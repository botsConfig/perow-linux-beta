// The list of all matches on Windows (by roman a. s. arco): a panel under the page with its own search field, the ticks,
// and one line per match. The search scripts and the words are in find_list.hpp; they run in a world of their own. (The
// page engine's own find bar cannot be read or extended, so the panel has the field.) Members of BrowserApp::Impl.
#pragma once

static constexpr const char* kFlWorld = "pw-find-list";
enum { kFlCase = 1, kFlWords, kFlAccents, kFlPattern, kFlRenew, kFlCopy, kFlClose };
struct FlLine { int row; int top, height; std::wstring heading; };  // row < 0: a heading

HWND fl_wnd = nullptr, fl_edit = nullptr;
WNDPROC fl_edit_proc_old = nullptr;
bool fl_open = false;
find_list::Options fl_options;
find_list::Result fl_result;
std::vector<FlLine> fl_lines;
std::string fl_title;  // in English; shown through ui_i18n
int fl_current = -1, fl_scroll = 0, fl_hot = 0, fl_hot_row = -1, fl_tab = 0;
unsigned fl_seq = 0;  // number of the search: an answer to an older one is dropped
UINT_PTR fl_timer = 0;
bool fl_pending = false, fl_step_wanted = false, fl_step_back = false, fl_tracking = false;
KitTips fl_tips;
HBRUSH fl_edit_brush = nullptr;

int fl_row_h() const { return px(26); }
int fl_bar_h() const { return px(34); }  // the search row and the row with the ticks
int fl_list_h() const { return fl_lines.empty() ? 0 : fl_lines.back().top + fl_lines.back().height + px(4); }
// The whole panel is at most 40 percent of the window high.
int fl_height() const {
    if (!fl_open) return 0;
    RECT rc{};
    GetClientRect(hwnd, &rc);
    return std::min<int>(2 * fl_bar_h() + fl_list_h(), std::max<int>(2 * fl_bar_h() + px(60), rc.bottom * 2 / 5));
}

// ---- where the parts stand ----
struct FlPart { int id; RECT r; std::wstring label; bool tick; const char* tip; };
std::vector<FlPart> fl_parts(int width, RECT* field, RECT* title) const {
    std::vector<FlPart> out;
    const int pad = px(8), h = px(26), top1 = (fl_bar_h() - h) / 2, top2 = fl_bar_h() + top1;
    const int field_w = std::max(px(120), std::min(px(360), width - px(90)));
    if (field) *field = RECT{pad, top1, pad + field_w, top1 + h};
    out.push_back({kFlCase, RECT{pad + field_w + px(6), top1, pad + field_w + px(40), top1 + h}, L"Aa", false, "Match case"});
    int x = width - pad;
    auto from_right = [&](int id, const char* label, const char* tip, bool tick) {
        const std::wstring text = to_wide(ui_i18n::say(label));
        const int w = kit_text_width(hwnd, menu_font, text) + (tick ? px(30) : px(20));
        out.push_back({id, RECT{x - w, top2, x, top2 + h}, text, tick, tip});
        x -= w + px(6);
    };
    from_right(kFlClose, "X", "Close the list", false);
    from_right(kFlCopy, "Copy all", "Copy the matches, one per line", false);
    from_right(kFlRenew, "Renew", "Search the page again", false);
    from_right(kFlPattern, "Pattern", "Search for a regular expression, as in JavaScript", true);
    from_right(kFlAccents, "Ignore accents", "Letters match with and without accents", true);
    from_right(kFlWords, "Whole words", "Whole words only. Chinese and Japanese text is not split into words: "
                                        "there this finds the same as without the tick.", true);
    if (title) *title = RECT{pad + px(4), top2, std::max<LONG>(pad + px(4), x), top2 + h};
    return out;
}

void fl_place_parts() {
    if (!fl_wnd) return;
    RECT rc{}, field{};
    GetClientRect(fl_wnd, &rc);
    const std::vector<FlPart> parts = fl_parts(rc.right, &field, nullptr);
    const int eh = std::min<int>(text_h + px(4), field.bottom - field.top - 2);
    MoveWindow(fl_edit, field.left + px(8), field.top + (field.bottom - field.top - eh) / 2, field.right - field.left - px(16), eh, TRUE);
    std::vector<std::pair<RECT, std::wstring>> tips;
    for (const FlPart& p : parts) tips.push_back({p.r, to_wide(ui_i18n::say(p.tip))});
    fl_tips.set(fl_wnd, tips);
}

// Called by layout() with the page area: the panel takes its lower part.
void fl_layout(int left, int bottom, int width) {
    if (!fl_wnd) return;
    const int h = is_fullscreen ? 0 : fl_height();
    if (!h) { ShowWindow(fl_wnd, SW_HIDE); return; }
    SetWindowPos(fl_wnd, HWND_TOP, left, bottom - h, width, h, SWP_SHOWWINDOW);
    SendMessageW(fl_edit, WM_SETFONT, reinterpret_cast<WPARAM>(menu_font), TRUE);
    fl_place_parts();
    InvalidateRect(fl_wnd, nullptr, FALSE);
}

// ---- the lines ----
void fl_clear_lines() {
    fl_result = find_list::Result();
    fl_lines.clear();
    fl_current = fl_hot_row = -1;
    fl_scroll = 0;
}

void fl_fill(find_list::Result result) {
    const int before = fl_height();
    fl_clear_lines();
    fl_result = std::move(result);
    fl_title = find_list::title(fl_result);
    std::string heading;
    int y = 0;
    for (size_t i = 0; i < fl_result.rows.size(); ++i) {
        const find_list::Row& row = fl_result.rows[i];
        if (row.heading != heading) {
            heading = row.heading;
            fl_lines.push_back({-1, y, px(22), to_wide(heading)});
            y += px(22);
        }
        fl_lines.push_back({static_cast<int>(i), y, fl_row_h(), L""});
        y += fl_row_h();
    }
    if (fl_height() != before) layout();
    InvalidateRect(fl_wnd, nullptr, FALSE);
}

void fl_show_row(int row) {
    RECT rc{};
    GetClientRect(fl_wnd, &rc);
    const int view = rc.bottom - 2 * fl_bar_h();
    for (const FlLine& l : fl_lines) {
        if (l.row != row) continue;
        if (l.top < fl_scroll) fl_scroll = l.top;
        else if (l.top + l.height > fl_scroll + view) fl_scroll = l.top + l.height - view;
    }
}
void fl_clamp_scroll() {
    RECT rc{};
    GetClientRect(fl_wnd, &rc);
    fl_scroll = std::clamp(fl_scroll, 0, std::max<int>(0, fl_list_h() - (rc.bottom - 2 * fl_bar_h())));
}
void fl_set_current(int row) {
    fl_current = row >= 0 && row < static_cast<int>(fl_result.rows.size()) ? row : -1;
    if (fl_current >= 0) fl_show_row(fl_current);
    InvalidateRect(fl_wnd, nullptr, FALSE);
}

// ---- searching ----
std::string fl_text() const {
    wchar_t buf[512] = {};
    GetWindowTextW(fl_edit, buf, 511);
    return to_utf8(buf);
}
// The page the panel searches: the tab it was opened or last searched on, while that one is shown.
WinTab* fl_page() { return cur && cur->id == fl_tab && cur->webview ? cur : nullptr; }

void fl_search() {
    kit_cancel(fl_timer);
    if (!fl_open) return;
    const unsigned seq = ++fl_seq;
    fl_pending = false;
    fl_tab = cur ? cur->id : 0;
    const std::string text = fl_text();
    find_list::Result none;
    if (cur && cur->goudp_view) none.error = "goudp:// pages cannot be searched.";
    else if (!cur || !cur->webview) none.error = find_list::kUnsearchable;
    else if (text.empty()) none.error = "Type the words to search for.";
    else if (fl_options.pattern) none.error = find_list::refuse(text);
    if (!none.error.empty()) {
        fl_step_wanted = false;
        fl_fill(std::move(none));
        return;
    }
    fl_pending = true;
    std::shared_ptr<bool> ia = alive;
    pt_worlds.run(cur->webview.Get(), kFlWorld, find_list::search_script(text, fl_options), [this, ia, seq](bool has, std::string json) {
        if (!*ia || seq != fl_seq || !fl_open || !fl_page()) return;
        fl_pending = false;
        find_list::Result result;
        if (has) result = find_list::parse(json);
        else result.error = find_list::kUnsearchable;
        fl_fill(std::move(result));
        if (std::exchange(fl_step_wanted, false)) fl_walk(fl_step_back);
    });
}

// The list renews itself 200 ms after typing stops.
void fl_schedule() {
    kit_cancel(fl_timer);
    ++fl_seq;
    fl_pending = false;
    fl_timer = kit_later(200, [this, ia = alive]() {
        if (!*ia) return;
        fl_timer = 0;
        fl_search();
    });
}

// Jumps to the match of line i. When the page changed since the search, the list is renewed once.
void fl_choose(int i, bool again = false) {
    fl_set_current(i);
    WinTab* t = fl_page();
    if (fl_current < 0 || !t || t->goudp_view) return;
    const unsigned seq = fl_seq;
    std::string js = find_list::go_script(fl_result.rows[static_cast<size_t>(fl_current)].index);
    if (again) js = find_list::search_script(fl_text(), fl_options) + ";\n" + js;
    std::shared_ptr<bool> ia = alive;
    pt_worlds.run(t->webview.Get(), kFlWorld, js, [this, ia, seq, again, line = fl_current](bool has, std::string answer) {
        if (!*ia || !has || seq != fl_seq || !fl_open || !fl_page()) return;
        if (answer == "lost" && !again) fl_choose(line, true);
        else if (answer == "gone") fl_search();
    });
}

void fl_walk(bool back) {
    if (fl_timer || fl_pending) {  // the lines are older than the text: step when the new ones are there
        fl_step_wanted = true;
        fl_step_back = back;
        if (fl_timer) fl_search();
        return;
    }
    const int next = find_list::step(fl_current, static_cast<int>(fl_result.rows.size()), back);
    if (next >= 0) fl_choose(next);
}

// ---- open and close ----
void fl_create() {
    if (fl_wnd) return;
    kit_register(L"PerowFindList", fl_proc);
    fl_wnd = CreateWindowExW(0, L"PerowFindList", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10, 10, hwnd, nullptr,
                             GetModuleHandleW(nullptr), this);
    fl_edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, fl_wnd, nullptr,
                              GetModuleHandleW(nullptr), nullptr);
    SendMessageW(fl_edit, EM_LIMITTEXT, 256, 0);
    SetWindowLongPtrW(fl_edit, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    fl_edit_proc_old = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(fl_edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(fl_edit_proc)));
}

void fl_focus_field() {
    SetFocus(fl_edit);
    SendMessageW(fl_edit, EM_SETSEL, 0, -1);
}

void fl_show() {
    fl_create();
    if (!fl_wnd) return;
    if (fl_open) { fl_focus_field(); fl_search(); return; }
    fl_open = true;
    fl_tab = cur ? cur->id : 0;
    fl_clear_lines();
    layout();
    fl_focus_field();
    fl_search();
    // The words selected on the page become the search text, as in the find bar.
    if (!pt_scriptable(cur)) return;
    std::shared_ptr<bool> ia = alive;
    const int tab = cur->id;
    const std::wstring had = to_wide(fl_text());
    pt_worlds.run(cur->webview.Get(), kFlWorld, "String(window.getSelection()).slice(0,1000)", [this, ia, tab, had](bool has, std::string text) {
        if (!*ia || !has || !fl_open || !cur || cur->id != tab || to_wide(fl_text()) != had) return;
        const std::string seed = find_seed::seed_from_selection(text);
        if (seed.empty()) return;
        SetWindowTextW(fl_edit, to_wide(seed).c_str());
        fl_focus_field();
        fl_search();
    });
}

void fl_close(bool focus_page) {
    if (!fl_open) return;
    fl_open = false;
    kit_cancel(fl_timer);
    ++fl_seq;
    fl_pending = fl_step_wanted = false;
    fl_clear_lines();
    fl_tips.close();
    layout();
    if (focus_page && cur && cur->controller) cur->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

bool fl_has_focus() const { return fl_open && (GetFocus() == fl_edit || GetFocus() == fl_wnd); }
// Another tab is shown, or the list's page loaded something else.
void fl_tab_changed() { if (fl_open && (!cur || cur->id != fl_tab)) fl_close(false); }

void fl_press(int id) {
    switch (id) {
        case kFlCase:
            fl_options.match_case = !fl_options.match_case;
            fl_options.ignore_accents = !fl_options.match_case;  // match case tells accents apart
            fl_search();
            break;
        case kFlWords: fl_options.whole_words = !fl_options.whole_words; fl_search(); break;
        case kFlAccents: fl_options.ignore_accents = !fl_options.ignore_accents; fl_search(); break;
        case kFlPattern: fl_options.pattern = !fl_options.pattern; fl_search(); break;
        case kFlRenew: fl_search(); break;
        case kFlCopy: {
            const std::string text = find_list::copy_text(fl_result);
            if (!text.empty()) copy_text_win32(hwnd, text);
            break;
        }
        case kFlClose: fl_close(true); return;
    }
    InvalidateRect(fl_wnd, nullptr, FALSE);
}

bool fl_ticked(int id) const {
    return id == kFlCase ? fl_options.match_case : id == kFlWords ? fl_options.whole_words
           : id == kFlAccents ? fl_options.ignore_accents : id == kFlPattern && fl_options.pattern;
}

// ---- painting ----
void fl_paint() {
    KitPaint p(fl_wnd);
    const HDC dc = p.dc;
    const RECT rc = p.rc;
    fill_rc(dc, rc, col.bar);
    fill_rc(dc, RECT{0, 0, rc.right, 1}, col.border);
    RECT field{}, title{};
    const std::vector<FlPart> parts = fl_parts(rc.right, &field, &title);
    round_box(dc, field, ctl_radius(field.bottom - field.top), col.bg, col.border, 1, col.bar);
    for (const FlPart& b : parts) {
        const bool on = fl_ticked(b.id), hot = fl_hot == b.id;
        const COLORREF fill = b.id == kFlCase && on ? col.accent : hot ? col.card : col.bar;
        const COLORREF ink = b.id == kFlCase && on ? col.accent_fg : col.fg;
        round_box(dc, b.r, ctl_radius(b.r.bottom - b.r.top), fill, b.tick ? fill : col.border, 1, col.bar);
        RECT text = b.r;
        if (b.tick) {
            const int side = px(14), top = b.r.top + (b.r.bottom - b.r.top - side) / 2;
            const RECT box{b.r.left + px(6), top, b.r.left + px(6) + side, top + side};
            round_box(dc, box, px(3), on ? col.accent : col.bg, on ? col.accent : col.muted, 1, fill);
            if (on) draw_text_rc(dc, std::wstring(L"\\x2713"), box, col.accent_fg, menu_key_font, DT_CENTER | DT_VCENTER);
            text.left = box.right + px(5);
        }
        draw_text_rc(dc, b.label, text, ink, menu_font, (b.tick ? DT_LEFT : DT_CENTER) | DT_VCENTER);
    }
    draw_text_rc(dc, to_wide(ui_i18n::say(fl_title)), title, col.fg, menu_font, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

    const int top = 2 * fl_bar_h();
    const int saved = SaveDC(dc);
    IntersectClipRect(dc, 0, top, rc.right, rc.bottom);
    for (const FlLine& l : fl_lines) {
        const RECT r{px(8), top + l.top - fl_scroll, rc.right - px(12), top + l.top - fl_scroll + l.height};
        if (r.bottom <= top || r.top >= rc.bottom) continue;
        if (l.row < 0) {
            draw_text_rc(dc, l.heading, RECT{r.left + px(10), r.top + px(4), r.right, r.bottom}, col.muted, menu_head_font,
                         DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            continue;
        }
        const bool current = l.row == fl_current;
        const COLORREF fill = current ? col.accent : l.row == fl_hot_row ? col.card : col.bar;
        if (fill != col.bar) round_box(dc, r, ctl_radius(l.height), fill, fill, 1, col.bar);
        const COLORREF ink = current ? col.accent_fg : col.fg;
        const find_list::Row& row = fl_result.rows[static_cast<size_t>(l.row)];
        int x = r.left + px(10);
        auto part = [&](const std::string& text, HFONT font) {
            if (x >= r.right || text.empty()) return;
            const std::wstring w = to_wide(text);
            draw_text_rc(dc, w, RECT{x, r.top, r.right - px(4), r.bottom}, ink, font, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            HGDIOBJ old = SelectObject(dc, font);
            SIZE size{};
            GetTextExtentPoint32W(dc, w.c_str(), static_cast<int>(w.size()), &size);
            SelectObject(dc, old);
            x += size.cx;
        };
        part(row.before, menu_font);
        part(row.match, tab_font_active);
        part(row.after, menu_font);
    }
    RestoreDC(dc, saved);
    const int view = rc.bottom - top, all = fl_list_h();
    if (all > view && view > 0) {  // where in the list this is
        const int h = std::max(px(20), view * view / all);
        const int y = top + (view - h) * fl_scroll / std::max(1, all - view);
        fill_rc(dc, RECT{rc.right - px(6), y, rc.right - px(3), y + h}, col.border);
    }
}

int fl_row_at(int y) const {
    const int at = y - 2 * fl_bar_h() + fl_scroll;
    if (y < 2 * fl_bar_h()) return -1;
    for (const FlLine& l : fl_lines)
        if (at >= l.top && at < l.top + l.height) return l.row;
    return -1;
}
int fl_part_at(int x, int y) const {
    RECT rc{};
    GetClientRect(fl_wnd, &rc);
    for (const FlPart& b : fl_parts(rc.right, nullptr, nullptr))
        if (PtInRect(&b.r, POINT{x, y})) return b.id;
    return 0;
}

static LRESULT CALLBACK fl_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !*self->alive || !self->fl_wnd) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: self->fl_paint(); return 0;
        case WM_COMMAND:
            if (HIWORD(wp) == EN_CHANGE && reinterpret_cast<HWND>(lp) == self->fl_edit && self->fl_open) {
                self->fl_step_wanted = false;
                self->fl_schedule();
            }
            return 0;
        case WM_CTLCOLOREDIT: {
            const HDC dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, self->col.fg);
            SetBkColor(dc, self->col.bg);
            if (self->fl_edit_brush) DeleteObject(self->fl_edit_brush);
            self->fl_edit_brush = CreateSolidBrush(self->col.bg);
            return reinterpret_cast<LRESULT>(self->fl_edit_brush);
        }
        case WM_LBUTTONDOWN: {
            const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            if (const int id = self->fl_part_at(x, y)) self->fl_press(id);
            else if (const int row = self->fl_row_at(y); row >= 0) { SetFocus(h); self->fl_choose(row); }
            return 0;
        }
        case WM_MOUSEMOVE: {
            const int part = self->fl_part_at(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)), row = self->fl_row_at(GET_Y_LPARAM(lp));
            if (part != self->fl_hot || row != self->fl_hot_row) {
                self->fl_hot = part;
                self->fl_hot_row = row;
                InvalidateRect(h, nullptr, FALSE);
            }
            if (!self->fl_tracking) { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); self->fl_tracking = true; }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->fl_tracking = false;
            self->fl_hot = 0;
            self->fl_hot_row = -1;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_MOUSEWHEEL:
            self->fl_scroll -= GET_WHEEL_DELTA_WPARAM(wp) * self->fl_row_h() * 3 / WHEEL_DELTA;
            self->fl_clamp_scroll();
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_KEYDOWN: {
            const int total = static_cast<int>(self->fl_result.rows.size());
            if (wp == VK_ESCAPE) self->fl_close(true);
            else if (wp == VK_RETURN || wp == VK_SPACE) self->fl_choose(self->fl_current);
            else if (wp == VK_UP && self->fl_current <= 0) self->fl_focus_field();
            else if (wp == VK_UP) self->fl_set_current(self->fl_current - 1);
            else if (wp == VK_DOWN && self->fl_current + 1 < total) self->fl_set_current(self->fl_current + 1);
            return 0;
        }
        case WM_SETFOCUS:
        case WM_KILLFOCUS: InvalidateRect(h, nullptr, FALSE); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static LRESULT CALLBACK fl_edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !self->fl_edit_proc_old) return DefWindowProcW(h, msg, wp, lp);
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { self->fl_walk((GetKeyState(VK_SHIFT) & 0x8000) != 0); return 0; }
        if (wp == VK_ESCAPE) { self->fl_close(true); return 0; }
        if (wp == VK_DOWN) {
            if (!self->fl_result.rows.empty()) { SetFocus(self->fl_wnd); self->fl_set_current(std::max(0, self->fl_current)); }
            return 0;
        }
    }
    if (msg == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE)) return 0;  // no beep
    return CallWindowProcW(self->fl_edit_proc_old, h, msg, wp, lp);
}
