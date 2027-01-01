#pragma once
// The JavaScript engine of the tests on Windows: Chakra, a part of Windows. On Linux the tests that run a page script
// load JavaScriptCore themselves. By roman a. s. arco.
#if defined(_WIN32)
#include <string>
#include <vector>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef USE_EDGEMODE_JSRT
#define USE_EDGEMODE_JSRT
#endif
#include <jsrt.h>
#pragma comment(lib, "chakrart.lib")

namespace test_js_win {

inline std::wstring wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

// Runs one script and answers its value as text. A script that throws answers "undefined", as JavaScriptCore does.
inline std::string run(const std::string& code) {
    JsValueRef value = JS_INVALID_REFERENCE, text = JS_INVALID_REFERENCE;
    if (JsRunScript(wide(code).c_str(), JS_SOURCE_CONTEXT_NONE, L"", &value) != JsNoError) {
        JsValueRef error = JS_INVALID_REFERENCE;
        JsGetAndClearException(&error);
        return "undefined";
    }
    const wchar_t* chars = nullptr;
    size_t length = 0;
    if (JsConvertValueToString(value, &text) != JsNoError || JsStringToPointer(text, &chars, &length) != JsNoError) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, chars, static_cast<int>(length), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, chars, static_cast<int>(length), out.data(), n, nullptr, nullptr);
    return out;
}

// Evaluates the steps in one fresh engine and answers `ask` as text. "(no engine)" when none can be made.
inline std::string js(const std::vector<std::string>& steps, const std::string& ask) {
    JsRuntimeHandle runtime = JS_INVALID_RUNTIME_HANDLE;
    if (JsCreateRuntime(JsRuntimeAttributeNone, nullptr, &runtime) != JsNoError) return "(no engine)";
    JsContextRef context = JS_INVALID_REFERENCE;
    std::string out = "(no engine)";
    if (JsCreateContext(runtime, &context) == JsNoError && JsSetCurrentContext(context) == JsNoError) {
        for (const std::string& step : steps) run(step);
        out = run(ask);
        JsSetCurrentContext(JS_INVALID_REFERENCE);
    }
    JsDisposeRuntime(runtime);
    return out;
}

}  // namespace test_js_win
#endif
