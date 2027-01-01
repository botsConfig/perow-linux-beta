#pragma once
// Saved passwords in web pages, the Windows side (by roman a. s. arco): the watcher of a tab, the list of saved logins
// under the key button, the dot on it and the offer to save a login. Same rules as gtk_sign_in.hpp and
// gtk_save_login.hpp: everything a page says is only a reason to look, nothing is filled without a choice, no form is
// sent, and a password is never logged, shown or kept.
//
// browser_ui_windows.cpp includes this inside its anonymous namespace, after the drawing helpers (fill_rc, round_box,
// draw_text_rc, to_wide, to_utf8) and WinTab: it has no includes of its own.

namespace win_sign_in {

// ==================== DEVTOOLS PROTOCOL ====================
inline void w04dbg(const std::string& line) {  // TEMPORARY
    std::ofstream f(fs::path(UserConfig::data_root_dir()) / "w04dbg.txt", std::ios::app);
    f << line << "\n";
}
// WebView2 has no script worlds of its own; the protocol behind it has them.
inline void protocol(ICoreWebView2* view, const wchar_t* method, const std::string& params,
                     std::function<void(bool, const std::string&)> done = {}) {
    std::wstring wide = to_wide(params);
    const std::string name = to_utf8(method);
    const HRESULT sent = view->CallDevToolsProtocolMethod(method, wide.c_str(), Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
        [done, name](HRESULT hr, LPCWSTR json) -> HRESULT {
            w04dbg(name + " hr=" + std::to_string(hr) + (FAILED(hr) && json ? " " + to_utf8(json) : std::string()));
            if (done) done(SUCCEEDED(hr), json ? to_utf8(json) : std::string());
            return S_OK;
        }).Get());
    w04dbg(name + " sent=" + std::to_string(sent));
    if (!wide.empty()) SecureZeroMemory(&wide[0], wide.size() * sizeof(wchar_t));
}

struct Secret {
    std::string text;
    ~Secret() { Vault::wipe(text); }
};

// Runs `script` (wiped here) in the vault's world of the main frame, where the page's scripts see neither it nor its
// values. `done` gets the string it returns, "" when it could not run.
inline void run_in_vault_world(ICoreWebView2* view, std::string& script, std::function<void(const std::string&)> done) {
    auto held = std::make_shared<Secret>();
    held->text = script;
    Vault::wipe(script);
    ComPtr<ICoreWebView2> wv = view;
    protocol(view, L"Page.getFrameTree", "{}", [wv, held, done](bool ok, const std::string& tree) {
        const std::string frame = ok ? sign_in_port::main_frame_id(tree) : std::string();
        if (frame.empty()) { done(std::string()); return; }
        protocol(wv.Get(), L"Page.createIsolatedWorld",
                 "{\"frameId\":" + passkeys::json_quote(frame) + ",\"worldName\":\"" + sign_in_port::kVaultWorld + "\"}",
                 [wv, held, done](bool made, const std::string& answer) {
            const int context = made ? sign_in_port::context_id(answer) : 0;
            if (!context) { done(std::string()); return; }
            std::string quoted = passkeys::json_quote(held->text);
            std::string params = "{\"contextId\":" + std::to_string(context) + ",\"returnByValue\":true,\"expression\":" + quoted + "}";
            protocol(wv.Get(), L"Runtime.evaluate", params, [done](bool ran, const std::string& result) {
                done(ran ? sign_in_port::evaluate_string(result) : std::string());
            });
            Vault::wipe(quoted);
            Vault::wipe(params);
            Vault::wipe(held->text);
        });
    });
}

// The watcher and the save listener of one page tab. `said` gets what comes through their bindings.
inline bool add_page_scripts(ICoreWebView2* view, std::function<void(const std::string&, const std::string&)> said) {
    ComPtr<ICoreWebView2DevToolsProtocolEventReceiver> receiver;
    if (FAILED(view->GetDevToolsProtocolEventReceiver(L"Runtime.bindingCalled", &receiver)) || !receiver) return false;
    EventRegistrationToken token{};
    receiver->add_DevToolsProtocolEventReceived(Callback<ICoreWebView2DevToolsProtocolEventReceivedEventHandler>(
        [said](ICoreWebView2*, ICoreWebView2DevToolsProtocolEventReceivedEventArgs* args) -> HRESULT {
            LPWSTR json = nullptr;
            if (FAILED(args->get_ParameterObjectAsJson(&json)) || !json) return S_OK;
            Secret text;
            text.text = to_utf8(json);
            SecureZeroMemory(json, wcslen(json) * sizeof(wchar_t));
            CoTaskMemFree(json);
            sign_in_port::Binding call;
            if (sign_in_port::parse_binding(text.text, call)) { w04dbg("binding " + call.name + " n=" + std::to_string(call.payload.size()) + (call.payload.size() < 8 ? " " + call.payload : std::string())); said(call.name, call.payload); }
            else w04dbg("binding unparsed");
            Vault::wipe(call.payload);
            return S_OK;
        }).Get(), &token);
    protocol(view, L"Page.enable", "{}");
    protocol(view, L"Runtime.enable", "{}");  // without it a new document's world gets no binding
    const struct { const char* binding; const char* world; std::string source; } scripts[] = {
        {sign_in_port::kWatchBinding, sign_in::kWorld, sign_in_port::watch_script()},
        {sign_in_port::kOfferBinding, sign_in_port::kVaultWorld, sign_in_port::offer_script()}};
    for (const auto& s : scripts) {
        protocol(view, L"Runtime.addBinding", std::string("{\"name\":\"") + s.binding + "\",\"executionContextName\":\"" + s.world + "\"}");
        protocol(view, L"Page.addScriptToEvaluateOnNewDocument",
                 "{\"source\":" + passkeys::json_quote(s.source) + ",\"worldName\":\"" + s.world + "\"}");
    }
    return true;
}

// ==================== LOOK AND DRAWING ====================
struct Look {
    Chrome col;
    HFONT font = nullptr, small_font = nullptr, head_font = nullptr, icon_font = nullptr;
    bool fluent = false;
    int radius = 0, pop_radius = 0;  // of rows and buttons, of the popup
    std::function<int(int)> px;
};

inline int text_width(HFONT font, const std::wstring& text) {
    SIZE size{};
    if (HDC dc = GetDC(nullptr)) {
        HGDIOBJ old = SelectObject(dc, font);
        GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
        SelectObject(dc, old);
        ReleaseDC(nullptr, dc);
    }
    return size.cx;
}
inline int line_height(HFONT font) {
    TEXTMETRICW tm{};
    tm.tmHeight = 16;
    if (HDC dc = GetDC(nullptr)) {
        HGDIOBJ old = SelectObject(dc, font);
        GetTextMetricsW(dc, &tm);
        SelectObject(dc, old);
        ReleaseDC(nullptr, dc);
    }
    return tm.tmHeight;
}
// Wrapped text, a long word (a long host) broken rather than cut.
constexpr UINT kWrap = DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX;
inline int wrapped_height(HFONT font, const std::wstring& text, int width) {
    RECT r{0, 0, width, 0};
    if (HDC dc = GetDC(nullptr)) {
        HGDIOBJ old = SelectObject(dc, font);
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, kWrap | DT_CALCRECT);
        SelectObject(dc, old);
        ReleaseDC(nullptr, dc);
    }
    return r.bottom - r.top;
}
inline void draw_wrapped(HDC dc, const std::wstring& text, RECT r, COLORREF color, HFONT font) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    HGDIOBJ old = SelectObject(dc, font);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &r, kWrap);
    SelectObject(dc, old);
}
// A text button with an outline; `focus` is the keyboard's ring.
inline void draw_button(HDC dc, const Look& look, const RECT& r, const std::wstring& text, bool main, bool enabled, bool hot,
                        bool focus, COLORREF outside) {
    const COLORREF fill = hot && enabled ? look.col.card : outside;
    round_box(dc, r, look.radius, fill, focus || (main && enabled) ? look.col.accent : look.col.border, focus ? 2 : 1, outside);
    draw_text_rc(dc, text, r, enabled ? look.col.fg : look.col.muted, look.font, DT_CENTER | DT_VCENTER);
}
// A memory bitmap for one WM_PAINT: no flicker.
template <class Draw>
void paint_buffered(HWND wnd, Draw draw) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(wnd, &ps);
    RECT rc{};
    GetClientRect(wnd, &rc);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, bitmap);
    draw(mem, rc);
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bitmap);
    DeleteDC(mem);
    EndPaint(wnd, &ps);
}
inline HWND make_window(const wchar_t* name, WNDPROC proc, DWORD ex, DWORD style, HWND parent, void* self) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.lpszClassName = name;
    RegisterClassW(&wc);  // fails harmlessly the second time
    return CreateWindowExW(ex, name, L"", style, 0, 0, 10, 10, parent, nullptr, wc.hInstance, self);
}
template <class Self>
Self* self_of(HWND wnd, UINT msg, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(wnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    return reinterpret_cast<Self*>(GetWindowLongPtrW(wnd, GWLP_USERDATA));
}
inline std::wstring said(const std::string& text) { return to_wide(ui_i18n::say(text)); }

// ==================== THE LIST ====================
struct ListHost {
    // The browser's word about the tab in front: its id, what may happen there and its website.
    std::function<bool(int tab, sign_in::State&, std::string& host)> state;
    std::function<std::vector<std::pair<std::string, std::string>>()> logins;  // id, user name; never a password
    std::function<std::string(std::string& master)> unlock;                    // "" or the error; wipes `master`
    std::function<void(const std::string& id)> fill;
    std::function<void()> open_passwords, lock, focus_page, repaint_key;
    std::function<Look()> look;
    std::function<bool(RECT&)> key_rect;  // the key button on the screen; false when it is not there
    std::function<RECT()> page_corner;    // upper right corner of the page on the screen
};

class List {
public:
    ListHost host;
    HWND owner = nullptr;

    bool open() const { return pop_ != nullptr; }
    bool dot() const { return dot_; }
    bool on_key() const { return pop_ && on_key_; }

    // A word of the watcher of tab `tab`.
    void message(int tab, const std::string& word) {
        if (word == "gone" || word == "tab") { close_by_itself(tab, word == "tab"); return; }
        if (!sign_in::page_word(word)) return;
        TabState& t = tabs_[tab];
        t.has_field = true;
        sign_in::State state;
        std::string site;
        if (!ask(tab, state, site, word.c_str())) return;
        if (word == "field" && GetTickCount64() < t.tabbed_until) {
            t.tabbed_until = 0;
            state.shown_here = state.unlock_offered = false;  // the person did not turn the list down, they went on
        }
        const sign_in::Show what = sign_in::decide(state);
        if ((what == sign_in::Show::List || what == sign_in::Show::Unlock) && !pop_) show(tab, state, site, false);
        refresh(tab);
    }
    // The key button or the shortcut: always opens, with the keyboard in the list.
    void open_by_hand(int tab) {
        sign_in::State state;
        std::string site;
        if (ask(tab, state, site, "")) show(tab, state, site, true);
    }
    // A click on the key button that closed the list a moment ago must not open it again.
    bool just_closed() const { return GetTickCount64() - closed_at_ < 250; }
    // A new document is in the tab.
    void committed(int tab) {
        tabs_[tab] = TabState{};
        if (pop_ && tab_ == tab) close(false);
        refresh(tab);
    }
    void tab_closed(int tab) {
        if (pop_ && tab_ == tab) close(false);
        tabs_.erase(tab);
    }
    // Another tab came to the front, or the passwords were locked or unlocked: the list of another tab goes, the dot follows.
    void front_changed(int tab) {
        if (pop_ && tab_ != tab) close(false);
        refresh(tab);
    }
    void refresh(int tab) {
        sign_in::State state;
        std::string site;
        const auto it = tabs_.find(tab);
        const bool front = ask(tab, state, site, "seen");
        if (!front && it != tabs_.end()) return;  // the button shows the tab in front
        const bool on = front && it != tabs_.end() && it->second.has_field && sign_in::decide(state) == sign_in::Show::Dot;
        if (on == dot_) return;
        dot_ = on;
        if (host.repaint_key) host.repaint_key();
    }

    // Closes the list. `to_page` gives the keyboard back to the page (Escape, a row).
    void close(bool to_page) {
        if (!pop_) return;
        HWND pop = pop_;
        empty_field();
        const bool had_keyboard = GetForegroundWindow() == pop;
        pop_ = edit_ = nullptr;
        busy_ = false;
        armed_ = pressed_ = -1;
        items_.clear();
        if (had_keyboard && owner) SetForegroundWindow(owner);
        DestroyWindow(pop);
        if (back_) DeleteObject(back_);
        back_ = nullptr;
        if (to_page && host.focus_page) host.focus_page();
        if (on_key_ && host.repaint_key) host.repaint_key();
    }

    // Every message of the program's loop. True: used up here. While the list holds the keyboard no key reaches the
    // browser's shortcuts.
    bool translate(MSG& msg) {
        if (!pop_) return false;
        const bool mine = msg.hwnd == pop_ || (edit_ && msg.hwnd == edit_);
        if (!mine) {
            const bool press = msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN || msg.message == WM_MBUTTONDOWN ||
                               msg.message == WM_NCLBUTTONDOWN;
            RECT key{};
            const bool on_button = host.key_rect && host.key_rect(key) && PtInRect(&key, msg.pt);
            if (press && !on_button && GetAncestor(msg.hwnd, GA_ROOT) == owner) close(false);  // went on elsewhere
            return false;
        }
        if (msg.message == WM_SYSKEYDOWN || msg.message == WM_SYSKEYUP) {  // Alt: to Windows (Alt+F4), never a shortcut
            if (msg.message == WM_SYSKEYDOWN) TranslateMessage(&msg);
            DispatchMessageW(&msg);
            return true;
        }
        if (msg.message != WM_KEYDOWN && msg.message != WM_KEYUP && msg.message != WM_CHAR) return false;
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0, chord = ctrl || alt;
        const WPARAM vk = msg.wParam;
        if (msg.message == WM_KEYUP) {
            if (armed_ >= 0 && vk == armed_key_) {
                const int item = armed_;
                armed_ = -1;
                if (item == focus_) activate(item);
            }
            return true;
        }
        if (msg.message == WM_KEYDOWN) {
            if (vk == VK_ESCAPE && !chord) { close(true); return true; }
            if (!chord && (vk == VK_TAB || vk == VK_UP || vk == VK_DOWN)) {
                move_focus(vk == VK_UP || (vk == VK_TAB && shift));
                return true;
            }
            if (!chord && (vk == VK_RETURN || vk == VK_SPACE)) {
                const bool repeat = (msg.lParam & 0x40000000) != 0;
                const bool action = focus_ >= 0 && focus_ < static_cast<int>(items_.size()) && items_[static_cast<size_t>(focus_)].action();
                if (sign_in_port::press_arms(repeat, action)) {
                    armed_ = focus_;
                    armed_key_ = vk;
                }
                if (action) return true;
                if (vk == VK_RETURN) {
                    if (!repeat) submit_unlock();
                    return true;
                }
            }
            if (edit_ && msg.hwnd == edit_ && ctrl && !alt && vk == 'A') {
                SendMessageW(edit_, EM_SETSEL, 0, -1);
                return true;
            }
        }
        if (edit_ && msg.hwnd == edit_) {  // typing into the master password
            if (msg.message == WM_KEYDOWN) TranslateMessage(&msg);
            if (!(msg.message == WM_CHAR && (vk == VK_RETURN || vk == VK_ESCAPE || vk == VK_TAB))) DispatchMessageW(&msg);
        }
        return true;
    }

private:
    struct TabState {
        bool has_field = false, shown_here = false;
        ULONGLONG tabbed_until = 0;  // Tab closed the list: until then the next field opens it
    };
    enum class Kind { Heading, Note, Row, Entry, Button, Error, Separator };
    enum class Act { None, Fill, Manage, Lock, Unlock, SetUp };
    struct Item {
        Kind kind = Kind::Note;
        std::wstring text;
        std::string id;  // of the login
        Act act = Act::None;
        const wchar_t* icon = nullptr;
        bool muted = false, enabled = true, main = false, scrolls = false;
        RECT r{};
        bool action() const { return enabled && (kind == Kind::Row || kind == Kind::Button); }
    };

    static constexpr UINT_PTR kUnlockTimer = 1;
    static constexpr UINT kUnlockAfterMs = 40;  // the disabled field is drawn before the key is derived

    std::map<int, TabState> tabs_;
    std::vector<Item> items_;
    HWND pop_ = nullptr, edit_ = nullptr;
    HBRUSH back_ = nullptr;
    int tab_ = 0, focus_ = -1, hover_ = -1, pressed_ = -1, armed_ = -1;
    WPARAM armed_key_ = 0;
    bool dot_ = false, by_hand_ = false, on_key_ = false, busy_ = false, unlock_offered_ = false;
    std::string site_;
    std::wstring error_;
    int width_ = 0, height_ = 0, rows_top_ = 0, rows_shown_ = 0, rows_all_ = 0, scroll_ = 0;
    ULONGLONG closed_at_ = 0;

    bool ask(int tab, sign_in::State& state, std::string& site, const char* word) {
        state = sign_in::State{};
        if (!host.state || !host.state(tab, state, site)) return false;
        const auto it = tabs_.find(tab);
        state.word = word;
        state.shown_here = state.shown_here || (it != tabs_.end() && it->second.shown_here);
        state.unlock_offered = state.unlock_offered || unlock_offered_;
        return true;
    }

    // A list that came by itself goes when the person goes on with the page.
    void close_by_itself(int tab, bool by_tab) {
        if (!pop_ || by_hand_ || tab_ != tab) return;
        close(false);
        if (by_tab) tabs_[tab].tabbed_until = GetTickCount64() + 2000;
    }

    // ----- what is in it -----
    void add(Kind kind, const std::wstring& text, Act act = Act::None, const wchar_t* icon = nullptr) {
        Item item;
        item.kind = kind;
        item.text = text;
        item.act = act;
        item.icon = icon;
        items_.push_back(item);
    }
    void contents(const sign_in::State& state) {
        empty_field();
        items_.clear();
        error_.clear();
        focus_ = hover_ = pressed_ = armed_ = -1;
        scroll_ = 0;
        std::string heading;
        if (!state.vault) {
            heading = "No passwords are saved yet.";
            add(Kind::Note, said(heading));
            items_.back().muted = false;
            add(Kind::Button, said("Set up"), Act::SetUp);
            items_.back().main = true;
        } else {
            if (!state.unlocked) {
                heading = "Unlock your passwords to sign in";
                add(Kind::Heading, said(heading));
                add(Kind::Entry, L"");
                add(Kind::Button, said("Unlock"), Act::Unlock);
                items_.back().main = true;
                items_.back().enabled = false;
                add(Kind::Error, L"");
            } else {
                heading = sign_in::title_for(site_);
                add_logins();
            }
            if (by_hand_) {
                add(Kind::Separator, L"");
                add(Kind::Row, said("Open passwords"), Act::Manage, L"\xE8D7");
                add(Kind::Row, said("Lock"), Act::Lock, L"\xE72E");
                items_.back().enabled = state.unlocked;
            }
        }
        SetWindowTextW(pop_, said(heading).c_str());
        const bool entry = index_of(Kind::Entry) >= 0;
        if (entry && !edit_) {
            edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_PASSWORD, 0, 0, 10, 10, pop_,
                                    nullptr, GetModuleHandleW(nullptr), nullptr);
            SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(host.look().font), FALSE);
            SendMessageW(edit_, 0x1501 /* EM_SETCUEBANNER */, TRUE, reinterpret_cast<LPARAM>(said("Master password").c_str()));
        } else if (!entry && edit_) {
            DestroyWindow(edit_);
            edit_ = nullptr;
        }
        arrange();
    }
    void add_logins() {
        std::vector<sign_in::Row> logins;
        if (host.logins) logins = sign_in::rows(host.logins());
        if (logins.empty()) {
            add(Kind::Note, said(sign_in::nothing_for(site_)));
            items_.back().muted = true;
            return;
        }
        add(Kind::Heading, said(sign_in::title_for(site_)));
        for (const auto& login : logins) {
            const bool unnamed = login.name.empty();
            add(Kind::Row, unnamed ? said("(no username)") : to_wide(login.name), Act::Fill, L"\xE77B");
            items_.back().muted = unnamed;
            items_.back().id = login.id;
            items_.back().scrolls = true;
        }
    }

    // ----- where it is -----
    void arrange() {
        const Look look = host.look();
        const auto px = look.px;
        const int pad = px(12), inner = px(360);
        int y = pad;
        rows_top_ = rows_shown_ = rows_all_ = 0;
        for (size_t i = 0; i < items_.size(); ++i) {
            Item& it = items_[i];
            if (it.kind == Kind::Row && it.scrolls) {
                if (!rows_all_) rows_top_ = y;
                it.r = RECT{pad, rows_top_ + rows_all_, pad + inner, rows_top_ + rows_all_ + px(38)};
                rows_all_ += px(38);
                rows_shown_ = std::min(rows_all_, px(38) * static_cast<int>(sign_in::kRowsShown));
                y = rows_top_ + rows_shown_;
                continue;
            }
            int h = 0;
            switch (it.kind) {
                case Kind::Heading: h = px(14) + wrapped_height(look.head_font, it.text, inner - px(20)); break;
                case Kind::Note: h = px(16) + wrapped_height(look.font, it.text, inner - px(20)); break;
                case Kind::Row: h = px(36); break;
                case Kind::Separator: h = px(9); break;
                case Kind::Error: h = it.text.empty() ? 0 : px(4) + wrapped_height(look.small_font, it.text, inner); break;
                case Kind::Entry: {  // the field and "Unlock" share a line
                    Item& button = items_[i + 1];
                    const int bw = std::max(px(72), text_width(look.font, button.text) + px(26));
                    it.r = RECT{pad, y, pad + inner - bw - px(8), y + px(34)};
                    button.r = RECT{pad + inner - bw, y, pad + inner, y + px(34)};
                    y += px(34);
                    ++i;
                    continue;
                }
                case Kind::Button: {  // "Set up"
                    const int bw = std::max(px(72), text_width(look.font, it.text) + px(26));
                    it.r = RECT{pad + px(10), y, pad + px(10) + bw, y + px(34)};
                    y += px(38);
                    continue;
                }
            }
            it.r = RECT{pad, y, pad + inner, y + h};
            y += h;
        }
        width_ = inner + 2 * pad;
        height_ = y + pad;
        if (edit_) {
            const int at = index_of(Kind::Entry);
            if (at >= 0) {
                const RECT& r = items_[static_cast<size_t>(at)].r;
                const int th = line_height(look.font);
                MoveWindow(edit_, r.left + px(12), r.top + (r.bottom - r.top - th) / 2, r.right - r.left - px(24), th, TRUE);
            }
        }
    }
    void shape() {
        const int radius = host.look().pop_radius;
        SetWindowRgn(pop_, radius > 0 ? CreateRoundRectRgn(0, 0, width_ + 1, height_ + 1, 2 * radius, 2 * radius) : nullptr, TRUE);
    }

    void show(int tab, const sign_in::State& state, const std::string& site, bool by_hand) {
        close(false);
        if (!owner) return;
        tab_ = tab;
        site_ = site;
        by_hand_ = by_hand;
        pop_ = make_window(L"PerowSignInPop", &List::proc, WS_EX_TOOLWINDOW, WS_POPUP | WS_CLIPCHILDREN, owner, this);
        if (!pop_) return;
        contents(state);
        const Look look = host.look();
        RECT key{}, area{};
        on_key_ = host.key_rect && host.key_rect(key);
        GetWindowRect(owner, &area);
        MONITORINFO mi{sizeof(mi)};
        if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &mi)) IntersectRect(&area, &area, &mi.rcWork);
        int x = 0, y = 0;
        if (on_key_) {  // centred under the button
            x = (key.left + key.right - width_) / 2;
            y = key.bottom + look.px(4);
        } else {  // the button has no room: the upper right corner of the page
            const RECT corner = host.page_corner();
            x = corner.right - width_;
            y = corner.top;
        }
        x = std::max<int>(area.left + look.px(8), std::min<int>(x, area.right - look.px(8) - width_));
        shape();
        SetWindowPos(pop_, HWND_TOP, x, y, width_, height_, SWP_SHOWWINDOW | (by_hand ? 0 : SWP_NOACTIVATE));
        tabs_[tab].shown_here = true;
        if (by_hand) {
            SetForegroundWindow(pop_);
            focus_first();
        } else if (state.vault && !state.unlocked) {
            unlock_offered_ = true;
        }
        if (on_key_ && host.repaint_key) host.repaint_key();
    }

    // ----- keyboard -----
    int index_of(Kind kind) const {
        for (size_t i = 0; i < items_.size(); ++i)
            if (items_[i].kind == kind) return static_cast<int>(i);
        return -1;
    }
    std::vector<int> stops() const {
        std::vector<int> out;
        for (size_t i = 0; i < items_.size(); ++i)
            if (items_[i].action() || (items_[i].kind == Kind::Entry && !busy_)) out.push_back(static_cast<int>(i));
        return out;
    }
    void set_focus(int item) {
        focus_ = item;
        if (item < 0 || item >= static_cast<int>(items_.size())) return;
        const bool entry = items_[static_cast<size_t>(item)].kind == Kind::Entry && edit_;
        SetFocus(entry ? edit_ : pop_);
        if (items_[static_cast<size_t>(item)].scrolls) {  // the focused row scrolls into view
            const RECT& r = items_[static_cast<size_t>(item)].r;
            scroll_ = std::min<int>(scroll_, r.top - rows_top_);
            scroll_ = std::max<int>(scroll_, r.bottom - rows_top_ - rows_shown_);
        }
        InvalidateRect(pop_, nullptr, FALSE);
    }
    void focus_first() {
        const auto s = stops();
        if (!s.empty()) set_focus(s.front());
    }
    void move_focus(bool back) {
        const auto s = stops();
        if (s.empty()) return;
        const size_t at = static_cast<size_t>(std::find(s.begin(), s.end(), focus_) - s.begin());
        set_focus(s[sign_in_port::next_stop(at, s.size(), back)]);
    }

    // ----- what is done -----
    void activate(int item) {
        if (item < 0 || item >= static_cast<int>(items_.size()) || !items_[static_cast<size_t>(item)].action()) return;
        const Act act = items_[static_cast<size_t>(item)].act;
        const std::string id = items_[static_cast<size_t>(item)].id;
        if (act == Act::Unlock) { submit_unlock(); return; }
        if (act == Act::Fill) {
            sign_in::State state;
            std::string site;
            const bool front = ask(tab_, state, site, "");  // a list of another tab does nothing
            close(true);
            if (front && host.fill) host.fill(id);
        } else if (act == Act::Lock) {
            close(true);
            if (host.lock) host.lock();
        } else {
            close(false);
            if (host.open_passwords) host.open_passwords();
        }
    }
    // Empties the master password field; what it held is written over first.
    void empty_field() {
        if (!edit_) return;
        const int n = GetWindowTextLengthW(edit_);
        if (n > 0) SetWindowTextW(edit_, std::wstring(static_cast<size_t>(n), L' ').c_str());
        SetWindowTextW(edit_, L"");
        SendMessageW(edit_, EM_EMPTYUNDOBUFFER, 0, 0);
    }
    void enable_unlock(bool on) {
        const int at = index_of(Kind::Entry);
        if (at >= 0) items_[static_cast<size_t>(at) + 1].enabled = on;
        InvalidateRect(pop_, nullptr, FALSE);
    }
    void say_error(const std::wstring& text) {
        const int at = index_of(Kind::Error);
        if (at < 0 || items_[static_cast<size_t>(at)].text == text) return;
        items_[static_cast<size_t>(at)].text = text;
        arrange();
        shape();
        SetWindowPos(pop_, nullptr, 0, 0, width_, height_, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(pop_, nullptr, FALSE);
    }
    // Enter or "Unlock": field and button are disabled while the key is derived.
    void submit_unlock() {
        if (busy_ || !edit_ || GetWindowTextLengthW(edit_) <= 0) return;
        busy_ = true;
        EnableWindow(edit_, FALSE);
        SetFocus(pop_);
        enable_unlock(false);
        UpdateWindow(pop_);
        SetTimer(pop_, kUnlockTimer, kUnlockAfterMs, nullptr);
    }
    void unlock_now() {
        if (!edit_ || !host.unlock) return;
        std::wstring typed(static_cast<size_t>(GetWindowTextLengthW(edit_)) + 1, L'\0');
        typed.resize(static_cast<size_t>(GetWindowTextW(edit_, &typed[0], static_cast<int>(typed.size()))));
        empty_field();
        std::string master = to_utf8(typed);
        if (!typed.empty()) SecureZeroMemory(&typed[0], typed.size() * sizeof(wchar_t));
        HWND pop = pop_;
        const std::string error = host.unlock(master);
        Vault::wipe(master);
        if (pop_ != pop) return;  // the unlock may have changed the window
        busy_ = false;
        sign_in::State state;
        std::string site;
        if (!ask(tab_, state, site, "")) { close(false); return; }
        if (!error.empty() || !state.unlocked) {
            EnableWindow(edit_, TRUE);
            if (!error.empty()) say_error(said(error));
            const int at = index_of(Kind::Entry);
            if (at >= 0) set_focus(at);
            return;
        }
        site_ = site;
        const bool had_keyboard = GetForegroundWindow() == pop_;
        contents(state);
        shape();
        SetWindowPos(pop_, nullptr, 0, 0, width_, height_, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (had_keyboard) focus_first();
        InvalidateRect(pop_, nullptr, TRUE);
        refresh(tab_);
    }

    // ----- mouse and paint -----
    RECT shown_rect(const Item& it) const {
        RECT r = it.r;
        if (it.scrolls) OffsetRect(&r, 0, -scroll_);
        return r;
    }
    int hit(POINT p) const {
        for (size_t i = 0; i < items_.size(); ++i) {
            const Item& it = items_[i];
            if (!it.action()) continue;
            if (it.scrolls && (p.y < rows_top_ || p.y >= rows_top_ + rows_shown_)) continue;
            const RECT r = shown_rect(it);
            if (PtInRect(&r, p)) return static_cast<int>(i);
        }
        return -1;
    }
    void paint(HDC dc, const RECT& rc) {
        const Look look = host.look();
        const Chrome& col = look.col;
        const auto px = look.px;
        fill_rc(dc, rc, col.panel);
        round_box(dc, rc, look.pop_radius, col.panel, col.border, 1, col.panel);
        const bool keyboard = GetForegroundWindow() == pop_;
        for (size_t i = 0; i < items_.size(); ++i) {
            const Item& it = items_[i];
            const RECT r = shown_rect(it);
            const bool focus = keyboard && static_cast<int>(i) == focus_;
            const bool hot = static_cast<int>(i) == hover_;
            const int saved = SaveDC(dc);
            if (it.scrolls) IntersectClipRect(dc, 0, rows_top_, rc.right, rows_top_ + rows_shown_);
            switch (it.kind) {
                case Kind::Heading:
                    draw_wrapped(dc, it.text, RECT{r.left + px(10), r.top + px(10), r.right - px(10), r.bottom}, col.muted, look.head_font);
                    break;
                case Kind::Note:
                    draw_wrapped(dc, it.text, RECT{r.left + px(10), r.top + px(8), r.right - px(10), r.bottom}, it.muted ? col.muted : col.fg,
                                 look.font);
                    break;
                case Kind::Row: {
                    if (focus || (hot && it.enabled))
                        round_box(dc, r, look.radius, hot && it.enabled ? col.card : col.panel, focus ? col.accent : col.card, 1, col.panel);
                    const COLORREF text = !it.enabled || it.muted ? col.muted : col.fg;
                    if (it.icon && look.fluent)
                        draw_text_rc(dc, it.icon, RECT{r.left + px(10), r.top, r.left + px(28), r.bottom}, col.muted, look.icon_font,
                                     DT_CENTER | DT_VCENTER);
                    const RECT tr{r.left + px(38), r.top, r.right - px(10), r.bottom};
                    const HFONT font = look.font;
                    draw_text_rc(dc, sign_in_port::cut_middle(it.text, tr.right - tr.left, [font](const std::wstring& s) { return text_width(font, s); }),
                                 tr, text, font, DT_LEFT | DT_VCENTER);
                    break;
                }
                case Kind::Entry: {
                    const bool typing = edit_ && GetFocus() == edit_;
                    round_box(dc, r, look.radius, col.bg, typing ? col.accent : col.border, typing ? 2 : 1, col.panel);
                    break;
                }
                case Kind::Button:
                    draw_button(dc, look, r, it.text, it.main, it.enabled, hot, focus, col.panel);
                    break;
                case Kind::Error:
                    draw_wrapped(dc, it.text, RECT{r.left, r.top + px(4), r.right, r.bottom}, col.danger, look.small_font);
                    break;
                case Kind::Separator:
                    fill_rc(dc, RECT{r.left, r.top + px(4), r.right, r.top + px(4) + 1}, col.border);
                    break;
            }
            RestoreDC(dc, saved);
        }
        if (rows_all_ > rows_shown_) {  // more rows than room: where the view is
            const int thumb = std::max(px(16), rows_shown_ * rows_shown_ / rows_all_);
            const int top = rows_top_ + (rows_shown_ - thumb) * scroll_ / (rows_all_ - rows_shown_);
            fill_rc(dc, RECT{rc.right - px(8), top, rc.right - px(5), top + thumb}, col.border);
        }
    }

    static LRESULT CALLBACK proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        List* self = self_of<List>(wnd, msg, lp);
        if (!self || self->pop_ != wnd) return DefWindowProcW(wnd, msg, wp, lp);
        return self->on(wnd, msg, wp, lp);
    }
    LRESULT on(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: paint_buffered(wnd, [this](HDC dc, const RECT& rc) { paint(dc, rc); }); return 0;
            case WM_CLOSE: close(true); return 0;
            case WM_ACTIVATE:
                if (LOWORD(wp) == WA_INACTIVE) {  // a click elsewhere
                    if (by_hand_) closed_at_ = GetTickCount64();
                    close(false);
                } else {
                    InvalidateRect(wnd, nullptr, FALSE);
                }
                return 0;
            case WM_MOUSEACTIVATE: {  // a list that came by itself takes the keyboard only for the master password
                const int at = index_of(Kind::Entry);
                POINT p{};
                GetCursorPos(&p);
                ScreenToClient(wnd, &p);
                return at >= 0 && !busy_ && PtInRect(&items_[static_cast<size_t>(at)].r, p) ? MA_ACTIVATE : MA_NOACTIVATE;
            }
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, wnd, 0};
                TrackMouseEvent(&tme);
                const int at = hit(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
                if (at != hover_) {
                    hover_ = at;
                    InvalidateRect(wnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                hover_ = -1;
                InvalidateRect(wnd, nullptr, FALSE);
                return 0;
            case WM_LBUTTONDOWN: {
                const POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                pressed_ = hit(p);
                const int at = index_of(Kind::Entry);
                if (at >= 0 && !busy_ && PtInRect(&items_[static_cast<size_t>(at)].r, p)) {
                    SetForegroundWindow(wnd);
                    set_focus(at);
                }
                return 0;
            }
            case WM_LBUTTONUP: {
                const int at = hit(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}), down = pressed_;
                pressed_ = -1;
                if (at >= 0 && at == down) activate(at);
                return 0;
            }
            case WM_MOUSEWHEEL:
                if (rows_all_ > rows_shown_) {
                    scroll_ = std::clamp(scroll_ - GET_WHEEL_DELTA_WPARAM(wp) * host.look().px(38) / WHEEL_DELTA, 0, rows_all_ - rows_shown_);
                    InvalidateRect(wnd, nullptr, FALSE);
                }
                return 0;
            case WM_COMMAND:
                if (reinterpret_cast<HWND>(lp) != edit_) return 0;
                if (HIWORD(wp) == EN_SETFOCUS) focus_ = index_of(Kind::Entry);
                if (HIWORD(wp) == EN_CHANGE && !busy_) {
                    const bool typed = GetWindowTextLengthW(edit_) > 0;
                    enable_unlock(typed);
                    if (typed) say_error(L"");
                }
                if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) InvalidateRect(wnd, nullptr, FALSE);
                return 0;
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORSTATIC: {
                const Chrome col = host.look().col;
                HDC dc = reinterpret_cast<HDC>(wp);
                SetTextColor(dc, col.fg);
                SetBkColor(dc, col.bg);
                if (back_) DeleteObject(back_);
                back_ = CreateSolidBrush(col.bg);
                return reinterpret_cast<LRESULT>(back_);
            }
            case WM_TIMER:
                if (wp == kUnlockTimer) {
                    KillTimer(wnd, kUnlockTimer);
                    unlock_now();
                }
                return 0;
            case WM_DESTROY:  // with the main window
                empty_field();
                pop_ = edit_ = nullptr;
                return 0;
            default: return DefWindowProcW(wnd, msg, wp, lp);
        }
    }
};

// ==================== THE QUESTION BAR ====================
struct BarHost {
    UserConfig* config = nullptr;
    std::function<Vault*()> vault;
    std::function<void(const std::string&)> toast;
    std::function<void()> open_passwords, relayout;
    std::function<Look()> look;
};

// "Save the password for ... on ...?" under the toolbar. One question at a time; it ends after five minutes, when its
// tab closes, or with an answer.
class Bar {
public:
    BarHost host;
    HWND owner = nullptr;

    int height() const { return shown_ ? host.look().px(38) : 0; }
    void place(int y, int width) {
        if (!wnd_) return;
        if (shown_) MoveWindow(wnd_, 0, y, width, height(), TRUE);
        ShowWindow(wnd_, shown_ ? SW_SHOWNA : SW_HIDE);
        if (shown_) InvalidateRect(wnd_, nullptr, FALSE);
    }
    void hide_window() { if (wnd_) ShowWindow(wnd_, SW_HIDE); }

    // A sign-in was read from tab `tab`: ask, unless the vault already holds it. A new question replaces the old one.
    void ask(int tab, const save_login::Login& login) {
        std::vector<VaultEntry> stored;
        Vault* vault = host.vault();
        if (vault && vault->unlocked()) stored = vault->for_host(login.host);
        const save_login::Offer offer = save_login::offer_for(login, stored);
        Vault::wipe(stored);
        if (offer.kind == save_login::Offer::None) return;
        waiting_.hold(login, offer, now_ms());
        tab_ = tab;
        show();
    }
    // Save or Update, from the bar or the shortcut. false = there is nothing to save.
    bool answer() {
        if (!waiting_.live(now_ms())) {
            hide();
            return false;
        }
        if (!host.config->password_manager_enabled) {
            end();
            host.toast("Password Manager is turned off.");
            return true;
        }
        Vault* vault = host.vault();
        if (vault && vault->unlocked()) {
            const std::string words = save_login_ui::store(*vault, waiting_.login);
            end();
            host.toast(words);
            return true;
        }
        waiting_.wait_for_unlock(now_ms());
        tab_ = 0;  // the login no longer belongs to its tab
        start_timer();
        hide();
        host.open_passwords();
        host.toast("Unlock your passwords to finish saving.");
        return true;
    }
    // After the vault was unlocked or created: the login chosen for saving goes in.
    void vault_opened() {
        if (!waiting_.live(now_ms()) || !waiting_.for_unlock) return;
        Vault* vault = host.vault();
        if (!vault || !vault->unlocked()) return;
        const std::string words = save_login_ui::store(*vault, waiting_.login);
        end();
        host.toast(words);
    }
    void tab_closed(int tab) {
        if (tab == tab_ && !waiting_.empty() && !waiting_.for_unlock) end();
    }

private:
    static constexpr UINT_PTR kLifeTimer = 1;
    save_login_ui::Waiting waiting_;
    HWND wnd_ = nullptr;
    bool shown_ = false;
    int tab_ = 0, hover_ = -1, pressed_ = -1;

    static int64_t now_ms() { return static_cast<int64_t>(GetTickCount64()); }
    void start_timer() { if (wnd_) SetTimer(wnd_, kLifeTimer, static_cast<UINT>(save_login_ui::kLifeMs), nullptr); }
    void end() {
        waiting_.clear();
        hide();
    }
    void hide() {
        if (!shown_) return;
        shown_ = false;
        if (wnd_) ShowWindow(wnd_, SW_HIDE);
        host.relayout();
    }
    void show() {
        if (!wnd_) wnd_ = make_window(L"PerowSaveBar", &Bar::proc, 0, WS_CHILD | WS_CLIPSIBLINGS, owner, this);
        if (!wnd_) return;
        shown_ = true;
        hover_ = pressed_ = -1;
        start_timer();
        host.relayout();
        InvalidateRect(wnd_, nullptr, FALSE);
    }
    // 0 "Save" or "Update", 1 "Never for this site", 2 close.
    std::wstring button_text(int i) const {
        if (i == 2) return L"x";
        if (i == 1) return said("Never for this site");
        return said(waiting_.offer.kind == save_login::Offer::Update ? "Update" : "Save");
    }
    void button_rects(const Look& look, const RECT& rc, RECT (&out)[3]) const {
        const auto px = look.px;
        int right = rc.right - px(8);
        for (int i = 2; i >= 0; --i) {
            const int w = std::max(px(30), text_width(look.font, button_text(i)) + px(22));
            out[i] = RECT{right - w, px(5), right, rc.bottom - px(6)};
            right -= w + px(6);
        }
    }
    int hit(POINT p) const {
        RECT rc{}, b[3];
        GetClientRect(wnd_, &rc);
        button_rects(host.look(), rc, b);
        for (int i = 0; i < 3; ++i)
            if (PtInRect(&b[i], p)) return i;
        return -1;
    }
    void paint(HDC dc, const RECT& rc) {
        const Look look = host.look();
        const auto px = look.px;
        fill_rc(dc, rc, look.col.card);
        fill_rc(dc, RECT{0, rc.bottom - 1, rc.right, rc.bottom}, look.col.border);
        RECT b[3];
        button_rects(look, rc, b);
        const RECT tr{px(8), 0, b[0].left - px(6), rc.bottom - 1};
        const HFONT font = look.head_font;  // a long user name never hides the site
        draw_text_rc(dc, sign_in_port::cut_middle(said(waiting_.offer.text), tr.right - tr.left,
                                                  [font](const std::wstring& s) { return text_width(font, s); }),
                     tr, look.col.fg, font, DT_LEFT | DT_VCENTER);
        for (int i = 0; i < 3; ++i) draw_button(dc, look, b[i], button_text(i), false, true, hover_ == i, false, look.col.card);
    }
    void clicked(int button) {
        if (button == 0) answer();
        else if (button == 1) {
            if (waiting_.live(now_ms())) {
                if (save_login::never_ask(*host.config, waiting_.login.host)) host.config->save();
                else host.toast("This site could not be added to the list.");
            }
            end();
        } else if (button == 2) {
            end();
        }
    }
    static LRESULT CALLBACK proc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        Bar* self = self_of<Bar>(wnd, msg, lp);
        if (!self || self->wnd_ != wnd) return DefWindowProcW(wnd, msg, wp, lp);
        return self->on(wnd, msg, wp, lp);
    }
    LRESULT on(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: paint_buffered(wnd, [this](HDC dc, const RECT& rc) { paint(dc, rc); }); return 0;
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, wnd, 0};
                TrackMouseEvent(&tme);
                const int at = hit(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
                if (at != hover_) {
                    hover_ = at;
                    InvalidateRect(wnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                hover_ = -1;
                InvalidateRect(wnd, nullptr, FALSE);
                return 0;
            case WM_LBUTTONDOWN: pressed_ = hit(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}); return 0;
            case WM_LBUTTONUP: {
                const int at = hit(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}), down = pressed_;
                pressed_ = -1;
                if (at >= 0 && at == down) clicked(at);
                return 0;
            }
            case WM_TIMER:
                if (wp == kLifeTimer) {
                    KillTimer(wnd, kLifeTimer);
                    end();
                }
                return 0;
            case WM_DESTROY:
                waiting_.clear();
                wnd_ = nullptr;
                shown_ = false;
                return 0;
            default: return DefWindowProcW(wnd, msg, wp, lp);
        }
    }
};

// ==================== THE BROWSER WINDOW'S SIDE ====================
// `App` is BrowserApp::Impl: website, logins and rules are the browser's own, asked anew at every call.
template <class App>
class Passwords {
public:
    explicit Passwords(App& app) : app_(app) {}

    int bar_height() const { return app_.is_fullscreen ? 0 : bar_.height(); }
    void place_bar(int y, int width) { bar_.place(y, width); }
    void hide_bar() { bar_.hide_window(); }
    bool translate(MSG& msg) { return list_.translate(msg); }
    void close_list() { list_.close(false); }
    bool key_active() const { return list_.on_key(); }

    // The dot on the key button.
    void draw_dot(HDC dc, const RECT& r) const {
        if (!list_.dot()) return;
        const int d = app_.px(7);
        const int x = r.left + (r.right - r.left - d) * 8 / 10, y = r.top + (r.bottom - r.top - d) * 2 / 10;
        HGDIOBJ pen = SelectObject(dc, GetStockObject(NULL_PEN));
        HGDIOBJ brush = SelectObject(dc, GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc, app_.col.accent);
        Ellipse(dc, x, y, x + d + 1, y + d + 1);
        SelectObject(dc, brush);
        SelectObject(dc, pen);
    }

    // A tab got a view (its first, or a new one after an app page).
    void new_view(WinTab* t) {
        if (t) attached_.erase(t->id);
        attach(t);
    }
    // The watcher and the listener of a tab: never in an isolated or Tor tab, never in a goudp app.
    void attach(WinTab* t) {
        wire();
        if (!t || !t->webview || t->goudp_view || private_tab(t) || !app_.config.password_manager_enabled || attached_.count(t->id)) return;
        std::shared_ptr<bool> ta = t->alive, ia = app_.alive;
        if (add_page_scripts(t->webview.Get(), [this, t, ta, ia](const std::string& name, const std::string& payload) {
                if (*ia && *ta) from_page(t, name, payload);
            }))
            attached_.insert(t->id);
    }
    void committed(WinTab* t) {
        if (t) list_.committed(t->id);
    }
    void tab_selected(WinTab* t) {
        wire();
        if (t) list_.front_changed(t->id);
    }
    void tab_closed(WinTab* t) {
        if (!t) return;
        attached_.erase(t->id);
        list_.tab_closed(t->id);
        bar_.tab_closed(t->id);
    }
    // Locked, unlocked, changed, or the manager switched on or off.
    void vault_changed() {
        wire();
        if (!app_.config.password_manager_enabled) list_.close(false);
        for (auto& t : app_.tabs) attach(t.get());
        bar_.vault_opened();
        if (app_.cur) list_.front_changed(app_.cur->id);
    }
    // The key button: a click on it while the list is open by hand closes it.
    void key_clicked() {
        if (!list_.just_closed()) open();
    }
    // The key button or the shortcut "sign_in".
    void open() {
        wire();
        if (app_.cur) list_.open_by_hand(app_.cur->id);
    }
    // The shortcut "save_password".
    void save_asked() {
        wire();
        if (!bar_.answer()) app_.set_toast(ui_i18n::say("There is no password to save."));
    }

private:
    App& app_;
    List list_;
    Bar bar_;
    std::set<int> attached_;
    bool wired_ = false;

    bool tor_tab(const WinTab* t) const { return t->tor || app_.config.tor_whole_browser; }
    bool private_tab(const WinTab* t) const { return t->isolated || tor_tab(t); }
    // The address of the page shown, never one still loading; "" for a built-in page or an app.
    std::string address(WinTab* t) const {
        if (!t || !t->webview || t->internal_doc || t->pending_internal_doc || t->goudp_view) return {};
        return app_.tab_web_uri(t);
    }
    std::vector<std::pair<std::string, std::string>> logins() {
        std::vector<std::pair<std::string, std::string>> out;
        if (!app_.config.password_manager_enabled || !app_.vault || !app_.vault->unlocked()) return out;
        const std::string uri = address(app_.cur);
        if (uri.rfind("https://", 0) != 0) return out;
        std::vector<VaultEntry> matches = app_.vault->for_host(Vault::normalize_host(uri));
        for (const auto& e : matches) out.emplace_back(e.id, e.username);
        Vault::wipe(matches);
        return out;
    }
    Look look() const {
        Look l;
        l.col = app_.col;
        l.font = app_.menu_font;
        l.small_font = app_.menu_key_font;
        l.head_font = app_.menu_head_font;
        l.icon_font = app_.icon_font;
        l.fluent = app_.icons_fluent;
        const int natural = corners::native_radius(app_.config.corner_style, app_.px(36), app_.corner_px());
        l.radius = std::min(natural, app_.px(8));
        l.pop_radius = std::min(natural, app_.px(12));
        App* app = &app_;
        l.px = [app](int v) { return app->px(v); };
        return l;
    }

    // What comes through the bindings of the tab's two script worlds.
    void from_page(WinTab* t, const std::string& name, const std::string& payload) {
        if (!app_.config.password_manager_enabled || private_tab(t)) return;
        if (name == sign_in_port::kWatchBinding) {
            if (t == app_.cur && payload.size() <= 8) list_.message(t->id, payload);
            return;
        }
        if (name != sign_in_port::kOfferBinding) return;
        const std::string uri = address(t);
        if (!save_login::may_ask(app_.config, uri, t->isolated, tor_tab(t), t->goudp_view)) return;
        save_login::Login login;
        if (save_login::pick(uri, payload, login)) bar_.ask(t->id, login);
        Vault::wipe(login.user);
        Vault::wipe(login.password);
    }

    void wire() {
        if (wired_ || !app_.hwnd) return;
        wired_ = true;
        if (!ui_i18n::ui_language_source()) ui_i18n::ui_language_source() = &app_.config.ui_language;
        App* app = &app_;
        list_.owner = bar_.owner = app_.hwnd;
        ListHost& h = list_.host;
        h.state = [this](int tab, sign_in::State& state, std::string& host) {
            WinTab* t = app_.cur;
            if (!*app_.alive || !app_.config.password_manager_enabled || !app_.vault || !t || t->id != tab) return false;
            const std::string uri = address(t);
            host = Vault::normalize_host(uri);
            state.https = uri.rfind("https://", 0) == 0;
            state.may_ask = save_login::may_ask(app_.config, uri, t->isolated, tor_tab(t), t->goudp_view);
            state.full_screen = app_.is_fullscreen;
            state.vault = app_.vault->exists();
            state.unlocked = app_.vault->unlocked();
            state.logins = static_cast<int>(logins().size());
            return true;
        };
        h.logins = [this] { return logins(); };
        h.unlock = [this](std::string& master) {
            std::string error = "Password Manager is turned off.";
            if (app_.config.password_manager_enabled && app_.vault) error = app_.vault->unlock(master);
            Vault::wipe(master);
            if (!error.empty()) return error;
            bar_.vault_opened();  // a login that waits for the unlock
            app_.reload_password_tabs();
            return error;
        };
        h.fill = [app](const std::string& id) { app->fill_password(app->cur, id); };  // it checks page, vault and website itself
        h.open_passwords = [app] { app->open_tab("perow://passwords/", true); };
        h.lock = [app] { app->handle_vault_message("vault_lock:"); };
        h.focus_page = [app] {
            if (app->cur && app->cur->controller) app->cur->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        };
        h.repaint_key = [app] { InvalidateRect(GetDlgItem(app->hwnd, kIdPasswords), nullptr, TRUE); };
        h.look = [this] { return look(); };
        h.key_rect = [app](RECT& r) {
            HWND key = GetDlgItem(app->hwnd, kIdPasswords);
            return key && IsWindowVisible(key) && GetWindowRect(key, &r) != FALSE;
        };
        h.page_corner = [app] {
            RECT rc{};
            GetClientRect(app->hwnd, &rc);
            POINT p{rc.right, app->is_fullscreen ? 0 : app->tool_y + app->home_bar_h()};
            ClientToScreen(app->hwnd, &p);
            return RECT{p.x, p.y, p.x, p.y};
        };
        BarHost& b = bar_.host;
        b.config = &app_.config;
        b.vault = [app] { return app->vault.get(); };
        b.toast = [app](const std::string& text) { app->set_toast(ui_i18n::say(text)); };
        b.open_passwords = [app] { app->open_tab("perow://passwords/", true); };
        b.relayout = [app] { app->layout(); };
        b.look = [this] { return look(); };
    }
};

}  // namespace win_sign_in
