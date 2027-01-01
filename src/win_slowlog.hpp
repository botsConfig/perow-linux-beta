// TEMPORARY measurement: what holds the window's thread. Not for release.
#pragma once
#if defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>
#include <algorithm>
#include <string>
#include <atomic>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <exception>
#include <thread>
#pragma comment(lib, "dbghelp.lib")
namespace w09 {
inline unsigned long long ft(const FILETIME& f) { return (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime; }
inline int since_start() {
    FILETIME c{}, e, k, u, n{};
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    GetSystemTimeAsFileTime(&n);
    return static_cast<int>((ft(n) - ft(c)) / 10000);
}
inline void log(const char* fmt, ...) {
    char line[900];
    va_list a;
    va_start(a, fmt);
    int n = std::snprintf(line, sizeof line, "p%lu t=%d ", GetCurrentProcessId(), since_start());
    n += std::vsnprintf(line + n, sizeof line - n - 2, fmt, a);
    va_end(a);
    if (n > static_cast<int>(sizeof line) - 3) n = static_cast<int>(sizeof line) - 3;
    line[n++] = '\n';
    const HANDLE h = CreateFileW(L"C:\\work\\w09-slow.log", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(h, line, static_cast<DWORD>(n), &w, nullptr);
    CloseHandle(h);
}
inline char* last_page() { static char s[64] = "-"; return s; }
inline void page(const std::string& msg) {
    const size_t n = (std::min<size_t>)((std::min)(msg.find(':'), msg.size()), 40);
    std::snprintf(last_page(), 64, "%.*s", static_cast<int>(n), msg.c_str());
}
inline std::atomic<ULONGLONG>& busy_since() { static std::atomic<ULONGLONG> v{0}; return v; }
struct Span {
    const char* what;
    std::string info;
    ULONGLONG t0 = GetTickCount64();
    Span(const char* w, const std::string& i) : what(w), info(i) {}
    ~Span() {
        const ULONGLONG dt = GetTickCount64() - t0;
        if (dt >= 100) log("span %s %llu ms %.120s", what, dt, info.c_str());
    }
};
struct Scope {
    const MSG& m;
    ULONGLONG t0 = GetTickCount64();
    explicit Scope(const MSG& msg) : m(msg) { cur() = msg.message; wp() = static_cast<unsigned>(msg.wParam); busy_since() = t0; }
    static std::atomic<unsigned>& cur() { static std::atomic<unsigned> v{0}; return v; }
    static std::atomic<unsigned>& wp() { static std::atomic<unsigned> v{0}; return v; }
    ~Scope() {
        busy_since() = 0;
        const ULONGLONG dt = GetTickCount64() - t0;
        if (dt < 200) return;
        wchar_t cls[64] = L"";
        GetClassNameW(m.hwnd, cls, 63);
        log("slow %llu ms msg=0x%04x wp=%u class=%ls page=%s", dt, m.message, static_cast<unsigned>(m.wParam), cls, last_page());
    }
};
// The stack of the window's thread: taken while it is stopped, named after it runs again.
inline void stack(HANDLE thread) {
    DWORD64 pcs[48];
    int n = 0;
    if (SuspendThread(thread) == static_cast<DWORD>(-1)) return;
    CONTEXT c{};
    c.ContextFlags = CONTEXT_FULL;
    if (GetThreadContext(thread, &c)) {
        while (n < 48 && c.Rip) {
            pcs[n++] = c.Rip;
            DWORD64 base = 0;
            const PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
            if (!f) { c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp); c.Rsp += 8; continue; }
            void* data = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
        }
    }
    ResumeThread(thread);
    static const bool symbols = [] {
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        return SymInitialize(GetCurrentProcess(), "C:\\work\\w09-stalls\\build-win\\Release", TRUE) != FALSE;
    }();
    if (!symbols) return;
    SymRefreshModuleList(GetCurrentProcess());
    char text[820] = "";
    size_t at = 0;
    for (int i = 0; i < n && at < 700; ++i) {
        char buf[sizeof(SYMBOL_INFO) + 200] = {};
        SYMBOL_INFO* s = reinterpret_cast<SYMBOL_INFO*>(buf);
        s->SizeOfStruct = sizeof(SYMBOL_INFO);
        s->MaxNameLen = 199;
        IMAGEHLP_MODULE64 mod{};
        mod.SizeOfStruct = sizeof mod;
        const bool m = SymGetModuleInfo64(GetCurrentProcess(), pcs[i], &mod) != FALSE;
        DWORD64 off = 0;
        const bool ok = SymFromAddr(GetCurrentProcess(), pcs[i], &off, s) != FALSE;
        const int put = std::snprintf(text + at, sizeof text - at, " <%s!%.60s", m ? mod.ModuleName : "?", ok ? s->Name : "?");
        if (put <= 0) break;
        at += (std::min<size_t>)(static_cast<size_t>(put), sizeof text - at - 1);
    }
    log("stack%s", text);
}
inline void watch(HWND wnd) {
    static std::atomic<bool> once{false};
    if (once.exchange(true)) return;
    HANDLE thread = nullptr;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
    log("window; priority class 0x%lx", GetPriorityClass(GetCurrentProcess()));
    // One message that runs long, whether the thread pumps meanwhile or not: where is it?
    std::thread([wnd, thread] {
        ULONGLONG seen = 0, next = 700;
        int samples = 0;
        while (IsWindow(wnd)) {
            const ULONGLONG since = busy_since().load(), now = GetTickCount64();
            if (since != seen) { seen = since; next = 700; samples = 0; }
            if (since && now - since >= next && samples < 4) { log("running %llu ms msg=0x%04x", now - since, Scope::cur().load()); stack(thread); ++samples; next += 900; }
            Sleep(50);
        }
    }).detach();
    std::thread([wnd, thread] {
        log("watching");
        while (IsWindow(wnd)) {
            const ULONGLONG t0 = GetTickCount64();
            DWORD_PTR r = 0;
            int samples = 0;
            ULONGLONG next = 1000;
            while (!SendMessageTimeoutW(wnd, WM_NULL, 0, 0, SMTO_NORMAL, 250, &r) && IsWindow(wnd)) {
                if (GetTickCount64() - t0 >= next && samples < 6) { log("no answer"); stack(thread); ++samples; next += next < 3000 ? 1000 : 3000; }
            }
            const ULONGLONG dt = GetTickCount64() - t0;
            if (dt >= 200) log("wait %llu ms msg=0x%04x wp=%u page=%s", dt, Scope::cur().load(), Scope::wp().load(), last_page());
            Sleep(50);
        }
    }).detach();
}
inline bool autoclose() { return GetFileAttributesW(L"C:\\work\\w09-autoclose") != INVALID_FILE_ATTRIBUTES; }
inline void hooks() {
    log("start");
    std::set_terminate([] { log("TERMINATE"); std::abort(); });
    std::atexit([] { log("atexit"); });
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* e) -> LONG { log("CRASHED 0x%lx", e->ExceptionRecord->ExceptionCode); return EXCEPTION_CONTINUE_SEARCH; });
}
}  // namespace w09
#endif
