// The small "Bookmark added" / "Edit bookmark" window at the star, as Linux's (gtk_bookmark_pop.hpp): name, folder,
// Remove and Done. Closed in any other way than by a button, what was entered is kept. The folder list, the edit and
// the names in messages are in bookmark_edit.hpp. Members of BrowserApp::Impl, included inside it.
#pragma once

enum { kBpName = 0, kBpFolder, kBpNew, kBpRemove, kBpDone };
struct BpPlace { RECT title, name_label, name, folder_label, folder, new_label, fresh, error, remove, done; int width, height; };

HWND bp_wnd = nullptr, bp_name = nullptr, bp_new = nullptr;
WNDPROC bp_edit_old = nullptr;
HBRUSH bp_brush = nullptr;
std::vector<bookmark_edit::Choice> bp_choices;
int bp_pick = 0, bp_focus = kBpName, bp_hot = -1;
bool bp_added = false, bp_error = false, bp_picking = false, bp_tracking = false;
std::string bp_url, bp_folder, bp_initial, bp_last_folder;  // the last one: chosen last in this window
ULONGLONG bp_closed_at = 0;

bool bp_is_new() const { return bp_pick >= 0 && bp_pick < static_cast<int>(bp_choices.size()) && bp_choices[static_cast<size_t>(bp_pick)].is_new; }

static std::string bp_text(HWND edit) {
    std::wstring w(static_cast<size_t>(GetWindowTextLengthW(edit)) + 1, L'\0');
    w.resize(static_cast<size_t>(GetWindowTextW(edit, w.data(), static_cast<int>(w.size()))));
    return to_utf8(w);
}

BpPlace bp_geometry() const {
    BpPlace p{};
    const int pad = px(14), w = px(320), label = text_h + px(2), field = text_h + px(14), btn = px(32), gap = px(8);
    int y = pad;
    auto row = [&](RECT& r, int h, int after) { r = RECT{pad, y, w - pad, y + h}; y += h + after; };
    row(p.title, label + px(4), gap);
    row(p.name_label, label, px(2));
    row(p.name, field, gap);
    row(p.folder_label, label, px(2));
    row(p.folder, field, gap);
    if (bp_is_new()) {
        row(p.new_label, label, px(2));
        row(p.fresh, field, gap);
        if (bp_error) row(p.error, label, gap);
    }
    y += px(4);
    const int bw = std::max(px(90), std::max(kit_text_width(hwnd, menu_font, say_w(L"Remove")), kit_text_width(hwnd, menu_font, say_w(L"Done"))) + px(32));
    p.remove = RECT{pad, y, pad + bw, y + btn};
    p.done = RECT{w - pad - bw, y, w - pad, y + btn};
    p.width = w;
    p.height = y + btn + pad;
    return p;
}

// Written into the bookmark the window was opened for, whatever the tabs do meanwhile.
bookmark_edit::Result bp_write(bool closing) {
    if (!bookmarks.is_bookmarked(bp_url)) return bookmark_edit::Result::Gone;
    std::string name = bp_text(bp_name);
    if (name == bp_initial) name.clear();  // untouched: a title longer than the field is not cut
    const bookmark_edit::Choice choice = bp_choices[static_cast<size_t>(bp_pick)];
    const std::string typed = choice.is_new ? bp_text(bp_new) : std::string();
    const bookmark_edit::Edit edit{bp_url, name, bookmark_edit::picked_folder(choice, typed, bp_folder)};
    const bookmark_edit::Result r = closing ? bookmark_edit::apply_closing(bookmarks, edit) : bookmark_edit::apply(bookmarks, edit);
    std::string chosen;
    if (r != bookmark_edit::Result::BadFolder && (!choice.is_new || !bookmark_edit::blank(typed)) && (bp_added || edit.folder != bp_folder) &&
        BookmarkManager::normalize_folder_name(edit.folder, chosen))
        bp_last_folder = chosen;
    if (r == bookmark_edit::Result::Saved) bp_refresh();
    return r;
}

void bp_refresh() {
    bookmarks_changed();
    for (const auto& t : tabs)
        if (t->webview && t->internal_doc && t->url.rfind("perow://bookmarks", 0) == 0) navigate_tab(t.get(), "perow://bookmarks/");
}

void bp_close(bool keep) {
    if (!bp_wnd) return;
    const HWND w = bp_wnd;
    if (keep) bp_write(true);
    bp_wnd = bp_name = bp_new = nullptr;
    bp_closed_at = GetTickCount64();
    DestroyWindow(w);
    if (bp_brush) { DeleteObject(bp_brush); bp_brush = nullptr; }
}

void bp_done() {
    if (!bp_wnd) return;
    if (bp_write(false) == bookmark_edit::Result::BadFolder) {  // the window stays, with the reason
        bp_error = true;
        bp_arrange();
        bp_focus_on(kBpNew);
        SendMessageW(bp_new, EM_SETSEL, 0, -1);
        return;
    }
    bp_close(false);
    if (hwnd) SetForegroundWindow(hwnd);
}

void bp_remove() {
    if (!bp_wnd) return;
    const std::string url = bp_url;
    bp_close(false);
    if (hwnd) SetForegroundWindow(hwnd);
    const PageBookmark* now = bookmarks.find_equivalent(url);
    if (!now || now->url != url) return;
    const std::string name = bookmark_edit::message_name(now->title, url);
    bookmarks.remove_page(url);
    forget_bookmark_icon(url);
    bp_refresh();
    show_status_toast_action("REMOVED BOOKMARK: " + name, "Undo", [this]() { undo_bookmark_removal(); });  // [data] B94
}

void bp_focus_on(int stop) {
    bp_focus = stop;
    SetFocus(stop == kBpName ? bp_name : stop == kBpNew ? bp_new : bp_wnd);
    InvalidateRect(bp_wnd, nullptr, FALSE);
}

void bp_tab(bool back) {
    int stop = bp_focus;
    do stop = (stop + (back ? kBpDone : 1)) % (kBpDone + 1);
    while (stop == kBpNew && !bp_is_new());
    bp_focus_on(stop);
}

// Where the edits stand, and how high the window is.
void bp_arrange() {
    const BpPlace p = bp_geometry();
    const int eh = text_h + px(4);
    auto put = [&](HWND edit, const RECT& box) {
        MoveWindow(edit, box.left + px(8), box.top + (box.bottom - box.top - eh) / 2, box.right - box.left - px(16), eh, TRUE);
    };
    put(bp_name, p.name);
    ShowWindow(bp_new, bp_is_new() ? SW_SHOW : SW_HIDE);
    if (bp_is_new()) put(bp_new, p.fresh);
    SetWindowPos(bp_wnd, nullptr, 0, 0, p.width, p.height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    const int r = menu_radius(px(36));
    SetWindowRgn(bp_wnd, r > 0 ? CreateRoundRectRgn(0, 0, p.width + 1, p.height + 1, 2 * r, 2 * r) : nullptr, TRUE);
    InvalidateRect(bp_wnd, nullptr, FALSE);
}

static std::wstring bp_label(const bookmark_edit::Choice& c) {
    std::wstring text = c.folder.empty() ? say_w(c.label) : to_wide(c.label);  // folder names stay as they are
    for (size_t at = text.find(L'&'); at != std::wstring::npos; at = text.find(L'&', at + 2)) text.insert(at, 1, L'&');  // a menu's accelerator
    return text;
}

void bp_pick_folder() {
    HMENU m = CreatePopupMenu();
    for (size_t i = 0; i < bp_choices.size(); ++i)
        AppendMenuW(m, MF_STRING | (static_cast<int>(i) == bp_pick ? MF_CHECKED : 0), i + 1, bp_label(bp_choices[i]).c_str());
    const BpPlace p = bp_geometry();
    POINT at{p.folder.left, p.folder.bottom};
    ClientToScreen(bp_wnd, &at);
    const HWND w = bp_wnd;
    bp_picking = true;
    const int picked = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_TOPALIGN, at.x, at.y, 0, w, nullptr);
    bp_picking = false;
    DestroyMenu(m);
    if (bp_wnd != w) return;  // closed while the list was open
    if (picked > 0) {
        bp_pick = picked - 1;
        bp_error = false;
        bp_arrange();
        bp_focus_on(bp_is_new() ? kBpNew : kBpFolder);
    }
}

void bp_press(int stop) {
    if (stop == kBpFolder) bp_pick_folder();
    else if (stop == kBpRemove) bp_remove();
    else bp_done();
}

void bp_paint() {
    KitPaint paint(bp_wnd);
    const HDC dc = paint.dc;
    const BpPlace p = bp_geometry();
    fill_rc(dc, paint.rc, col.panel);
    round_box(dc, paint.rc, menu_radius(px(36)), col.panel, col.border, 1, col.panel);
    auto words = [&](const wchar_t* text, const RECT& r, COLORREF c, HFONT font) {
        draw_text_rc(dc, say_w(text), r, c, font, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    };
    auto box = [&](const RECT& r, int stop, COLORREF fill) {
        round_box(dc, r, ctl_radius(r.bottom - r.top), fill, bp_focus == stop ? col.accent : col.border, 1, col.panel);
    };
    words(bp_added ? L"Bookmark added" : L"Edit bookmark", p.title, col.fg, menu_head_font);
    words(L"Name", p.name_label, col.muted, menu_key_font);
    box(p.name, kBpName, col.card);
    words(L"Folder", p.folder_label, col.muted, menu_key_font);
    box(p.folder, kBpFolder, col.card);
    const bookmark_edit::Choice& c = bp_choices[static_cast<size_t>(bp_pick)];
    draw_text_rc(dc, c.folder.empty() ? say_w(c.label) : to_wide(c.label), RECT{p.folder.left + px(9), p.folder.top, p.folder.right - px(28), p.folder.bottom},
                 col.fg, menu_font, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    draw_text_rc(dc, std::wstring(icons_fluent ? L"\xE70D" : L"\x25BE"), RECT{p.folder.right - px(28), p.folder.top, p.folder.right - px(6), p.folder.bottom},
                 col.muted, icon_font, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (bp_is_new()) {
        words(L"New folder name", p.new_label, col.muted, menu_key_font);
        box(p.fresh, kBpNew, col.card);
        if (bp_error) words(L"This folder name cannot be used", p.error, col.danger, menu_key_font);
    }
    auto button = [&](const RECT& r, int stop, const wchar_t* text, bool action) {
        const COLORREF fill = action ? col.accent : bp_hot == stop ? col.card : col.panel;
        round_box(dc, r, ctl_radius(r.bottom - r.top), fill, bp_focus == stop ? (action ? col.fg : col.accent) : action ? col.accent : col.border, 1, col.panel);
        draw_text_rc(dc, say_w(text), r, action ? col.accent_fg : col.fg, menu_font, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    button(p.remove, kBpRemove, L"Remove", false);
    button(p.done, kBpDone, L"Done", true);
}

int bp_hit(LPARAM lp) const {
    const BpPlace p = bp_geometry();
    const POINT at{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    return PtInRect(&p.folder, at) ? kBpFolder : PtInRect(&p.remove, at) ? kBpRemove : PtInRect(&p.done, at) ? kBpDone : -1;
}

// Runs `fn` after the message in hand, if the window is still the same: never from inside its own procedures.
void bp_later(std::function<void()> fn) {
    post_ui([this, ia = alive, w = bp_wnd, fn = std::move(fn)]() { if (*ia && w && bp_wnd == w) fn(); });
}

static LRESULT CALLBACK bp_edit_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !*self->alive) return DefWindowProcW(h, msg, wp, lp);
    const WNDPROC old = self->bp_edit_old;
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { self->bp_later([self]() { self->bp_done(); }); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { self->bp_later([self]() { self->bp_close(true); SetForegroundWindow(self->hwnd); }); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_TAB) { self->bp_tab((GetKeyState(VK_SHIFT) & 0x8000) != 0); return 0; }
    if (msg == WM_KEYDOWN && wp == 'A' && (GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000)) { SendMessageW(h, EM_SETSEL, 0, -1); return 0; }
    if (msg == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE || wp == VK_TAB || wp == 1)) return 0;  // no beep
    if (msg == WM_SETFOCUS) {
        self->bp_focus = h == self->bp_new ? kBpNew : kBpName;
        InvalidateRect(GetParent(h), nullptr, FALSE);
    }
    return CallWindowProcW(old, h, msg, wp, lp);
}

static LRESULT CALLBACK bp_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !*self->alive || self->bp_wnd != h) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: self->bp_paint(); return 0;
        case WM_ACTIVATE:  // a click anywhere else closes it
            if (LOWORD(wp) == WA_INACTIVE && !self->bp_picking) self->bp_later([self]() { self->bp_close(true); });
            return 0;
        case WM_CTLCOLOREDIT:
            SetTextColor(reinterpret_cast<HDC>(wp), self->col.fg);
            SetBkColor(reinterpret_cast<HDC>(wp), self->col.card);
            return reinterpret_cast<LRESULT>(self->bp_brush);
        case WM_COMMAND:
            if (HIWORD(wp) == EN_CHANGE && reinterpret_cast<HWND>(lp) == self->bp_new && self->bp_error) {
                self->bp_error = false;
                self->bp_arrange();
            }
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_TAB) self->bp_tab((GetKeyState(VK_SHIFT) & 0x8000) != 0);
            else if (wp == VK_ESCAPE) self->bp_later([self]() { self->bp_close(true); SetForegroundWindow(self->hwnd); });
            else if (wp == VK_RETURN || wp == VK_SPACE) self->bp_later([self, stop = self->bp_focus]() { self->bp_press(stop); });
            return 0;
        case WM_MOUSEMOVE: {
            const int over = self->bp_hit(lp);
            if (over != self->bp_hot) { self->bp_hot = over; InvalidateRect(h, nullptr, FALSE); }
            if (!self->bp_tracking) { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); self->bp_tracking = true; }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->bp_tracking = false;
            self->bp_hot = -1;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP:
            if (const int stop = self->bp_hit(lp); stop >= 0) {
                self->bp_focus_on(stop);
                self->bp_later([self, stop]() { self->bp_press(stop); });
            }
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// The window for the saved bookmark `saved`, under the star (or the menu button when the window has no room for it).
void bp_open(const PageBookmark& saved, bool just_added) {
    HWND anchor = GetDlgItem(hwnd, kIdBookmark);
    if (!anchor || !IsWindowVisible(anchor)) anchor = GetDlgItem(hwnd, kIdMenu);
    if (!anchor || !IsWindowVisible(anchor)) {  // full screen: no toolbar to open a window at
        set_toast((just_added ? "Bookmarked: " : "Already bookmarked: ") + bookmark_edit::message_name(saved.title, saved.url));
        return;
    }
    kit_register(L"PerowBookmark", bp_proc);
    bp_url = saved.url;
    bp_folder = saved.folder;
    bp_added = just_added;
    bp_error = false;
    bp_hot = -1;
    bp_focus = kBpName;
    bp_choices = bookmark_edit::folder_choices(bookmarks.folders());
    bp_pick = bookmark_edit::start_index(bp_choices, saved.folder, bp_last_folder, just_added);
    hide_menu();
    hide_suggestions();
    bp_brush = CreateSolidBrush(col.card);
    bp_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"PerowBookmark", L"", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 10, 10, hwnd, nullptr, GetModuleHandleW(nullptr), this);
    if (!bp_wnd) return;
    auto edit = [&](const std::wstring& text, size_t most) {
        HWND e = CreateWindowExW(0, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, bp_wnd, nullptr,
                                 GetModuleHandleW(nullptr), nullptr);
        SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(menu_font), TRUE);
        SendMessageW(e, EM_LIMITTEXT, most, 0);
        SetWindowLongPtrW(e, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        bp_edit_old = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(e, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&Impl::bp_edit_proc)));
        return e;
    };
    bp_name = edit(to_wide(saved.title), 300);
    bp_initial = bp_text(bp_name);
    bp_new = edit(L"", BookmarkManager::kMaxFolderBytes);
    bp_arrange();
    const BpPlace p = bp_geometry();
    RECT br{}, wr{};
    GetWindowRect(anchor, &br);
    GetWindowRect(hwnd, &wr);
    const int x = std::clamp<int>(br.right - p.width, wr.left + px(8), std::max<int>(wr.left + px(8), wr.right - p.width - px(8)));
    SetWindowPos(bp_wnd, HWND_TOP, x, br.bottom + px(4), 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(bp_wnd);
    bp_focus_on(kBpName);
    SendMessageW(bp_name, EM_SETSEL, 0, -1);
}
