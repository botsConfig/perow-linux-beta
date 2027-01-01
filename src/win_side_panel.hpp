// The side panel on Windows (by roman a. s. arco): bookmarks, history and the reading list beside the page. The page and
// its rules are side_panel.hpp; here are the window left of the pages, the one web view in it, the handle at its edge and
// what that view may ask. The view is no tab: it shows nothing but the panel's page, and only its messages are read here.
// Members of BrowserApp::Impl, included inside it.
#pragma once

HWND sp_wnd = nullptr;  // the panel: the view, and the handle at its right edge
ComPtr<ICoreWebView2Controller> sp_ctrl;
ComPtr<ICoreWebView2> sp_view;
bool sp_creating = false, sp_failed = false, sp_shown = false, sp_narrow = false, sp_dragging = false;
bool sp_load_pending = false;  // the browser itself is loading the page (NavigationStarting lets it through)
bool sp_loaded = false, sp_focus_pending = false;
side_panel::List sp_last;  // what the page asked for last
std::string sp_sent;       // the answer it has
std::string sp_key;        // what the loaded page was made from
std::string sp_stamp;      // what the sent list was made from (side_panel::list_stamp)
std::uint64_t sp_titles = 0;  // page titles that came
int sp_can_save = -1;         // what the page was told about "Save this page"; -1: nothing yet
int sp_grab = 0;              // pointer to the panel's right edge, while the handle is held

static constexpr UINT_PTR kSidePanelTimer = 1;
int sp_handle_w() const { return px(5); }

// Called by layout(): places the panel at the left of the page area and returns the width it takes (0: not shown). It
// is not shown in full screen and in a window too narrow for it; the remembered state stays.
int sp_layout(int left, int top, int bottom, int window_w) {
    sp_narrow = window_w < px(side_panel::kMinWindowWidth);
    if (!config.side_panel_open || sp_narrow || is_fullscreen) { sp_hide(); return 0; }
    if (!sp_wnd) {
        kit_register(L"PerowSidePanel", sp_proc);
        sp_wnd = CreateWindowExW(0, L"PerowSidePanel", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10, 10, hwnd,
                                 nullptr, GetModuleHandleW(nullptr), this);
        if (!sp_wnd) return 0;
    }
    const int w = std::min(px(side_panel::clamp_width(config.side_panel_width)) + sp_handle_w(), window_w - left);
    MoveWindow(sp_wnd, left, top, w, std::max(0, bottom - top), TRUE);
    if (!sp_shown) {
        sp_shown = true;
        ShowWindow(sp_wnd, SW_SHOWNA);
        if (sp_ctrl) sp_ctrl->put_IsVisible(TRUE);
        SetTimer(sp_wnd, kSidePanelTimer, 500, nullptr);
        sp_ensure_view();
    }
    sp_fit();
    InvalidateRect(sp_wnd, nullptr, FALSE);
    return w;
}

void sp_hide() {
    if (!sp_shown) return;
    const HWND focus = GetFocus();
    const bool had_keys = focus && (focus == sp_wnd || IsChild(sp_wnd, focus));
    sp_shown = false;
    sp_focus_pending = false;
    KillTimer(sp_wnd, kSidePanelTimer);
    if (sp_ctrl) sp_ctrl->put_IsVisible(FALSE);
    ShowWindow(sp_wnd, SW_HIDE);
    if (had_keys) sp_focus_page();
}

void sp_focus_page() {
    if (cur && cur->controller) cur->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void sp_fit() {
    if (!sp_ctrl || !sp_wnd) return;
    RECT rc{};
    GetClientRect(sp_wnd, &rc);
    sp_ctrl->put_Bounds(RECT{0, 0, std::max<LONG>(0, rc.right - sp_handle_w()), rc.bottom});
    sp_ctrl->NotifyParentWindowPositionChanged();
}

void sp_set_open(bool on) {
    config.side_panel_open = on;
    config.save();
    layout();
    if (HWND b = GetDlgItem(hwnd, kIdSide)) InvalidateRect(b, nullptr, TRUE);
    if (on) sp_focus_search();
}

// The toolbar button, the shortcut and the menu.
void sp_toggle() {
    if (!hwnd || is_fullscreen) return;
    if (sp_shown) sp_set_open(false);
    else if (sp_narrow) set_toast("The window is too narrow for the side panel.");
    else sp_set_open(true);
}

// Opening puts the keyboard into the search field.
void sp_focus_search() {
    if (!sp_shown) return;
    if (!sp_view || !sp_loaded) { sp_focus_pending = true; return; }
    sp_ctrl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    sp_view->ExecuteScript(L"(function(){var i=document.querySelector('.side-head input');if(i)i.focus();})()", nullptr);
}

void sp_load() {
    if (!sp_view) return;
    sp_last = side_panel::List();
    sp_sent.clear();
    sp_can_save = -1;
    sp_loaded = false;
    sp_key = side_panel::look_key(config);
    sp_ctrl->put_ZoomFactor(std::clamp(config.ui_scale, 0.5, 3.0));
    const std::string html = finish_builtin_page(side_panel::page_html(config), config, false);
    sp_load_pending = true;
    sp_view->NavigateToString(to_wide(html).c_str());
}

std::string sp_history_title(const std::string& url) const { return p3win::g_history_titles.get(url); }

std::vector<side_panel::Row> sp_rows(const std::string& section) const {
    return side_panel::rows_of(section, bookmarks, privacy, reading, [this](const std::string& url) { return sp_history_title(url); });
}

// An address is acted on only when the list its row came from has it.
bool sp_listed(const std::string& section, const std::string& url) const {
    const std::vector<side_panel::Row> rows = sp_rows(section);
    return std::any_of(rows.begin(), rows.end(), [&](const side_panel::Row& r) { return r.url == url; });
}

void sp_run(const std::string& js) {
    if (sp_view) sp_view->ExecuteScript(to_wide(js).c_str(), nullptr);
}

// Answers the page's last question; without `always` only when the answer is another one than before.
void sp_flush(bool always) {
    if (!sp_view || !sp_shown || !sp_loaded || !sp_last.ok) return;
    bool more = false;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    sp_stamp = side_panel::list_stamp(sp_last.section, now, bookmarks, privacy, reading, sp_titles);
    const std::vector<side_panel::Row> rows = side_panel::pick(sp_last, sp_rows(sp_last.section), now, more);
    std::string script = side_panel::answer_script(sp_last, rows, more);
    if (!always && script == sp_sent) return;
    sp_sent = std::move(script);
    sp_run(sp_sent);
}

// "Save this page" is for websites: told once the page has asked for a list, and again when the answer changes.
void sp_sync_save() {
    if (!sp_view || !sp_shown || !sp_loaded || !sp_last.ok) return;
    const int can = cur && !cur->goudp_view && ReadingList::is_savable_url(cur->url) ? 1 : 0;
    if (can == sp_can_save) return;
    sp_can_save = can;
    sp_run(can ? "sideCanSave(true);" : "sideCanSave(false);");
}

// While the panel is shown: a changed look loads the page again, and a change no one announced reaches the list. With
// nothing changed no page and no list is built.
void sp_tick() {
    if (!sp_shown) return;
    if (!sp_view) { sp_ensure_view(); return; }
    if (side_panel::look_key(config) != sp_key) { layout(); sp_load(); return; }
    sp_sync_save();
    if (sp_last.ok && side_panel::list_stamp(sp_last.section, static_cast<std::int64_t>(std::time(nullptr)), bookmarks, privacy,
                                             reading, sp_titles) != sp_stamp)
        sp_flush(false);
}

void sp_message(const std::string& msg, const std::string& source) {
    const std::string prefix = "@internal:" + config.bridge_token + ":";
    if (source != "about:blank" || msg.size() > side_panel::kMaxMessageBytes || msg.rfind(prefix, 0) != 0) return;
    const std::string body = msg.substr(prefix.size());
    std::string json;
    auto rest = [&](const std::string& verb) {
        if (body.rfind(verb, 0) != 0) return false;
        json = body.substr(verb.size());
        return true;
    };
    if (rest("side-list:")) {
        const side_panel::List list = side_panel::parse_list(json);
        if (!list.ok) return;
        sp_last = list;
        if (list.section != config.side_panel_section) {
            config.side_panel_section = list.section;
            config.save();
        }
        sp_loaded = true;
        sp_flush(true);
        sp_sync_save();
    } else if (rest("side-open:")) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (!act.ok || !sp_last.ok || !sp_listed(sp_last.section, act.url)) return;
        post_ui([this, act, ia = alive]() {  // out of the view's own callback
            if (!*ia) return;
            if (act.flag) open_bookmark_background(act.url);
            else { open_bookmark(act.url, false); sp_focus_page(); }
        });
    } else if (rest("side-read:")) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (act.ok && sp_listed("reading", act.url) && reading.set_read(act.url, act.flag)) sp_flush(false);
    } else if (rest("side-remove:")) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (!act.ok || !sp_listed("reading", act.url)) return;
        std::string offline;
        reading.remove(act.url, offline);
        p3_delete_offline_copy(offline);  // the offline copy goes with the item
        sp_flush(false);
    } else if (body == "side-save-page") {
        save_current_to_reading_list();
        sp_flush(false);
    } else if (body == "side-close") {
        post_ui([this, ia = alive]() { if (*ia) sp_set_open(false); });
    }
}

// Escape clears the search; with nothing to clear the keyboard goes to the website. The panel stays open.
void sp_escape() {
    if (!sp_view) return;
    std::shared_ptr<bool> ia = alive;
    sp_view->ExecuteScript(
        L"(function(){var i=document.querySelector('.side-head input');if(i&&i.value){i.value='';"
        L"i.dispatchEvent(new Event('input',{bubbles:true}));i.focus();return 'cleared';}return 'page';})()",
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>([this, ia](HRESULT, LPCWSTR result) -> HRESULT {
            if (*ia && result && std::wstring(result) == L"\"page\"") sp_focus_page();
            return S_OK;
        }).Get());
}

void sp_setup(ICoreWebView2Controller* ctrl) {
    sp_ctrl = ctrl;
    ctrl->get_CoreWebView2(&sp_view);
    if (!sp_view) return;
    ICoreWebView2* view = sp_view.Get();
    ComPtr<ICoreWebView2Settings> st;
    if (SUCCEEDED(view->get_Settings(&st)) && st) {
        st->put_AreDefaultContextMenusEnabled(FALSE);  // the engine's menu would offer to leave or reload the page
        ComPtr<ICoreWebView2Settings2> s2;
        if (SUCCEEDED(st.As(&s2)) && s2) s2->put_UserAgent(to_wide(build_user_agent()).c_str());
    }
    view->AddScriptToExecuteOnDocumentCreated(
        L"window.webkit={messageHandlers:{horeyeus:{postMessage:function(m){window.chrome.webview.postMessage(String(m));}}}};", nullptr);
    std::shared_ptr<bool> ia = alive;
    EventRegistrationToken token{};
    view->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        [this, ia](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
            if (!*ia) return S_OK;
            LPWSTR value = nullptr, source = nullptr;
            if (SUCCEEDED(args->TryGetWebMessageAsString(&value)) && value) {
                args->get_Source(&source);
                sp_message(to_utf8(value), source ? to_utf8(source) : std::string());
            }
            CoTaskMemFree(value);
            CoTaskMemFree(source);
            return S_OK;
        }).Get(), &token);
    // The panel shows its own page and nothing else: rows are opened by a message, never by a navigation.
    view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [this, ia](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            if (!*ia) return S_OK;
            LPWSTR raw = nullptr;
            args->get_Uri(&raw);
            const std::string u = raw ? to_utf8(raw) : std::string();
            CoTaskMemFree(raw);
            if (sp_load_pending && (u == "about:blank" || u.rfind("data:text/html", 0) == 0)) { sp_load_pending = false; return S_OK; }
            args->put_Cancel(TRUE);
            return S_OK;
        }).Get(), &token);
    view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [this, ia](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
            if (!*ia) return S_OK;
            sp_loaded = true;
            if (sp_focus_pending) { sp_focus_pending = false; sp_focus_search(); }
            return S_OK;
        }).Get(), &token);
    view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
            args->put_Handled(TRUE);
            return S_OK;
        }).Get(), &token);
    view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
        [this, ia](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs*) -> HRESULT {
            if (*ia) sp_load();
            return S_OK;
        }).Get(), &token);
    ctrl->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
        [this, ia](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT {
            if (!*ia) return S_OK;
            UINT key = 0;
            COREWEBVIEW2_KEY_EVENT_KIND kind{};
            args->get_VirtualKey(&key);
            args->get_KeyEventKind(&kind);
            COREWEBVIEW2_PHYSICAL_KEY_STATUS phys{};
            args->get_PhysicalKeyStatus(&phys);
            const bool down = kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN || kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
            if (down && key == VK_ESCAPE && !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000)) {
                args->put_Handled(TRUE);
                sp_escape();
                return S_OK;
            }
            if (handle_key(key, phys.ScanCode, phys.IsExtendedKey == TRUE, down)) args->put_Handled(TRUE);
            return S_OK;
        }).Get(), &token);
    ctrl->put_IsVisible(sp_shown ? TRUE : FALSE);
    sp_fit();
    sp_load();
}

void sp_ensure_view() {
    if (sp_view || sp_creating || sp_failed || !env || !sp_wnd) return;
    sp_creating = true;
    std::shared_ptr<bool> ia = alive;
    env->CreateCoreWebView2Controller(sp_wnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
        [this, ia](HRESULT hr, ICoreWebView2Controller* ctrl) -> HRESULT {
            if (!*ia) { if (ctrl) ctrl->Close(); return S_OK; }
            sp_creating = false;
            if (FAILED(hr) || !ctrl) { sp_failed = true; return S_OK; }
            sp_setup(ctrl);
            return S_OK;
        }).Get());
}

void sp_destroy() {
    if (sp_wnd) KillTimer(sp_wnd, kSidePanelTimer);
    if (sp_ctrl) { sp_ctrl->Close(); sp_ctrl.Reset(); sp_view.Reset(); }
}

// The handle: the edge is dragged, the width held between 240 and 480 and remembered.
bool sp_on_handle(int x) const {
    RECT rc{};
    GetClientRect(sp_wnd, &rc);
    return x >= rc.right - sp_handle_w();
}
void sp_drag(int x) {
    const double one = px(1000) / 1000.0;  // screen pixels of a design pixel
    const int width = side_panel::clamp_width(static_cast<int>(std::lround((x + sp_grab - sp_handle_w()) / one)));
    if (width == config.side_panel_width) return;
    config.side_panel_width = width;
    layout();
    UpdateWindow(sp_wnd);
}
void sp_drag_end() {
    if (!sp_dragging) return;
    sp_dragging = false;
    sp_key = side_panel::look_key(config);
    config.save();
}

static LRESULT CALLBACK sp_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !*self->alive) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            KitPaint p(h);
            fill_rc(p.dc, p.rc, self->col.panel);
            fill_rc(p.dc, RECT{p.rc.right - self->sp_handle_w() / 2 - 1, 0, p.rc.right - self->sp_handle_w() / 2, p.rc.bottom}, self->col.border);
            return 0;
        }
        case WM_SETCURSOR: {
            POINT at{};
            GetCursorPos(&at);
            ScreenToClient(h, &at);
            if (reinterpret_cast<HWND>(wp) != h || !self->sp_on_handle(at.x)) break;
            SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32644)));  // IDC_SIZEWE
            return TRUE;
        }
        case WM_LBUTTONDOWN:
            if (self->sp_on_handle(GET_X_LPARAM(lp))) {
                RECT rc{};
                GetClientRect(h, &rc);
                self->sp_grab = rc.right - GET_X_LPARAM(lp);
                self->sp_dragging = true;
                SetCapture(h);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (self->sp_dragging) self->sp_drag(GET_X_LPARAM(lp));
            return 0;
        case WM_LBUTTONUP:
            if (GetCapture() == h) ReleaseCapture();
            self->sp_drag_end();
            return 0;
        case WM_CAPTURECHANGED:
            self->sp_drag_end();
            return 0;
        case WM_TIMER:
            if (wp == kSidePanelTimer) { self->sp_tick(); return 0; }
            break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
