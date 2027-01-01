#pragma once
// The JavaScript engine of the tests on macOS: JavaScriptCore, a part of macOS, loaded at run time so the test binary
// links nothing extra. On Linux the tests that run a page script load it themselves. By roman a. s. arco.
#if defined(__APPLE__)
#include <dlfcn.h>
#include <string>
#include <vector>

namespace test_js_mac {

// Evaluates the steps in one fresh engine and answers `ask` as text. "(no engine)" when none can be made.
// A script that throws answers "undefined", as the other systems' engines here do.
inline std::string js(const std::vector<std::string>& steps, const std::string& ask) {
    using Create = void* (*)(void*);
    using Release = void (*)(void*);
    using MakeString = void* (*)(const char*);
    using Eval = const void* (*)(void*, void*, void*, void*, int, const void**);
    using ToString = void* (*)(void*, const void*, const void**);
    using MaxSize = std::size_t (*)(void*);
    using ToUtf8 = std::size_t (*)(void*, char*, std::size_t);
    static void* const lib = dlopen("/System/Library/Frameworks/JavaScriptCore.framework/JavaScriptCore", RTLD_NOW);
    if (!lib) return "(no engine)";
    static const auto create = reinterpret_cast<Create>(dlsym(lib, "JSGlobalContextCreate"));
    static const auto release = reinterpret_cast<Release>(dlsym(lib, "JSGlobalContextRelease"));
    static const auto make_string = reinterpret_cast<MakeString>(dlsym(lib, "JSStringCreateWithUTF8CString"));
    static const auto release_string = reinterpret_cast<Release>(dlsym(lib, "JSStringRelease"));
    static const auto eval = reinterpret_cast<Eval>(dlsym(lib, "JSEvaluateScript"));
    static const auto to_string = reinterpret_cast<ToString>(dlsym(lib, "JSValueToStringCopy"));
    static const auto max_size = reinterpret_cast<MaxSize>(dlsym(lib, "JSStringGetMaximumUTF8CStringSize"));
    static const auto to_utf8 = reinterpret_cast<ToUtf8>(dlsym(lib, "JSStringGetUTF8CString"));
    if (!create || !release || !make_string || !release_string || !eval || !to_string || !max_size || !to_utf8) return "(no engine)";
    void* context = create(nullptr);
    if (!context) return "(no engine)";
    const auto run = [&](const std::string& code) -> const void* {
        void* script = make_string(code.c_str());
        const void* error = nullptr;
        const void* value = eval(context, script, nullptr, nullptr, 1, &error);
        release_string(script);
        return error ? nullptr : value;
    };
    for (const std::string& step : steps) run(step);
    std::string out = "undefined";
    if (const void* value = run(ask)) {
        if (void* text = to_string(context, value, nullptr)) {
            std::string buffer(max_size(text), '\0');
            const std::size_t written = to_utf8(text, buffer.data(), buffer.size());  // counts the closing zero
            buffer.resize(written ? written - 1 : 0);
            out = buffer;
            release_string(text);
        }
    }
    release(context);
    return out;
}

}  // namespace test_js_mac
#endif
