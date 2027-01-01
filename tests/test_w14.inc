// Tests of the faults of the first test round on Windows that have rules of their own. Included by
// tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/builtin_pages.hpp"
#include "../src/onion_rule.hpp"
#include "../src/page_store.hpp"
#include "../src/port_common.hpp"
#include "../src/ui_gaps.hpp"
#include "../src/profiles.hpp"
#include "../src/web_suggest.hpp"
#include "test_js_mac.hpp"
#include "test_js_win.hpp"
#if !defined(_WIN32)
#include <dlfcn.h>
#endif

namespace test_w14_detail {

// Runs the steps in one fresh JavaScript engine and answers `ask` as text. "(no engine)" without one.
inline std::string js(const std::vector<std::string>& steps, const std::string& ask) {
#if defined(_WIN32)
    return test_js_win::js(steps, ask);
#elif defined(__APPLE__)
    return test_js_mac::js(steps, ask);
#else
    using New = void* (*)();
    using Eval = void* (*)(void*, const char*, gssize);
    using Text = char* (*)(void*);
    static const auto make = reinterpret_cast<New>(dlsym(RTLD_DEFAULT, "jsc_context_new"));
    static const auto eval = reinterpret_cast<Eval>(dlsym(RTLD_DEFAULT, "jsc_context_evaluate"));
    static const auto text = reinterpret_cast<Text>(dlsym(RTLD_DEFAULT, "jsc_value_to_string"));
    if (!make || !eval || !text) return "(no engine)";
    void* context = make();
    for (const std::string& step : steps)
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
#endif
}

// A page loaded from a string: no sessionStorage, replaceState refuses, messages go to `sent`.
inline const char* bare_window() {
    return "var sent=[];var window=this;window.chrome={webview:{postMessage:function(m){sent.push(String(m));}}};"
           "window.history={replaceState:function(){throw new Error('SecurityError');}};"
           "Object.defineProperty(window,'sessionStorage',{configurable:true,get:function(){throw new Error('SecurityError');}});";
}

inline std::string unwrapped(const std::string& script) {
    const std::string open = "<script>", close = "</script>";
    return script.substr(open.size(), script.size() - open.size() - close.size());
}

}  // namespace test_w14_detail

static int run_w14_tests() {
    std::error_code ec;
    // ---- a profile that was created can be opened ----
    {
        namespace pf = horeyeus::profiles;
        const fs::path base = test_tmp_path("horeyeus_test_w14_profiles");
        fs::remove_all(base, ec);
        fs::create_directories(base, ec);
        std::string id;
        CHECK(pf::create(base.string(), "Work", id).empty() && pf::valid_id(id), "w14: a profile is created");
#if defined(__linux__) || defined(_WIN32)
        CHECK(pf::exists(base.string(), id), "w14: and the program started for it finds it");
#endif
        CHECK(!pf::exists(base.string(), "p0000000000") && !pf::exists(base.string(), ".."),
              "w14: one that is not there stays refused");
        fs::remove_all(base, ec);
    }

    // ---- a built-in page that is drawn again is where the user left it ----
    {
        namespace ps = horeyeus::page_store;
        namespace t = test_w14_detail;
        CHECK(ps::page_of("perow://settings/?tab=privacy") == "settings" && ps::page_of("perow://sessions") == "sessions" &&
                  ps::page_of("perow://") == "home" && ps::page_of("https://example.org/").empty(),
              "w14: one store for each built-in page");
        std::map<std::string, std::string> store;
        CHECK(!ps::keep(store, "cfg_popups:1") && ps::keep(store, "page-store:settings:{\"a\":\"1\"}") && store.size() == 1,
              "w14: only the store's own message is taken");
        ps::keep(store, "page-store:../x:{}");
        ps::keep(store, "page-store:reading:" + std::string("{") + std::string(ps::kMaxBytes, 'a'));
        CHECK(store.size() == 1, "w14: a wrong page name or too much is not kept");
        CHECK(ps::script(store, "https://example.org/", "@internal:k:").empty(), "w14: no script for a website");

        const std::string first = t::unwrapped(ps::script({}, "perow://settings/", "@internal:k:"));
        const std::string got = t::js({t::bare_window(), first, "window.sessionStorage.setItem('hy_sec','{\"q\":\"</x>\"}');"},
                                      "sent[sent.length-1]");
        if (got != "(no engine)") {
            CHECK(got.rfind("@internal:k:page-store:settings:{", 0) == 0, "w14: what the page writes down goes to the browser");
            std::map<std::string, std::string> kept;
            ps::keep(kept, got.substr(std::string("@internal:k:").size()));
            const std::string again = t::unwrapped(ps::script(kept, "perow://settings/?tab=privacy", "@internal:k:"));
            CHECK(again.find("</x>") == std::string::npos &&
                      t::js({t::bare_window(), again}, "window.sessionStorage.getItem('hy_sec')") == "{\"q\":\"</x>\"}",
                  "w14: the next drawing reads it back, and it cannot end the script");
            const std::string asked = t::js({t::bare_window(), first, "window.history.replaceState(null,'','?show=Work');"},
                                            "sent[sent.length-1]");
            std::map<std::string, std::string> shown;
            ps::keep(shown, asked.substr(std::string("@internal:k:").size()));
            CHECK(t::js({t::bare_window(), t::unwrapped(ps::script(shown, "perow://settings/", "@internal:k:"))},
                        "window.__pageQuery") == "?show=Work",
                  "w14: a refused ?query is there at the next drawing");
        }

        horeyeus::UserConfig cfg;
        const std::string page = horeyeus::build_settings_page_html(cfg, horeyeus::ExtensionsManager(), "general");
        CHECK(page.find("q:f?f.value:''") != std::string::npos && page.find("filterSettings(o.q)") != std::string::npos,
              "w14: Settings keeps what was searched for across a redraw");
    }

    // ---- a .onion address goes over Tor or not at all ----
    {
        namespace on = horeyeus::onion;
        for (const char* url : {"http://abc.onion/", "HTTPS://Sub.ABC.ONION:8080/a?b#c", "http://abc.onion./x",
                                "ws://user:pw@abc.onion", "http://abc.on%69on/", "http://abc%2Eonion/", "http://abc\xE3\x80\x82onion/",
                                "https://abc.onion?q=1"})
            CHECK(on::is_onion_url(url) && on::blocked(url, false) && !on::blocked(url, true), std::string("w14: onion ") + url);
        for (const char* url : {"https://example.org/abc.onion", "https://abc.onion.example.org/", "https://example.org/?u=http://abc.onion",
                                "http://abc.onion@example.org/", "https://onion.org/", "https://abconion/", "http://[::1]/",
                                "perow://tor-blocked/", "abc.onion is a search", ""})
            CHECK(!on::blocked(url, false), std::string("w14: not onion ") + url);
        std::vector<std::string> found;
        CHECK(!horeyeus::ai::system_lookup("abc.onion", found) && found.empty(), "w14: the browser's own look-up refuses the name");
        horeyeus::UserConfig cfg;
        cfg.web_suggestions_enabled = true;
        CHECK(!horeyeus::web_suggest_wanted(cfg, "abc.onion mirror"), "w14: such a name is not sent to the search company");
        const std::string held = horeyeus::build_tor_blocked_page_html(cfg, false);
        CHECK(held.find("post('tor_direct')") == std::string::npos && held.find("post('tor_retry')") != std::string::npos,
              "w14: its blocked page offers Tor only");
    }

    // ---- the toast and the size of a finished download ----
    {
        namespace g = horeyeus::ui_gaps;
        for (const char* name : {"tool.exe", "setup.MSI", "a.reg", "x.vbs", "run.sh", "C:\\dl\\tool.exe"})
            CHECK(!g::download_openable(name) && std::string(g::finished_download_action(name)) == "Show in folder",
                  std::string("w14: the toast offers no Open for ") + name);
        CHECK(std::string(g::finished_download_action("notes.txt")) == "Open" && std::string(g::finished_download_action("a.zip")) == "Open",
              "w14: an ordinary file still gets Open");
        const fs::path file = test_tmp_path("horeyeus_test_w14_download.bin");
        std::ofstream(file, std::ios::binary | std::ios::trunc) << std::string(2048, 'a');
        CHECK(horeyeus::port::finished_download_bytes(horeyeus::UserConfig::path_to_utf8(file), 0) == 2048,
              "w14: the size of a finished download is its file's");
        fs::remove(file, ec);
        CHECK(horeyeus::port::finished_download_bytes(horeyeus::UserConfig::path_to_utf8(file), 77) == 77,
              "w14: a file that is gone keeps what the engine said");
    }
    return 0;
}
