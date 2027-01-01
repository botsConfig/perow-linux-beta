// The list under the download button (by roman a. s. arco), Windows side. It draws the rows of win_download_rows.hpp
// as gtk_downloads_panel.hpp draws them on Linux. Included inside BrowserApp::Impl, UI thread only.
#pragma once

static constexpr UINT_PTR kDpTimer = 1;
static constexpr ULONGLONG kDpShownFor = 5000;  // opened by itself, and again after the pointer left

enum class DpKind { Act, Ask, Anyway, Back, All, Clear };

struct DpButton {
    RECT rc{};
    DpKind kind = DpKind::Act;
    std::string id, message;
    std::wstring label;
    bool enabled = true;
};

HWND dp_wnd = nullptr;
bool dp_by_itself = false;
ULONGLONG dp_until = 0, dp_closed_at = 0;
std::vector<downloads_panel::Row> dp_rows;
std::vector<DpButton> dp_buttons;  // as drawn; in the order of Tab
std::string dp_asking;             // the row that asks before a file that can run is opened
std::map<std::string, ULONGLONG> dp_held_buttons;  // message -> until: a pressed button waits for its row to change
int dp_focus = -1, dp_hover = -1, dp_scroll = 0, dp_scroll_max = 0;
RECT dp_owner_rect{};
RECT dp_list_area{};  // the part of the list that scrolls, in the popup's own coordinates
std::unique_ptr<KitTips> dp_tips;
std::wstring dp_tips_shown;

bool dp_shown() const { return dp_wnd && IsWindowVisible(dp_wnd); }

// What the browser knows about the running downloads, with what this list can do with them.
DownloadLiveMap dp_live() {
    DownloadLiveMap live = p2_dl_live;
    for (const auto& a : active_downloads) {
        const DownloadItemInfo* d = find_download(a.first);
        if (!d) continue;
        live[a.first].pausable = d->status == "downloading";
        live[a.first].resumable = d->status == "paused";
    }
    return live;
}
std::vector<downloads_panel::Row> dp_current() {
    const DownloadLiveMap live = dp_live();
    return win_download_rows::rows(downloads, &live);
}
static std::string dp_signature(const std::vector<downloads_panel::Row>& rows) {
    std::string out;
    for (const auto& r : rows) {
        out += r.id + '\n' + r.name + '\n' + r.line + '\n' + std::to_string(r.percent) + (r.running ? "r" : "") + (r.warn ? "w" : "") +
               (r.finished_behind ? "f" : "");
        for (const auto& b : r.buttons) out += '\t' + b.message;
        out += '\n';
    }
    return out;
}

// ----- pause, resume, cancel -----
ICoreWebView2DownloadOperation* dp_operation(uint64_t id) {
    for (auto& a : active_downloads)
        if (a.first == id) return a.second.Get();
    return nullptr;
}
void dp_pause(bool pause, uint64_t id) {
    DownloadItemInfo* d = find_download(id);
    ICoreWebView2DownloadOperation* op = dp_operation(id);
    if (!d || !op) return;
    p2_dl_sample.erase(id);  // the speed starts again
    p2_dl_live[id].speed = 0;
    if (pause && d->status == "downloading") {
        d->status = "paused";  // before the call: the state change that follows reads it
        if (FAILED(op->Pause())) d->status = "downloading";
    } else if (!pause && d->status == "paused") {
        d->status = "downloading";
        if (FAILED(op->Resume())) d->status = "paused";
    }
    p2_downloads_push();
}
// True when the state change only says that the download was paused; it keeps its place in the list then.
bool dp_held(ICoreWebView2DownloadOperation* o, DownloadItemInfo& d, COREWEBVIEW2_DOWNLOAD_STATE state) {
    if (d.status != "paused") return false;
    COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON why = COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_NONE;
    if (state == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED && SUCCEEDED(o->get_InterruptReason(&why)) &&
        why == COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_USER_PAUSED)
        return true;
    d.status = "downloading";  // it ended while it was paused: the ordinary end applies
    return false;
}
void dp_cancel(const std::string& id) {
    uint64_t held = 0;
    for (const auto& d : downloads)
        if (std::to_string(d.id) == id && d.status == "paused") held = d.id;
    cancel_download(id);
    // A paused download may say nothing more after a cancel, so it is closed here.
    if (!held || !dp_operation(held)) return;
    active_downloads.erase(std::remove_if(active_downloads.begin(), active_downloads.end(),
                                          [held](const auto& a) { return a.first == held; }), active_downloads.end());
    if (const DownloadItemInfo* d = find_download(held)) p2_download_finished(DownloadItemInfo(*d), false, true);
}
void dp_act(const std::string& message) {
    const size_t colon = message.find(':');
    if (colon == std::string::npos) return;
    const std::string verb = message.substr(0, colon + 1), id = message.substr(colon + 1);
    if (verb == "download-pause:" || verb == "download-resume:") {
        dp_pause(verb == "download-pause:", static_cast<uint64_t>(std::strtoull(id.c_str(), nullptr, 10)));
    } else if (verb == "dl_cancel:") {
        dp_cancel(id);
    } else if (verb == "download-retry:") {
        p3_download_retry(id);
    } else if (verb == "download-open:") {
        p3_download_row("open", id);
    } else if (verb == "download-show:") {
        p3_download_row("show", id);
    } else if (message == downloads_panel::kClearMessage) {
        port::drop_finished_downloads(downloads);
        downloads_changed();
    }
}

// ----- open and close -----
void dp_create() {
    if (dp_wnd || !hwnd) return;
    kit_register(L"PerowDownloads", dp_proc);
    dp_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"PerowDownloads", L"", WS_POPUP, 0, 0, 10, 10, hwnd, nullptr,
                             GetModuleHandleW(nullptr), this);
    dp_tips = std::make_unique<KitTips>();
}
void dp_close() {
    if (!dp_shown()) return;
    KillTimer(dp_wnd, kDpTimer);
    const bool had_focus = GetForegroundWindow() == dp_wnd;
    ShowWindow(dp_wnd, SW_HIDE);
    if (dp_tips) dp_tips->close();
    dp_tips_shown.clear();
    dp_closed_at = GetTickCount64();
    if (had_focus) SetForegroundWindow(hwnd);
    if (HWND button = GetDlgItem(hwnd, kIdDl)) InvalidateRect(button, nullptr, TRUE);
}
void dp_open(bool by_itself) {
    dp_create();
    if (!dp_wnd) return;
    hide_menu();
    hide_suggestions();
    dp_by_itself = by_itself;
    dp_until = GetTickCount64() + kDpShownFor;
    dp_asking.clear();
    dp_held_buttons.clear();
    dp_hover = -1;
    dp_scroll = 0;
    dp_rows = dp_current();
    GetWindowRect(hwnd, &dp_owner_rect);
    dp_place();
    ShowWindow(dp_wnd, by_itself ? SW_SHOWNOACTIVATE : SW_SHOW);
    SetTimer(dp_wnd, kDpTimer, 100, nullptr);
    dp_focus = by_itself || dp_buttons.empty() ? -1 : 0;
    if (!by_itself) {
        SetForegroundWindow(dp_wnd);
        SetFocus(dp_wnd);
    }
    GetAsyncKeyState(VK_ESCAPE);  // forgets an older press
    InvalidateRect(dp_wnd, nullptr, FALSE);
    if (HWND button = GetDlgItem(hwnd, kIdDl)) InvalidateRect(button, nullptr, TRUE);
}
// A press of the download button: opens the list with the keyboard in it, or closes it.
void dp_toggle() {
    if (dp_shown()) { dp_close(); return; }
    if (GetTickCount64() - dp_closed_at < 250) return;  // this very press closed it
    dp_open(false);
}
// A download started: the list shows it for five seconds without taking the keyboard.
void dp_started() {
    if (!hwnd) return;
    if (dp_shown()) {
        if (dp_by_itself) dp_until = GetTickCount64() + kDpShownFor;
        dp_refresh();
        return;
    }
    downloads_panel::When when;
    when.setting = config.downloads_popup;
    when.full_screen = is_fullscreen;
    for (const WinTab* t : {static_cast<const WinTab*>(cur), static_cast<const WinTab*>(split)})
        if (t && t->url.rfind("perow://downloads", 0) == 0) when.page_in_front = true;
    for (HWND other : {menu_wnd, ai_panel_wnd, palette_wnd})
        if (other && IsWindowVisible(other)) when.other_popover = true;
    if (IsIconic(hwnd) || !downloads_panel::may_open_itself(when)) return;
    dp_open(true);
}
// The rows as they are now; the window follows them.
void dp_refresh() {
    if (!dp_shown()) return;
    std::vector<downloads_panel::Row> now = dp_current();
    if (dp_signature(now) == dp_signature(dp_rows)) return;
    dp_rows = std::move(now);
    dp_relayout();
}
void dp_relayout() {
    const std::string focused = dp_focus >= 0 && dp_focus < static_cast<int>(dp_buttons.size())
                                    ? dp_buttons[static_cast<size_t>(dp_focus)].id + " " + dp_buttons[static_cast<size_t>(dp_focus)].message
                                    : std::string();
    const int before = dp_focus;
    dp_place();
    if (before >= 0) {
        dp_focus = std::min(before, static_cast<int>(dp_buttons.size()) - 1);
        for (size_t i = 0; i < dp_buttons.size(); ++i)
            if (dp_buttons[i].id + " " + dp_buttons[i].message == focused) dp_focus = static_cast<int>(i);
    }
    InvalidateRect(dp_wnd, nullptr, FALSE);
}
void dp_tick() {
    if (!dp_shown()) return;
    RECT owner{};
    GetWindowRect(hwnd, &owner);
    if (IsIconic(hwnd) || is_fullscreen || !EqualRect(&owner, &dp_owner_rect)) { dp_close(); return; }
    if (dp_by_itself) {
        const ULONGLONG now = GetTickCount64();
        POINT at{};
        GetCursorPos(&at);
        RECT mine{}, button{};
        GetWindowRect(dp_wnd, &mine);
        GetWindowRect(GetDlgItem(hwnd, kIdDl), &button);
        const bool over = PtInRect(&mine, at) != 0;
        if (over) dp_until = now + kDpShownFor;
        // A press elsewhere in the browser, or Escape, closes it; the download button closes it by its own press.
        bool pressed = false;
        for (int key : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) pressed = pressed || (GetAsyncKeyState(key) & 0x8000) != 0;
        const HWND front = GetForegroundWindow();
        if ((pressed && !over && !PtInRect(&button, at)) || ((GetAsyncKeyState(VK_ESCAPE) & 0x8001) && front == hwnd) || now >= dp_until) {
            dp_close();
            return;
        }
    }
    dp_refresh();
}

// ----- layout: one function measures and, with a device context, draws -----
int dp_width() const { return px(376); }

std::wstring dp_say(const std::string& text) const { return to_wide(ui_i18n::say(text)); }

int dp_text_height(HDC dc, const std::wstring& text, int width, HFONT font) const {
    HGDIOBJ old = SelectObject(dc, font);
    RECT r{0, 0, width, 0};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    return r.bottom;
}
int dp_button_width(HDC dc, const std::wstring& label) const {
    HGDIOBJ old = SelectObject(dc, menu_font);
    SIZE size{};
    GetTextExtentPoint32W(dc, label.c_str(), static_cast<int>(label.size()), &size);
    SelectObject(dc, old);
    return size.cx + px(24);
}
void dp_draw_button(HDC dc, const DpButton& b, int index, COLORREF back) {
    const bool hov = b.enabled && index == dp_hover, focus = index == dp_focus;
    const int radius = ctl_radius(b.rc.bottom - b.rc.top);
    round_box(dc, b.rc, radius, hov ? col.card : back, focus ? col.accent : col.border, 1, back);
    draw_text_rc(dc, b.label, b.rc, !b.enabled ? col.muted : b.kind == DpKind::Anyway ? col.danger : col.fg, menu_font,
                 DT_CENTER | DT_VCENTER);
}
void dp_draw_foot(HDC dc, const DpButton& b, int index, const char* icon) {
    const bool hov = b.enabled && index == dp_hover, focus = index == dp_focus;
    const int radius = std::min(corners::native_radius(config.corner_style, b.rc.bottom - b.rc.top, corner_px()), px(8));
    const COLORREF back = hov ? col.card : col.panel;
    round_box(dc, b.rc, radius, back, focus ? col.accent : back, 1, col.panel);
    const COLORREF ink = b.enabled ? col.fg : col.muted;
    draw_line_icon(dc, icon, RECT{b.rc.left + px(10), b.rc.top, b.rc.left + px(28), b.rc.bottom}, px(18), ink);
    draw_text_rc(dc, b.label, RECT{b.rc.left + px(38), b.rc.top, b.rc.right - px(8), b.rc.bottom}, ink, menu_font,
                 DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
}

// Fills dp_buttons and draws when `paint` is set. `room` is the height the scrolling list may take; the answer is the
// height of the whole popup.
int dp_layout(HDC dc, bool paint, int room, std::vector<std::pair<RECT, std::wstring>>* tips) {
    const int w = dp_width(), pad = px(8);
    const ULONGLONG now = GetTickCount64();
    dp_buttons.clear();
    int y = pad;
    if (paint) {
        RECT all{};
        GetClientRect(dp_wnd, &all);
        round_box(dc, all, menu_radius(px(36)), col.panel, col.border, 1, col.panel);
        draw_text_rc(dc, dp_say("Downloads"), RECT{pad + px(12), y + px(4), w - pad, y + px(28)}, col.muted, menu_head_font,
                     DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    y += px(28);
    const int list_top = y;
    const int text_left = pad + px(38), text_right = w - pad - px(10);
    // The list is measured first, then drawn inside a clip so that it can scroll.
    int row_y = list_top - dp_scroll;
    const int saved = paint ? SaveDC(dc) : 0;
    if (paint) IntersectClipRect(dc, 0, list_top, w, list_top + room);
    for (const downloads_panel::Row& r : dp_rows) {
        const bool asking = dp_asking == r.id && r.warn;
        const std::wstring name = to_wide(r.name);
        const std::wstring line = asking ? dp_say(kRunnableWarning) : to_wide(r.line);
        row_y += px(8);
        if (paint) {
            draw_line_icon(dc, "file-text", RECT{pad + px(10), row_y, pad + px(28), row_y + px(18)}, px(18), col.fg);
            draw_text_rc(dc, name, RECT{text_left, row_y, text_right, row_y + px(20)}, col.fg, menu_font,
                         DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
        }
        if (tips) tips->push_back({RECT{text_left, row_y, text_right, row_y + px(20)}, name});
        row_y += px(20);
        if (!line.empty()) {
            row_y += px(4);
            const int h = asking ? dp_text_height(dc, line, text_right - text_left, menu_key_font) : px(18);
            RECT at{text_left, row_y, text_right, row_y + h};
            if (paint && asking) {
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, col.fg);
                HGDIOBJ old = SelectObject(dc, menu_key_font);
                DrawTextW(dc, line.c_str(), static_cast<int>(line.size()), &at, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
                SelectObject(dc, old);
            } else if (paint) {
                draw_text_rc(dc, line, at, col.muted, menu_key_font, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            }
            if (tips && !asking) tips->push_back({at, line});
            row_y += h;
        }
        if (r.running || r.percent >= 0) {
            row_y += px(4);
            if (paint) {
                const RECT trough{text_left, row_y, text_right, row_y + px(4)};
                round_box(dc, trough, px(2), col.bg, col.bg, 1, col.panel);
                const int done = (trough.right - trough.left) * std::clamp(r.percent, 0, 100) / 100;
                if (done > 0) {
                    const COLORREF ink = r.running ? col.accent : col.muted;
                    round_box(dc, RECT{trough.left, trough.top, trough.left + std::max(done, px(4)), trough.bottom}, px(2), ink, ink, 1,
                              col.bg);
                }
            }
            row_y += px(4);
        }
        std::vector<DpButton> want;
        const auto add = [&](DpKind kind, const std::string& message, const std::string& label) {
            DpButton b;
            b.kind = kind;
            b.id = r.id;
            b.message = message;
            b.label = dp_say(label);
            const auto held = dp_held_buttons.find(message);
            b.enabled = kind != DpKind::Act || (!message.empty() && (held == dp_held_buttons.end() || held->second <= now));
            want.push_back(b);
        };
        if (asking) {
            add(DpKind::Anyway, "download-open:" + r.id, "Open anyway");
            add(DpKind::Back, std::string(), "Cancel");
        } else {
            for (const auto& b : r.buttons)
                add(r.warn && b.message.rfind("download-open:", 0) == 0 ? DpKind::Ask : DpKind::Act, b.message, b.label);
        }
        if (!want.empty()) {
            row_y += px(4);
            int x = text_left;
            for (DpButton& b : want) {
                const int bw = dp_button_width(dc, b.label);
                if (x > text_left && x + bw > text_right) {  // a long translation: the next line
                    x = text_left;
                    row_y += px(32);
                }
                b.rc = RECT{x, row_y, std::min(x + bw, text_right), row_y + px(28)};
                x += bw + px(8);
                if (paint) dp_draw_button(dc, b, static_cast<int>(dp_buttons.size()), col.panel);
                dp_buttons.push_back(b);
            }
            row_y += px(28);
        }
        row_y += px(8);
    }
    if (dp_rows.empty()) {
        row_y += px(8);
        if (paint)
            draw_text_rc(dc, dp_say("No downloads in this list."), RECT{pad + px(10), row_y, w - pad - px(10), row_y + px(20)},
                         col.muted, menu_key_font, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        row_y += px(28);
    }
    if (paint) RestoreDC(dc, saved);
    const int list_height = row_y + dp_scroll - list_top;
    const int shown = std::min(list_height, room);
    dp_scroll_max = list_height - shown;
    dp_list_area = RECT{0, list_top, w, list_top + shown};
    y = list_top + shown + px(4);
    if (paint) fill_rc(dc, RECT{pad + px(8), y, w - pad - px(8), y + 1}, col.border);
    y += px(5);
    const auto foot = [&](DpKind kind, const char* label, const char* icon, bool enabled) {
        DpButton b;
        b.kind = kind;
        b.label = dp_say(label);
        b.enabled = enabled;
        b.rc = RECT{pad, y, w - pad, y + px(34)};
        if (paint) dp_draw_foot(dc, b, static_cast<int>(dp_buttons.size()), icon);
        dp_buttons.push_back(b);
        y += px(34);
    };
    foot(DpKind::All, "All downloads", "download", true);
    if (!dp_rows.empty()) foot(DpKind::Clear, "Clear finished", "trash", downloads_panel::can_clear(dp_rows));
    return y + pad;
}

// Under the download button, inside the browser window; the list scrolls from 400 on, or earlier in a low window.
void dp_place() {
    if (!dp_wnd) return;
    HWND anchor = GetDlgItem(hwnd, kIdDl);
    if (!anchor || !IsWindowVisible(anchor)) anchor = GetDlgItem(hwnd, kIdMenu);
    RECT button{}, window{};
    GetWindowRect(anchor, &button);
    GetClientRect(hwnd, &window);
    MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&window), 2);
    const int y = button.bottom + px(4);
    HDC dc = GetDC(dp_wnd);
    if (!dc) return;
    std::vector<std::pair<RECT, std::wstring>> tips;
    const int full = dp_layout(dc, false, 100000, nullptr);
    const int list = dp_list_area.bottom - dp_list_area.top;
    const int room = std::max(px(80), std::min<int>(px(400), window.bottom - y - (full - list) - px(16)));
    const int h = dp_layout(dc, false, room, &tips);
    ReleaseDC(dp_wnd, dc);
    dp_scroll = std::clamp(dp_scroll, 0, std::max(0, dp_scroll_max));
    const int w = dp_width();
    const int centred = (button.left + button.right) / 2 - w / 2;
    const int x = std::max<int>(window.left + px(4), std::min<int>(centred, window.right - w - px(4)));
    SetWindowPos(dp_wnd, HWND_TOP, x, y, w, h, SWP_NOACTIVATE);
    const int radius = menu_radius(px(36));
    SetWindowRgn(dp_wnd, radius > 0 ? CreateRoundRectRgn(0, 0, w + 1, h + 1, 2 * radius, 2 * radius) : nullptr, TRUE);
    // The whole name and line of a row on the pointer, as on Linux.
    std::wstring shown;
    for (const auto& t : tips) shown += t.second + L'\n' + std::to_wstring(t.first.top) + L'\n';
    if (shown != dp_tips_shown && dp_tips) {
        dp_tips->set(dp_wnd, tips);
        dp_tips_shown = shown;
    }
}

void dp_paint() {
    KitPaint paint(dp_wnd);
    fill_rc(paint.dc, paint.rc, col.panel);
    dp_layout(paint.dc, true, dp_list_area.bottom - dp_list_area.top, nullptr);
}

// ----- pointer and keyboard -----
int dp_hit(POINT at) const {
    for (size_t i = 0; i < dp_buttons.size(); ++i) {
        const DpButton& b = dp_buttons[i];
        const bool foot = b.kind == DpKind::All || b.kind == DpKind::Clear;
        if (PtInRect(&b.rc, at) && (foot || PtInRect(&dp_list_area, at))) return static_cast<int>(i);
    }
    return -1;
}
void dp_press(int index) {
    if (index < 0 || index >= static_cast<int>(dp_buttons.size()) || !dp_buttons[static_cast<size_t>(index)].enabled) return;
    const DpButton b = dp_buttons[static_cast<size_t>(index)];  // a copy: the list may be laid out again below
    if (b.kind == DpKind::All) {
        dp_close();
        SetForegroundWindow(hwnd);
        navigate("perow://downloads/");
        return;
    }
    if (b.kind == DpKind::Clear) {
        dp_act(downloads_panel::kClearMessage);
        dp_refresh();
        return;
    }
    if (b.kind == DpKind::Ask || b.kind == DpKind::Back) {
        dp_asking = b.kind == DpKind::Ask ? b.id : std::string();
        dp_relayout();
        // Asking: the keyboard goes to "Cancel". Taken back: to "Open".
        for (size_t i = 0; i < dp_buttons.size() && dp_focus >= 0; ++i)
            if (dp_buttons[i].id == b.id && dp_buttons[i].kind == (b.kind == DpKind::Ask ? DpKind::Back : DpKind::Ask))
                dp_focus = static_cast<int>(i);
        InvalidateRect(dp_wnd, nullptr, FALSE);
        return;
    }
    if (b.message.empty()) return;
    if (b.kind == DpKind::Anyway) dp_asking.clear();
    dp_held_buttons.clear();  // an older press is answered: its row shows other buttons since
    dp_held_buttons[b.message] = GetTickCount64() + 4000;
    dp_act(b.message);
    if (!dp_shown()) return;  // another program came to the front
    dp_rows = dp_current();
    dp_relayout();
}
// Up and Down go from row to row, Left and Right within one; Tab takes every button.
void dp_key(WPARAM key) {
    const int count = static_cast<int>(dp_buttons.size());
    if (key == VK_ESCAPE) { dp_close(); return; }
    if (count == 0) return;
    if (key == VK_RETURN || key == VK_SPACE) { dp_press(dp_focus); return; }
    const auto row_of = [this](int i) {
        const DpButton& b = dp_buttons[static_cast<size_t>(i)];
        return b.kind == DpKind::All ? std::string("\nall") : b.kind == DpKind::Clear ? std::string("\nclear") : b.id;
    };
    const auto column_of = [&](int i) {
        int n = 0;
        while (i - n - 1 >= 0 && row_of(i - n - 1) == row_of(i)) ++n;
        return n;
    };
    int to = dp_focus;
    const auto usable = [this](int i) { return dp_buttons[static_cast<size_t>(i)].enabled; };
    if (dp_focus < 0) {
        to = 0;
    } else if (key == VK_TAB) {
        const int step = (GetKeyState(VK_SHIFT) & 0x8000) ? count - 1 : 1;
        for (int n = 0; n < count; ++n) {
            to = (to + step) % count;
            if (usable(to)) break;
        }
    } else if (key == VK_LEFT || key == VK_RIGHT) {
        const int next = dp_focus + (key == VK_LEFT ? -1 : 1);
        if (next >= 0 && next < count && row_of(next) == row_of(dp_focus) && usable(next)) to = next;
    } else if (key == VK_UP || key == VK_DOWN) {
        const int step = key == VK_UP ? -1 : 1, column = column_of(dp_focus);
        int i = dp_focus + step;
        while (i >= 0 && i < count && (row_of(i) == row_of(dp_focus) || !usable(i))) i += step;
        if (i >= 0 && i < count) {
            to = i - column_of(i);
            while (column_of(to) < column && to + 1 < count && row_of(to + 1) == row_of(to)) ++to;
        }
    } else {
        return;
    }
    dp_focus = to;
    const DpButton& b = dp_buttons[static_cast<size_t>(dp_focus)];
    if (b.kind != DpKind::All && b.kind != DpKind::Clear) {  // the row of the focus comes into view
        if (b.rc.bottom > dp_list_area.bottom) dp_scroll += b.rc.bottom - dp_list_area.bottom + px(8);
        else if (b.rc.top < dp_list_area.top) dp_scroll -= dp_list_area.top - b.rc.top + px(40);
        dp_scroll = std::clamp(dp_scroll, 0, std::max(0, dp_scroll_max));
    }
    InvalidateRect(dp_wnd, nullptr, FALSE);
    UpdateWindow(dp_wnd);
}

static LRESULT CALLBACK dp_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<Impl*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self || h != self->dp_wnd) return DefWindowProcW(h, msg, wp, lp);
    const POINT at{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: self->dp_paint(); return 0;
        case WM_TIMER: self->dp_tick(); return 0;
        case WM_MOUSEACTIVATE: return self->dp_by_itself ? MA_NOACTIVATE : MA_ACTIVATE;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && !self->dp_by_itself) self->dp_close();  // a click anywhere else closes it
            return 0;
        case WM_CLOSE: self->dp_close(); return 0;
        case WM_KEYDOWN: self->dp_key(wp); return 0;
        case WM_MOUSEWHEEL:
            self->dp_scroll = std::clamp(self->dp_scroll - GET_WHEEL_DELTA_WPARAM(wp) * self->px(48) / WHEEL_DELTA, 0,
                                         std::max(0, self->dp_scroll_max));
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            const int hit = self->dp_hit(at);
            if (hit != self->dp_hover) {
                self->dp_hover = hit;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->dp_hover = -1;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP: self->dp_press(self->dp_hit(at)); return 0;
        default: return DefWindowProcW(h, msg, wp, lp);
    }
}
