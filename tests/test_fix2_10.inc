// Tests of fix fix2_10. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/content_scripts.hpp"
#include "../src/user_scripts_api.hpp"
#include "../src/vault.hpp"

// Parts 2 and 3 test what the Linux (GTK) port runs in its pages and how it wraps it. Windows and macOS have neither.
#if defined(__linux__)
#include "../src/gtk_user_scripts.hpp"

#include <dlfcn.h>

namespace test_fix2_10_detail {

// Runs `code` in a fresh JavaScript engine that believes it stands at `protocol`//`host`, then answers `ask` as text.
// Nothing here needs a display. "(no engine)" when JavaScriptCore is not there.
inline std::string run_at(const std::string& protocol, const std::string& host, const std::string& code, const std::string& ask,
                          const std::string& before = "") {
    using New = void* (*)();
    using Eval = void* (*)(void*, const char*, gssize);
    using Text = char* (*)(void*);
    static const auto make = reinterpret_cast<New>(dlsym(RTLD_DEFAULT, "jsc_context_new"));
    static const auto eval = reinterpret_cast<Eval>(dlsym(RTLD_DEFAULT, "jsc_context_evaluate"));
    static const auto text = reinterpret_cast<Text>(dlsym(RTLD_DEFAULT, "jsc_value_to_string"));
    if (!make || !eval || !text) return "(no engine)";
    void* context = make();
    const std::string setup = "var location={protocol:'" + protocol + "',host:'" + host + "'},window=this;";
    for (const std::string& step : {setup, before, code})
        if (void* value = eval(context, step.c_str(), -1)) g_object_unref(value);
    std::string out;
    if (void* value = eval(context, ask.c_str(), -1)) {
        char* s = text(value);
        out = s ? s : "";
        g_free(s);
        g_object_unref(value);
    }
    g_object_unref(context);
    return out;
}

}  // namespace test_fix2_10_detail
#endif

static int run_fix2_10_tests() {
    namespace store = horeyeus::user_scripts;

    // 1: the text of a page is stored only as a user script with a header, never as a bookmarklet.
    {
        const std::string root = test_tmp_path("fix2_10_scripts").string();
        std::string id;
        const std::string header = "// ==UserScript==\n// @name Good\n// @match https://example.org/*\n// ==/UserScript==\n";
        for (const std::string& page : {std::string("// @name Evil\njavascript:alert(1)"), std::string("javascript:alert(1)"),
                                        std::string("\xEF\xBB\xBF  JavaScript:alert(1)"),
                                        "// @name Evil\njavascript:alert(1)\n" + header}) {
            CHECK(store::add(root, page, id, store::Take::HeaderOnly) == store::kNoHeader && id.empty(),
                  "fix2_10: a page's text that begins like a bookmarklet is refused");
        }
        CHECK(store::list(root).empty(), "fix2_10: and nothing of it is stored");
        CHECK(store::add(root, "alert(1)", id, store::Take::HeaderOnly) == store::kNoHeader, "fix2_10: a text without a header is refused");
        CHECK(store::add(root, header + "void 0;", id, store::Take::HeaderOnly).empty() && !id.empty(),
              "fix2_10: a user script with a header is added");
        const std::vector<store::Info> list = store::list(root);
        CHECK(list.size() == 1 && !list[0].script.by_hand && !list[0].script.on, "fix2_10: as a user script, switched off");
        CHECK(store::add(root, "// @name Mine\njavascript:void 0", id).empty(), "fix2_10: the paste field still takes a bookmarklet");
    }

#if defined(__linux__)
    namespace us = horeyeus::gtk_user_scripts;
    using test_fix2_10_detail::run_at;

    // 2: what a bookmarklet's run is made of: never while loading, never by another page's address, never on a PEROW page.
    {
        const std::string code = "window.ran=1";
        const auto start = [&code](bool loading, const std::string& shown) {
            return us::start_script(loading, shown, false, false, false, false, code);
        };
        CHECK(start(true, "https://example.org/").empty(), "fix2_10: nothing is run while a page loads");
        CHECK(start(false, "perow://settings/").empty(), "fix2_10: nothing is run when the shown page is PEROW's");
        CHECK(start(false, "").empty(), "fix2_10: nothing is run before a page has arrived");
        const std::string js = start(false, "https://example.org/");
        CHECK(!js.empty(), "fix2_10: on a website it is run");
        // The address was right when it was asked, the page is another one when the script arrives.
        CHECK(run_at("perow:", "settings", js, "typeof window.ran") == "undefined", "fix2_10: the script itself refuses a PEROW page");
        CHECK(run_at("file:", "", js, "typeof window.ran") == "undefined", "fix2_10: the script itself refuses a local file");
        CHECK(run_at("https:", "example.org", js, "typeof window.ran") == "number", "fix2_10: and runs on https");
        CHECK(run_at("http:", "example.org", js, "typeof window.ran") == "number", "fix2_10: and on http");
        const std::string named = us::start_script(false, "https://example.org/", false, false, false, false,
                                                   "function __pwGenerated(){return 'taken'}");
        CHECK(run_at("perow:", "passwords", named, "__pwGenerated()", "function __pwGenerated(){return 'own'}") == "own",
              "fix2_10: a function of the bookmarklet does not take the place of one of the page");
        // Code that would close the check's block and step out of it is not run at all.
        for (const char* out : {"}\nwindow.ran=1;{", "};window.ran=1;if(1){", "} else { window.ran=1", "*/ window.ran=1 /*", "a{",
                                "`", "'x"}) {
            CHECK(us::start_script(false, "https://example.org/", false, false, false, false, out).empty(),
                  "fix2_10: a code that is not a whole script is never run");
        }
        CHECK(!us::start_script(false, "https://example.org/", false, false, false, false, "var a=/}/;var b='}';// }").empty(),
              "fix2_10: braces in strings, patterns and comments are nothing special");
    }

    // 3: which address counts, and answers that stay on their page.
    {
        using horeyeus::committed_moves;
        CHECK(!committed_moves(false, true), "fix2_10: an address that is still loading is not taken");
        CHECK(committed_moves(true, true) && committed_moves(false, false), "fix2_10: the committed one and a settled one are");

        const std::string say = "window.got='secret'";
        const auto got = [&say](const std::string& protocol, const std::string& host, const std::string& js) {
            return test_fix2_10_detail::run_at(protocol, host, js, "String(window.got)");
        };
        const std::string bank = horeyeus::only_on("https://user@bank.example:8443/a?b#c", say);
        CHECK(got("https:", "bank.example:8443", bank) == "secret", "fix2_10: an answer reaches its website");
        CHECK(got("https:", "evil.example", bank) == "undefined", "fix2_10: and no other one");
        CHECK(got("http:", "bank.example:8443", bank) == "undefined", "fix2_10: not over another scheme");
        CHECK(got("https:", "bank.example", bank) == "undefined", "fix2_10: not at another port");
        CHECK(horeyeus::only_on("", say).empty() && horeyeus::only_on("about:blank", say).empty(), "fix2_10: an address without a host gets nothing");
        CHECK(got("perow:", "passwords", horeyeus::only_internal(say)) == "secret", "fix2_10: a PEROW page is answered");
        CHECK(got("https:", "evil.example", horeyeus::only_internal(say)) == "undefined", "fix2_10: a website is not given PEROW's answers");
        CHECK(got("perow:", "passwords", horeyeus::never_internal(say)) == "undefined", "fix2_10: an extension's code never runs on a PEROW page");
        CHECK(got("https:", "example.org", horeyeus::never_internal(say)) == "secret", "fix2_10: and still on a website");
        CHECK(got("about:", "", horeyeus::only_blank(say)) == "secret" && got("https:", "evil.example", horeyeus::only_blank(say)) == "undefined",
              "fix2_10: a goudp app's messages stay in its own shell");
        // The value of the script stays the value: the browser reads it.
        CHECK(run_at("https:", "example.org", "var v;", "eval(" + horeyeus::ExtensionsManager::js_string_literal(horeyeus::only_web("(function(){return 'seen'})()")) + ")") == "seen",
              "fix2_10: a wrapped script still says what it found");

        // What the browser wraps must stay a whole script, or the feature would silently do nothing.
        CHECK(horeyeus::whole_script(horeyeus::autofill_fill_js("{\"name\":\"A\"}")), "fix2_10: the address fill script is wrapped");
        CHECK(horeyeus::whole_script(horeyeus::build_totp_code_js("1", "123456", 10)), "fix2_10: the 2FA code script is wrapped");
        CHECK(horeyeus::whole_script(horeyeus::build_downloads_update_js({})), "fix2_10: the downloads script is wrapped");
        CHECK(horeyeus::whole_script(horeyeus::home_web_suggest_reply_js("a", {"b"})), "fix2_10: the suggestions script is wrapped");
        horeyeus::HoreyeusExtension ext;
        ext.id = "x";
        ext.js_code = "document.title='x' // }";
        CHECK(horeyeus::whole_script(horeyeus::ExtensionsManager::build_live_apply_script(ext)) &&
                  horeyeus::whole_script(horeyeus::ExtensionsManager::build_live_remove_script(ext.id)),
              "fix2_10: the extension scripts are wrapped");
    }
#endif
    return 0;
}
