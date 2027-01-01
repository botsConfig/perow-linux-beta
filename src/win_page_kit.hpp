// What the page tools of the Windows port share (by roman a. s. arco): scripts in a world of the browser's own, and a
// short wait. Included inside the anonymous namespace of browser_ui_windows.cpp (needs to_wide, to_utf8 and the JSON
// reader of passkeys.hpp). UI thread only.
#pragma once

// ==================== A SHORT WAIT ====================
std::map<UINT_PTR, std::function<void()>>& kit_timers() {
    static std::map<UINT_PTR, std::function<void()>> waiting;
    return waiting;
}
void CALLBACK kit_timer_proc(HWND, UINT, UINT_PTR id, DWORD) {
    KillTimer(nullptr, id);
    const auto it = kit_timers().find(id);
    if (it == kit_timers().end()) return;
    const std::function<void()> fn = std::move(it->second);
    kit_timers().erase(it);
    fn();
}
// Runs `fn` once after `ms`. The id cancels it. What `fn` captures has to check for itself that it still lives.
UINT_PTR kit_later(UINT ms, std::function<void()> fn) {
    const UINT_PTR id = SetTimer(nullptr, 0, ms, kit_timer_proc);
    if (id) kit_timers()[id] = std::move(fn);
    return id;
}
void kit_cancel(UINT_PTR& id) {
    if (!id) return;
    KillTimer(nullptr, id);
    kit_timers().erase(id);
    id = 0;
}

// ==================== SCRIPTS IN A WORLD OF THE BROWSER'S OWN ====================
// The DevTools protocol makes an isolated world in the page's main frame: the scripts see the document, and the page's own
// scripts can neither reach what they keep nor change the built-in functions they use. (Linux: a named script world.)
class WorldScripts {
public:
    using Done = std::function<void(bool has, std::string)>;  // has: the script answered with a string

    // `wait`: the script returns a promise and `done` comes when it is settled (never again for a new document).
    void run(ICoreWebView2* view, const std::string& world, const std::string& js, Done done, bool wait = false) {
        if (!view) { if (done) done(false, {}); return; }
        const Key key{view, world};
        const auto found = worlds->find(key);
        if (found == worlds->end()) { make(view, key, js, std::move(done), wait); return; }
        std::shared_ptr<Map> map = worlds;
        ComPtr<ICoreWebView2> held = view;
        evaluate(view, found->second, js, wait, [map, held, key, js, done, wait](bool alive_world, bool has, std::string text) {
            if (alive_world) { if (done) done(has, std::move(text)); return; }
            map->erase(key);  // the document it belonged to is gone
            if (wait) { if (done) done(false, {}); }
            else make_in(map, held.Get(), key, js, done, false);
        });
    }
    // One call of the DevTools protocol; `done` always comes, with the reply when it worked.
    static void cdp(ICoreWebView2* view, const wchar_t* method, const std::string& params,
                     std::function<void(bool, const passkeys::Json&)> done) {
        const HRESULT started = view->CallDevToolsProtocolMethod(
            method, to_wide(params).c_str(),
            Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>([done](HRESULT hr, LPCWSTR json) -> HRESULT {
                passkeys::Json reply;
                const bool ok = SUCCEEDED(hr) && json && passkeys::json_parse(to_utf8(json), reply, 64);
                done(ok, reply);
                return S_OK;
            }).Get());
        if (FAILED(started)) done(false, passkeys::Json());
    }
    // A new document, or the view goes away: its worlds are gone.
    void forget(ICoreWebView2* view) {
        for (auto it = worlds->begin(); it != worlds->end();)
            it = it->first.first == view ? worlds->erase(it) : std::next(it);
    }

private:
    using Key = std::pair<ICoreWebView2*, std::string>;
    using Map = std::map<Key, int>;
    std::shared_ptr<Map> worlds = std::make_shared<Map>();

    static void evaluate(ICoreWebView2* view, int context, const std::string& js, bool wait,
                         std::function<void(bool, bool, std::string)> done) {
        const std::string params = "{\"expression\":" + passkeys::json_quote(js) + ",\"contextId\":" + std::to_string(context) +
                                   ",\"returnByValue\":true,\"awaitPromise\":" + (wait ? "true" : "false") + "}";
        cdp(view, L"Runtime.evaluate", params, [done](bool ok, const passkeys::Json& reply) {
            if (!ok) { done(false, false, {}); return; }
            const passkeys::Json* result = reply.find("result");
            const passkeys::Json* value = result ? result->find("value") : nullptr;
            const bool has = !reply.find("exceptionDetails") && value && value->is_string();
            done(true, has, has ? value->string : std::string());
        });
    }
    void make(ICoreWebView2* view, const Key& key, const std::string& js, Done done, bool wait) {
        make_in(worlds, view, key, js, std::move(done), wait);
    }
    static void make_in(std::shared_ptr<Map> map, ICoreWebView2* view, const Key& key, const std::string& js, Done done, bool wait) {
        ComPtr<ICoreWebView2> held = view;
        cdp(view, L"Page.getFrameTree", "{}", [map, held, key, js, done, wait](bool ok, const passkeys::Json& tree) {
            const passkeys::Json* root = ok ? tree.find("frameTree") : nullptr;
            const passkeys::Json* frame = root ? root->find("frame") : nullptr;
            const std::string id = frame ? frame->get_string("id") : std::string();
            if (id.empty()) { if (done) done(false, {}); return; }
            const std::string params = "{\"frameId\":" + passkeys::json_quote(id) + ",\"worldName\":" + passkeys::json_quote(key.second) + "}";
            cdp(held.Get(), L"Page.createIsolatedWorld", params, [map, held, key, js, done, wait](bool made, const passkeys::Json& reply) {
                const int context = made ? static_cast<int>(reply.get_number("executionContextId", 0)) : 0;
                if (context <= 0) { if (done) done(false, {}); return; }
                (*map)[key] = context;
                evaluate(held.Get(), context, js, wait, [done](bool, bool has, std::string text) {
                    if (done) done(has, std::move(text));
                });
            });
        });
    }
};

// ==================== THE TOOLS' OWN SMALL WINDOWS ====================
// A window class whose procedure gets the pointer given to CreateWindowExW in GWLP_USERDATA.
void kit_register(const wchar_t* name, WNDPROC proc) {
    WNDCLASSW wc{};
    if (GetClassInfoW(GetModuleHandleW(nullptr), name, &wc)) return;
    wc = WNDCLASSW{};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = name;
    RegisterClassW(&wc);
}

// Paints off-screen and copies at once: no flicker.
struct KitPaint {
    HWND wnd;
    PAINTSTRUCT ps{};
    HDC screen, dc;
    HBITMAP bitmap;
    HGDIOBJ old;
    RECT rc{};
    explicit KitPaint(HWND h) : wnd(h) {
        screen = BeginPaint(h, &ps);
        GetClientRect(h, &rc);
        dc = CreateCompatibleDC(screen);
        bitmap = CreateCompatibleBitmap(screen, std::max<LONG>(1, rc.right), std::max<LONG>(1, rc.bottom));
        old = SelectObject(dc, bitmap);
    }
    ~KitPaint() {
        BitBlt(screen, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
        EndPaint(wnd, &ps);
    }
    KitPaint(const KitPaint&) = delete;
    KitPaint& operator=(const KitPaint&) = delete;
};

int kit_text_width(HWND h, HFONT font, const std::wstring& text) {
    HDC dc = GetDC(h);
    if (!dc) return 0;
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, old);
    ReleaseDC(h, dc);
    return size.cx;
}

// The system's tooltips over parts of a window. The browser does not link comctl32, so its start-up call is looked up.
class KitTips {
public:
    void set(HWND owner, const std::vector<std::pair<RECT, std::wstring>>& areas) {
        close();
        using Init = BOOL(WINAPI*)(const INITCOMMONCONTROLSEX*);
        static const Init init = []() {
            const HMODULE lib = LoadLibraryW(L"comctl32.dll");
            return lib ? reinterpret_cast<Init>(reinterpret_cast<void*>(GetProcAddress(lib, "InitCommonControlsEx"))) : nullptr;
        }();
        const INITCOMMONCONTROLSEX which{sizeof(INITCOMMONCONTROLSEX), ICC_WIN95_CLASSES};
        if (!init || !init(&which)) return;
        tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0,
                              owner, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!tip) return;
        SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, 420);
        UINT_PTR id = 1;
        for (const auto& a : areas) {
            if (a.second.empty()) continue;
            TOOLINFOW info{};
            info.cbSize = TTTOOLINFOW_V2_SIZE;
            info.uFlags = TTF_SUBCLASS;
            info.hwnd = owner;
            info.uId = id++;
            info.rect = a.first;
            info.lpszText = const_cast<LPWSTR>(a.second.c_str());  // copied by the control
            SendMessageW(tip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        }
    }
    void close() {
        if (tip && IsWindow(tip)) DestroyWindow(tip);
        tip = nullptr;
    }
private:
    HWND tip = nullptr;
};
