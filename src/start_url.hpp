#pragma once
// The address a new window is started with (by roman a. s. arco). Every user of the computer can read the command line of
// a running program (/proc/<pid>/cmdline). So a window that starts another one does not put the address there: it hands it
// over in the environment of that one program, which only the same user can read. The new window takes it out before it
// starts anything, so no other program gets it.

#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>
#if defined(__linux__) || defined(__APPLE__)
#include <sys/wait.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <crt_externs.h>  // _NSGetEnviron: unistd.h does not declare environ there
#endif

namespace horeyeus::start_url {

inline constexpr const char* kVariable = "PEROW_OPEN_URL";
inline constexpr std::size_t kMaxBytes = 100 * 1024;  // a longer address is refused

// What a command line could name as an address: not empty, not an option, not too long for one variable.
inline bool acceptable(const std::string& url) {
    return !url.empty() && url.size() <= kMaxBytes && url[0] != '-' && url.find('\0') == std::string::npos;
}

// Sets the variable of this process, for the program that replaces it (execv). "" removes it.
inline void set_env(const std::string& url) {
#if defined(_WIN32)
    ::_putenv_s(kVariable, url.c_str());
#else
    if (url.empty()) ::unsetenv(kVariable);
    else ::setenv(kVariable, url.c_str(), 1);
#endif
}

// First thing at a start: reads the address and removes the variable. "" when there is none, or none that is acceptable.
inline std::string take_env() {
    const char* value = std::getenv(kVariable);
    const std::string url = value ? value : "";
    set_env("");
    return acceptable(url) ? url : std::string();
}

// The command line goes first: the handed address counts only when it names none.
inline std::string first_address(const std::string& command_line, const std::string& handed) {
    return command_line.empty() ? handed : command_line;
}

#if defined(__linux__) || defined(__APPLE__)
// The environment of a program to start: `base` without the variable, and with `url` in it when there is one.
inline std::vector<std::string> child_environment(const char* const* base, const std::string& url) {
    const std::string front = std::string(kVariable) + "=";
    std::vector<std::string> out;
    for (std::size_t i = 0; base && base[i]; ++i)
        if (std::string(base[i]).rfind(front, 0) != 0) out.emplace_back(base[i]);
    if (!url.empty()) out.push_back(front + url);
    return out;
}

// Starts `exe` detached (double fork, so nothing is left to reap and it outlives this program). `url` goes into its
// environment, never onto its command line. Only async-signal-safe calls run between the forks. False: not started, or
// the address is not acceptable.
inline bool spawn_detached(const std::string& exe, std::vector<std::string> args, const std::string& url) {
    if (!url.empty() && !acceptable(url)) return false;
    if (::access(exe.c_str(), X_OK) != 0) return false;
#if defined(__APPLE__)
    const char* const* own = *_NSGetEnviron();
#else
    const char* const* own = environ;
#endif
    std::vector<std::string> env = child_environment(own, url);
    std::vector<char*> argv, envp;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    for (std::string& e : env) envp.push_back(e.data());
    envp.push_back(nullptr);
    const pid_t child = ::fork();
    if (child < 0) return false;
    if (child == 0) {
        ::setsid();
        const pid_t grand = ::fork();
        if (grand != 0) ::_exit(grand < 0 ? 1 : 0);
        ::execve(exe.c_str(), argv.data(), envp.data());
        ::_exit(127);
    }
    int status = 0;
    if (::waitpid(child, &status, 0) < 0) return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#endif

}  // namespace horeyeus::start_url
