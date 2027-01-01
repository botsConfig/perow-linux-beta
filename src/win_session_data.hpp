#pragma once
// Windows: the temp folder of a run holds the engine's whole profile (history, cookies, sign-ins, cache), and the
// engine's processes keep those files open until they end. So at exit they are noted, waited for, and only then is the
// folder deleted. What a killed run left behind goes at a later start, on a thread of its own.
#if defined(_WIN32)

#include "legacy_names.hpp"
#include "session_dirs.hpp"

#include <windows.h>
#include <tlhelp32.h>

#include <cwchar>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace horeyeus::win_session {

// Paths of the engine's profile can be longer than MAX_PATH.
inline std::filesystem::path long_path(const std::filesystem::path& path) {
    const std::wstring& text = path.native();
    if (text.rfind(L"\\\\", 0) == 0 || !path.is_absolute()) return path;
    std::filesystem::path plain = path.lexically_normal();
    return std::filesystem::path(L"\\\\?\\" + plain.make_preferred().native());
}

inline unsigned long long ticks(const FILETIME& t) {
    return (static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

inline unsigned long long made_at(const std::filesystem::path& folder) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    return ::GetFileAttributesExW(folder.c_str(), GetFileExInfoStandard, &data) ? ticks(data.ftCreationTime) : 0;
}

// perow.exe, its older name, or the name this program has.
inline bool is_browser_program(const wchar_t* path) {
    const auto base = [](const wchar_t* full) {
        const wchar_t* slash = std::wcsrchr(full, L'\\');
        return slash ? slash + 1 : full;
    };
    const wchar_t* name = base(path);
    for (const char* known : horeyeus::kBrowserNames) {
        const std::wstring wide(known, known + std::char_traits<char>::length(known));
        if (::_wcsicmp(name, wide.c_str()) == 0) return true;
    }
    wchar_t own[MAX_PATH] = {};
    const DWORD n = ::GetModuleFileNameW(nullptr, own, MAX_PATH);
    return n > 0 && n < MAX_PATH && ::_wcsicmp(name, base(own)) == 0;
}

inline session_dirs::Owner owner_of(long long pid) {
    session_dirs::Owner owner;
    const DWORD id = static_cast<DWORD>(pid);
    const HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, id);
    if (process) {
        owner.running = ::WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
        FILETIME created{}, ended{}, kernel{}, user{};
        if (::GetProcessTimes(process, &created, &ended, &kernel, &user)) owner.started = ticks(created);
        wchar_t image[1024] = {};
        DWORD size = 1023;
        if (::QueryFullProcessImageNameW(process, 0, image, &size)) owner.browser = is_browser_program(image);
        ::CloseHandle(process);
        return owner;
    }
    if (::GetLastError() == ERROR_INVALID_PARAMETER) return owner;  // no such process
    // It cannot be opened (another user's): the process list still names its program.
    owner.running = true;
    const HANDLE list = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return owner;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL more = ::Process32FirstW(list, &entry); more; more = ::Process32NextW(list, &entry))
        if (entry.th32ProcessID == id) { owner.browser = is_browser_program(entry.szExeFile); break; }
    ::CloseHandle(list);
    return owner;
}

// At start: the folders of earlier runs that are over. A folder still locked is left for the next start, and the
// start of this window does not wait.
inline void start_sweep() {
    std::error_code ec;
    const std::filesystem::path temp = std::filesystem::temp_directory_path(ec);
    if (ec) return;
    try {
        std::thread([temp] {
            ::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            try {
                constexpr unsigned long long kTwoSeconds = 20'000'000;  // FILETIME counts 100 ns
                session_dirs::sweep(long_path(temp), owner_of, made_at, kTwoSeconds);
            } catch (...) {}  // the next start tries again
        }).detach();
    } catch (...) {}
}

// This run's own folder, after the engine has ended. Retried: a virus scanner can hold a file for a moment.
inline void remove_session(const std::string& session_dir, DWORD within_ms = 2500) {
    if (session_dir.empty()) return;
    const std::filesystem::path folder(session_dir);
    if (session_dirs::session_dir_pid(folder.filename().string()) != static_cast<long long>(::GetCurrentProcessId())) return;
    const ULONGLONG until = ::GetTickCount64() + within_ms;
    while (!session_dirs::remove_tree(long_path(folder)) && ::GetTickCount64() < until) ::Sleep(100);
}

// The processes of this run's own engine, held from the time they are known to be it: their numbers cannot be given to
// another program while the handles are open.
class Engine {
public:
    Engine() = default;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    ~Engine() { for (const auto& p : processes_) ::CloseHandle(p.second); }

    void add(DWORD pid) {
        if (pid == 0 || pid == ::GetCurrentProcessId()) return;
        for (const auto& p : processes_) if (p.first == pid) return;
        if (const HANDLE h = ::OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid)) processes_.emplace_back(pid, h);
    }

    // Waits for them to end, with messages flowing (the engine's answers to Close() come that way). What still runs
    // after `within_ms` is ended: only these processes, all of this folder's engine.
    void wait(DWORD within_ms) {
        const ULONGLONG until = ::GetTickCount64() + within_ms;
        std::optional<int> quit;
        for (;;) {
            std::erase_if(processes_, [](const std::pair<DWORD, HANDLE>& p) {
                if (::WaitForSingleObject(p.second, 0) == WAIT_TIMEOUT) return false;
                ::CloseHandle(p.second);
                return true;
            });
            if (processes_.empty() || ::GetTickCount64() >= until) break;
            MSG msg{};
            while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) { quit = static_cast<int>(msg.wParam); continue; }
                ::TranslateMessage(&msg);
                ::DispatchMessageW(&msg);
            }
            ::MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
        }
        for (const auto& p : processes_) {
            ::TerminateProcess(p.second, 0);
            ::WaitForSingleObject(p.second, 500);
            ::CloseHandle(p.second);
        }
        processes_.clear();
        if (quit) ::PostQuitMessage(*quit);
    }

private:
    std::vector<std::pair<DWORD, HANDLE>> processes_;
};

inline Engine& engine() {
    static Engine instance;
    return instance;
}

} // namespace horeyeus::win_session

#endif // defined(_WIN32)
