#pragma once
// Windows: Tor for a WebView2 (by roman a. s. arco). The check that a local port really is Tor, and the engine of
// Tor tabs: a WebView2 environment of its own, in the run's temp folder, whose every request goes to that port.
// It is handed out only after a view of it was seen not to reach this computer directly. Fail closed: no engine
// means no view, never the ordinary engine. The tabs' side is win_tor_tabs.hpp.
#if defined(_WIN32)

#include "onion_rule.hpp"
#include "tor_check.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wrl.h>
#include "WebView2.h"

#include <chrono>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace horeyeus::win_tor {

// ==================== THE LOCAL PORT ====================
inline bool winsock_ready() {
    static const bool ok = [] { WSADATA data{}; return ::WSAStartup(MAKEWORD(2, 2), &data) == 0; }();
    return ok;
}

inline bool readable(SOCKET s, int ms) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s, &set);
    timeval wait{ms / 1000, (ms % 1000) * 1000};
    return ::select(0, &set, nullptr, nullptr, &wait) > 0;
}

// A connection to 127.0.0.1:port within `ms`, or INVALID_SOCKET. (Windows tries a refused port for two seconds.)
inline SOCKET connect_local(int port, int ms) {
    if (port <= 0 || port > 65535 || !winsock_ready()) return INVALID_SOCKET;
    const SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return s;
    u_long later = 1;
    ::ioctlsocket(s, FIONBIO, &later);
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = ::htons(static_cast<u_short>(port));
    to.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
    bool up = ::connect(s, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) == 0;
    if (!up && ::WSAGetLastError() == WSAEWOULDBLOCK) {
        fd_set write, failed;
        FD_ZERO(&write);
        FD_ZERO(&failed);
        FD_SET(s, &write);
        FD_SET(s, &failed);
        timeval wait{ms / 1000, (ms % 1000) * 1000};
        up = ::select(0, nullptr, &write, &failed, &wait) > 0 && FD_ISSET(s, &write);
    }
    if (up) return s;
    ::closesocket(s);
    return INVALID_SOCKET;
}

// Sends `ask` and collects the answer until `enough` says so, the other side closes, or `ms` has passed.
inline std::string exchange(int port, const std::string& ask, const std::function<bool(const std::string&)>& enough, int ms) {
    std::string got;
    const SOCKET s = connect_local(port, 300);
    if (s == INVALID_SOCKET) return got;
    if (::send(s, ask.data(), static_cast<int>(ask.size()), 0) == static_cast<int>(ask.size())) {
        const ULONGLONG until = ::GetTickCount64() + static_cast<ULONGLONG>(ms);
        while (!enough(got) && got.size() < 4096 && ::GetTickCount64() < until && readable(s, static_cast<int>(until - ::GetTickCount64()))) {
            char part[512];
            const int n = ::recv(s, part, sizeof(part), 0);
            if (n <= 0) break;
            got.append(part, static_cast<size_t>(n));
        }
    }
    ::closesocket(s);
    return got;
}

// The port answers as a SOCKS5 server.
inline bool answers_socks(int port) {
    return tor_check::greeting_ok(
        exchange(port, tor_check::greeting(), [](const std::string& a) { return a.size() >= 2; }, 1000));
}

// The port answers as a SOCKS5 server and says about itself that it is Tor. Nothing leaves this computer.
inline bool answers_like_tor(int port) {
    if (!answers_socks(port)) return false;
    return tor_check::is_tor_reply(
        exchange(port, tor_check::http_probe(), [](const std::string& a) { return tor_check::is_tor_reply(a); }, 1000));
}

inline TorStatus find(int preferred) { return tor_check::status(preferred, answers_like_tor); }

// ==================== SETTINGS FROM OUTSIDE ====================
// Variables of the WebView2 loader are removed from this process. A machine policy that adds arguments or moves the
// profile of this program's engine cannot be removed: True, and no Tor engine is made.
inline bool engine_overridden() {
    for (const wchar_t* name : {L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", L"WEBVIEW2_USER_DATA_FOLDER",
                                L"WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", L"WEBVIEW2_PIPE_FOR_SCRIPT_DEBUGGER", L"NO_PROXY"})
        ::SetEnvironmentVariableW(name, nullptr);  // NO_PROXY: curl.exe would go past the proxy it is given
    wchar_t path[MAX_PATH] = {};
    ::GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring exe = path;
    exe.erase(0, exe.find_last_of(L'\\') + 1);
    for (const HKEY root : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER})
        for (const wchar_t* key : {L"Software\\Policies\\Microsoft\\Edge\\WebView2\\AdditionalBrowserArguments",
                                   L"Software\\Policies\\Microsoft\\Edge\\WebView2\\UserDataFolder",
                                   L"Software\\Policies\\Microsoft\\Edge\\WebView2\\BrowserExecutableFolder"})
            for (const wchar_t* value : {exe.c_str(), L"*"})
                if (::RegGetValueW(root, key, value, RRF_RT_ANY, nullptr, nullptr, nullptr) == ERROR_SUCCESS) return true;
    return false;
}

// ==================== THE ENGINE ====================
// The options of an engine: its command line; for a Tor engine (`alone`) also no reports sent, and no other process
// joins it. (The SDK's own class needs more of the template library than this file does.)
class Options final : public ICoreWebView2EnvironmentOptions,
                      public ICoreWebView2EnvironmentOptions2,
                      public ICoreWebView2EnvironmentOptions3 {
public:
    explicit Options(std::wstring arguments, bool alone = true) : arguments_(std::move(arguments)), alone_(alone) {}

    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        if (id == __uuidof(IUnknown) || id == __uuidof(ICoreWebView2EnvironmentOptions))
            *out = static_cast<ICoreWebView2EnvironmentOptions*>(this);
        else if (id == __uuidof(ICoreWebView2EnvironmentOptions2)) *out = static_cast<ICoreWebView2EnvironmentOptions2*>(this);
        else if (id == __uuidof(ICoreWebView2EnvironmentOptions3)) *out = static_cast<ICoreWebView2EnvironmentOptions3*>(this);
        else { *out = nullptr; return E_NOINTERFACE; }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return static_cast<ULONG>(::InterlockedIncrement(&held_)); }
    STDMETHODIMP_(ULONG) Release() override {
        const LONG left = ::InterlockedDecrement(&held_);
        if (left == 0) delete this;
        return static_cast<ULONG>(left);
    }

    STDMETHODIMP get_AdditionalBrowserArguments(LPWSTR* value) override { return copy(arguments_, value); }
    STDMETHODIMP put_AdditionalBrowserArguments(LPCWSTR value) override { arguments_ = value ? value : L""; return S_OK; }
    STDMETHODIMP get_Language(LPWSTR* value) override { return copy(language_, value); }
    STDMETHODIMP put_Language(LPCWSTR value) override { language_ = value ? value : L""; return S_OK; }
    STDMETHODIMP get_TargetCompatibleBrowserVersion(LPWSTR* value) override { return copy(version_, value); }
    STDMETHODIMP put_TargetCompatibleBrowserVersion(LPCWSTR value) override { version_ = value ? value : L""; return S_OK; }
    STDMETHODIMP get_AllowSingleSignOnUsingOSPrimaryAccount(BOOL* value) override { return flag(FALSE, value); }
    STDMETHODIMP put_AllowSingleSignOnUsingOSPrimaryAccount(BOOL) override { return S_OK; }  // never
    STDMETHODIMP get_ExclusiveUserDataFolderAccess(BOOL* value) override { return flag(alone_, value); }
    STDMETHODIMP put_ExclusiveUserDataFolderAccess(BOOL) override { return S_OK; }  // always as made
    STDMETHODIMP get_IsCustomCrashReportingEnabled(BOOL* value) override { return flag(alone_, value); }
    STDMETHODIMP put_IsCustomCrashReportingEnabled(BOOL) override { return S_OK; }  // Tor: no crash data is sent

private:
    virtual ~Options() = default;
    static HRESULT flag(BOOL is, BOOL* value) {
        if (!value) return E_POINTER;
        *value = is;
        return S_OK;
    }
    static HRESULT copy(const std::wstring& text, LPWSTR* value) {
        if (!value) return E_POINTER;
        const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        *value = static_cast<LPWSTR>(::CoTaskMemAlloc(bytes));
        if (!*value) return E_OUTOFMEMORY;
        std::memcpy(*value, text.c_str(), bytes);
        return S_OK;
    }
    volatile LONG held_ = 0;
    std::wstring arguments_, language_, version_ = L"120.0.2210.55";  // the oldest engine with what is used here
    const bool alone_;
};

// The engine of the pages that do not go through Tor: as the runtime makes it, but no .onion name is looked up.
inline Microsoft::WRL::ComPtr<ICoreWebView2EnvironmentOptions> direct_options() {
    const std::string args = onion::kResolverRules;
    return Microsoft::WRL::ComPtr<ICoreWebView2EnvironmentOptions>(new Options(std::wstring(args.begin(), args.end()), false));
}

// One per SOCKS port (the port is part of the command line).
class Engines {
public:
    using Ready = std::function<void(ICoreWebView2Environment*)>;  // nullptr: there is no safe engine

    // `folder`: the run's temp folder. `window`, `run_message`: where a std::function<void()>* is posted to.
    void with(int port, const std::wstring& folder, HWND window, UINT run_message, Ready then) {
        std::shared_ptr<Engine>& slot = (*all_)[port];
        if (slot && slot->ready) { then(slot->env.Get()); return; }
        if (slot) { slot->waiting.push_back(std::move(then)); return; }
        slot = std::make_shared<Engine>();
        slot->port = port;
        slot->waiting.push_back(std::move(then));
        start(all_, slot, folder, window, run_message);
    }

    template <class Note>
    void each(const Note& note) const {
        for (const auto& e : *all_)
            if (e.second && e.second->env) note(e.second->env.Get());
    }

private:
    struct Engine {
        int port = 0;
        bool ready = false, done = false;
        Microsoft::WRL::ComPtr<ICoreWebView2Environment> env;
        Microsoft::WRL::ComPtr<ICoreWebView2Controller> check;  // the view of the direct-connection check
        SOCKET canary = INVALID_SOCKET;
        std::vector<Ready> waiting;
    };
    using Map = std::map<int, std::shared_ptr<Engine>>;

    static void finish(const std::shared_ptr<Map>& all, const std::shared_ptr<Engine>& e, bool ok) {
        if (e->done) return;
        e->done = true;
        if (e->check) { e->check->Close(); e->check.Reset(); }
        if (e->canary != INVALID_SOCKET) { ::closesocket(e->canary); e->canary = INVALID_SOCKET; }
        std::vector<Ready> waiting;
        waiting.swap(e->waiting);
        e->ready = ok;
        if (!ok) all->erase(e->port);  // the next Tor tab tries again
        for (const Ready& then : waiting) then(ok ? e->env.Get() : nullptr);
    }

    // A listening socket on this computer that only a direct connection can reach: through the proxy the request
    // goes to Tor, which refuses local addresses.
    static int listen_here(Engine& e) {
        if (!winsock_ready()) return 0;
        e.canary = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (e.canary == INVALID_SOCKET) return 0;
        sockaddr_in here{};
        here.sin_family = AF_INET;
        here.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
        int size = sizeof(here);
        if (::bind(e.canary, reinterpret_cast<const sockaddr*>(&here), sizeof(here)) != 0 || ::listen(e.canary, 4) != 0 ||
            ::getsockname(e.canary, reinterpret_cast<sockaddr*>(&here), &size) != 0)
            return 0;
        return ::ntohs(here.sin_port);
    }

    static void start(const std::shared_ptr<Map>& all, const std::shared_ptr<Engine>& e, const std::wstring& folder, HWND window,
                      UINT run_message) {
        using Microsoft::WRL::Callback;
        using Microsoft::WRL::ComPtr;
        const int here = listen_here(*e);
        if (engine_overridden() || here == 0) { finish(all, e, false); return; }
        const std::string args = tor_check::browser_arguments(e->port);
        const ComPtr<ICoreWebView2EnvironmentOptions> options(new Options(std::wstring(args.begin(), args.end())));
        const std::wstring dir = folder + L"\\tor-" + std::to_wstring(e->port);
        // An engine that never answers: no view after 20 s, never a view of the ordinary engine.
        std::function<void()>* late = new std::function<void()>([all, e] { finish(all, e, false); });
        std::thread([window, run_message, late] {
            std::this_thread::sleep_for(std::chrono::seconds(20));
            if (!::PostMessageW(window, run_message, 0, reinterpret_cast<LPARAM>(late))) delete late;
        }).detach();
        const HRESULT asked = CreateCoreWebView2EnvironmentWithOptions(
            nullptr, dir.c_str(), options.Get(),
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [all, e, here](HRESULT hr, ICoreWebView2Environment* made) -> HRESULT {
                    if (e->done) return S_OK;
                    if (FAILED(hr) || !made) { finish(all, e, false); return S_OK; }
                    e->env = made;
                    verify(all, e, here);
                    return S_OK;
                }).Get());
        if (FAILED(asked)) finish(all, e, false);
    }

    static void verify(const std::shared_ptr<Map>& all, const std::shared_ptr<Engine>& e, int here) {
        using Microsoft::WRL::Callback;
        using Microsoft::WRL::ComPtr;
        ComPtr<ICoreWebView2Environment10> env10;
        ComPtr<ICoreWebView2ControllerOptions> opt;
        if (FAILED(e->env.As(&env10)) || !env10 || FAILED(env10->CreateCoreWebView2ControllerOptions(&opt)) || !opt ||
            FAILED(opt->put_ProfileName(L"perow-tor-check")) || FAILED(opt->put_IsInPrivateModeEnabled(TRUE))) {
            finish(all, e, false);
            return;
        }
        const HRESULT asked = env10->CreateCoreWebView2ControllerWithOptions(
            HWND_MESSAGE, opt.Get(),
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [all, e, here](HRESULT hr, ICoreWebView2Controller* ctrl) -> HRESULT {
                    if (e->done) { if (ctrl) ctrl->Close(); return S_OK; }
                    ComPtr<ICoreWebView2> view;
                    if (FAILED(hr) || !ctrl) { finish(all, e, false); return S_OK; }
                    e->check = ctrl;
                    ctrl->put_IsVisible(FALSE);
                    if (FAILED(ctrl->get_CoreWebView2(&view)) || !view) { finish(all, e, false); return S_OK; }
                    EventRegistrationToken token{};
                    view->add_NavigationCompleted(
                        Callback<ICoreWebView2NavigationCompletedEventHandler>(
                            [all, e](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                                if (!e->done) finish(all, e, !readable(e->canary, 0));
                                return S_OK;
                            }).Get(), &token);
                    const std::wstring local = L"http://127.0.0.1:" + std::to_wstring(here) + L"/";
                    if (FAILED(view->Navigate(local.c_str()))) finish(all, e, false);
                    return S_OK;
                }).Get());
        if (FAILED(asked)) finish(all, e, false);
    }

    std::shared_ptr<Map> all_ = std::make_shared<Map>();
};

} // namespace horeyeus::win_tor

#endif // defined(_WIN32)
