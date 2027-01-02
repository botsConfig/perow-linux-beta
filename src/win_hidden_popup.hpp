// A popup of the page engine that was hidden but kept the keyboard: WebView2's own find bar is a window of the engine's
// process, owned by the browser window, and Esc or its close button only hide it. It stays the foreground window, so every
// key goes to a window nobody sees until the page is clicked.
#pragma once
#include <windows.h>

#include <functional>
#include <utility>

namespace horeyeus::win_hidden_popup {

inline std::function<void(HWND)> g_restore;  // gets the owner that should have the keyboard again

inline void CALLBACK on_hide(HWINEVENTHOOK, DWORD, HWND popup, LONG object, LONG child, DWORD, DWORD) {
    if (object != OBJID_WINDOW || child != CHILDID_SELF || !popup || popup != GetForegroundWindow() || IsWindowVisible(popup)) return;
    const HWND owner = GetWindow(popup, GW_OWNER);
    DWORD process = 0;
    if (owner) GetWindowThreadProcessId(owner, &process);
    if (process == GetCurrentProcessId() && g_restore) g_restore(owner);
}

// Watches for such popups of other processes while it lives; the calls come through this thread's message loop.
class Watch {
public:
    explicit Watch(std::function<void(HWND)> restore) {
        g_restore = std::move(restore);
        hook_ = SetWinEventHook(EVENT_OBJECT_HIDE, EVENT_OBJECT_HIDE, nullptr, on_hide, 0, 0,
                                WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    }
    ~Watch() {
        if (hook_) UnhookWinEvent(hook_);
        g_restore = nullptr;
    }
    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;

private:
    HWINEVENTHOOK hook_ = nullptr;
};

}  // namespace horeyeus::win_hidden_popup
