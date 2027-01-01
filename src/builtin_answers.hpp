#pragma once
// What the Windows and macOS ports send into pages on their own: an answer that may run only in a built-in page, and a
// user script in its wrapping. Pure logic, no system headers, so the unit tests run it on every system.

#include "gtk_user_scripts.hpp"  // the parts of it that every system shares

#include <string>

namespace horeyeus::builtin_answers {

// ==================== ANSWERS TO BUILT-IN PAGES ====================
// What the document of a built-in page says it is. WebView2 loads the page from a string ("about:"), WKWebView through
// the browser's own scheme.
inline constexpr const char* kStringPageScheme = "about:";
inline constexpr const char* kOwnPageScheme = "perow:";
#if defined(__APPLE__)
inline constexpr const char* kPageScheme = kOwnPageScheme;
#else
inline constexpr const char* kPageScheme = kStringPageScheme;
#endif

// An answer that holds something of the user runs only in a built-in page: never in a website that has taken the page's
// place in the meantime.
inline std::string only_builtin(const std::string& code, const char* scheme = kPageScheme) {
    return "if(location.protocol==='" + std::string(scheme) + "'){" + code + "}";
}

// One user script as an engine without its own site lists gets it: only in the top frame of a website it is for, and when the page is read unless
// it asks for the start. guard_js() brings the closing bracket of its "if(" with it.
inline std::string injected_script(const gtk_user_scripts::Ready& r) {
    return std::string("(function(){\nif(window!==window.top||(location.protocol!=='http:'&&location.protocol!=='https:'))return;\n") +
           "if(!" + user_scripts::detail::guard_js(r.allow, r.block) + "return;\nvar run=function(){\n" + r.source + "\n};\n" +
           (r.at_start ? "run();" : "if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',run,{once:true});else run();") +
           "\n})();";
}

}  // namespace horeyeus::builtin_answers
