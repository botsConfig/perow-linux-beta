// Tests of fix fix2_18. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/profiles.hpp"
#include "../src/user_scripts.hpp"
#if defined(__linux__)
#include "../src/gtk_user_scripts.hpp"
#endif

#include "test_js_mac.hpp"
#include "test_js_win.hpp"
#if !defined(_WIN32)
#include <dlfcn.h>
#endif

namespace test_fix2_18_detail {

// Evaluates the steps in one fresh JavaScript engine and answers `ask` as text. "(no engine)" without JavaScriptCore.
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

struct Address {
    std::string scheme, host, port, path, href;  // port: "" for the scheme's own, as location.port says it
};
inline Address address(const std::string& url) {
    Address a;
    a.href = url;
    const std::size_t sep = url.find("://"), slash = url.find('/', sep + 3);
    a.scheme = url.substr(0, sep);
    a.host = url.substr(sep + 3, slash - sep - 3);
    const std::size_t colon = a.host.rfind(':');
    if (colon != std::string::npos && a.host.find(']', colon) == std::string::npos) {
        a.port = a.host.substr(colon + 1);
        a.host.resize(colon);
    }
    a.path = url.substr(slash, url.find_first_of("?#", slash) - slash);
    return a;
}

inline bool glob(const std::string& pattern, const std::string& text) {
    if (pattern.empty()) return text.empty();
    if (pattern[0] == '*') return glob(pattern.substr(1), text) || (!text.empty() && glob(pattern, text.substr(1)));
    return !text.empty() && pattern[0] == text[0] && glob(pattern.substr(1), text.substr(1));
}

// What WebKit does with its lists: scheme, host and path, never the port and never the query.
inline bool webkit_says(const std::vector<std::string>& list, const Address& a) {
    for (const std::string& p : list) {
        const Address r = address(p);
        const std::string host = p.substr(p.find("://") + 3, p.find('/', p.find("://") + 3) - p.find("://") - 3);
        const std::string path = p.substr(p.find('/', p.find("://") + 3));
        const bool named = host == "*" || host == a.host ||
                           (host.rfind("*.", 0) == 0 && (a.host == host.substr(2) || glob(host.substr(0, 1) + host.substr(1), a.host)));
        if (r.scheme == a.scheme && named && glob(path, a.path)) return true;
    }
    return false;
}

// Does a script with these header lines run at this address: WebKit's lists first, then the script's own test.
inline bool runs(const std::string& lines, const std::string& url) {
    namespace us = horeyeus::user_scripts;
    us::Info info;
    if (!us::read_info("// ==UserScript==\n" + lines + "// ==/UserScript==\nran=true;\n", info)) return false;
    const Address a = address(url);
    if (!webkit_says(info.script.allow, a) || webkit_says(info.script.block, a)) return false;
    const auto text = [](const std::string& s) { return horeyeus::ExtensionsManager::js_string_literal(s); };
    const std::string location = "var ran=false,location={protocol:" + text(a.scheme + ":") + ",hostname:" + text(a.host) +
                                 ",port:" + text(a.port) + ",pathname:" + text(a.path) + ",href:" + text(a.href) + "};";
    return js({location, info.script.code}, "String(ran)") == "true";
}

struct Manager {};
struct Tab {
    Manager* content_manager = nullptr;
    const void* udp = nullptr;
    bool isolated = false;
    bool tor_enabled = false;
};

// Puts the data folder somewhere else for a while, also when a CHECK leaves early.
struct DataDir {
    explicit DataDir(const std::string& dir) { horeyeus::platform::data_dir_override() = dir; }
    ~DataDir() { horeyeus::platform::data_dir_override().clear(); }
};
struct LeaveProfile {
    ~LeaveProfile() { horeyeus::profiles::deactivate(); }
};

// Every file under Main's folder but the folder of the other profiles, with its content.
inline std::map<std::string, std::string> main_files(const std::filesystem::path& base) {
    std::map<std::string, std::string> out;
    for (std::filesystem::recursive_directory_iterator it(base), end; it != end; ++it) {
        const std::string name = it->path().lexically_relative(base).generic_string();
        if (name.rfind("profiles", 0) == 0 || !it->is_regular_file()) continue;
        std::ifstream in(it->path(), std::ios::binary);
        std::ostringstream content;
        content << in.rdbuf();
        out[name] = content.str();
    }
    return out;
}

}  // namespace test_fix2_18_detail

static int run_fix2_18_tests() {
    namespace us = horeyeus::user_scripts;
#if defined(__linux__)
    namespace gtk = horeyeus::gtk_user_scripts;
#endif
    using test_fix2_18_detail::runs;
    using test_fix2_18_detail::js;
    using Patterns = std::vector<std::string>;
    const auto has = [](const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; };

    CHECK(js({}, "'ok'") == "ok", "fix2_18: there is a JavaScript engine for these tests");

    // ==================== 2: PORTS ====================
    {
        const std::string line = "// @match http://127.0.0.1:8765/*\n";
        us::Info i;
        CHECK(us::read_info("// ==UserScript==\n" + line + "// ==/UserScript==\n", i) &&
                  i.script.allow == Patterns{"http://127.0.0.1/*"} && i.hosts == Patterns{"127.0.0.1:8765"} && !i.all_sites,
              "fix2_18: a line with a port: WebKit is given it without, \"Runs on\" names it");
        CHECK(runs(line, "http://127.0.0.1:8765/page.html"), "fix2_18: runs at that port");
        CHECK(!runs(line, "http://127.0.0.1:8766/page.html") && !runs(line, "http://127.0.0.1/page.html"), "fix2_18: and at no other");
        CHECK(!runs(line, "https://127.0.0.1:8765/page.html") && !runs(line, "http://127.0.0.2:8765/page.html"),
              "fix2_18: scheme and host still count");

        const std::string any = "// @match http://a.example:*/*\n";
        CHECK(runs(any, "http://a.example/") && runs(any, "http://a.example:9/x"), "fix2_18: \":*\" is any port");
        for (const char* own : {"// @match http://a.example:80/*\n", "// @match https://a.example:443/*\n"}) {
            CHECK(us::read_info(std::string("// ==UserScript==\n") + own + "// ==/UserScript==\n", i) &&
                      i.hosts == Patterns{"a.example"} && !has(i.script.code, "location"),
                  std::string("fix2_18: the scheme's own port is the same as none: ") + own);
        }
        const std::string other = "// @match http://a.example:443/*\n";
        CHECK(runs(other, "http://a.example:443/") && !runs(other, "http://a.example/"), "fix2_18: another scheme's port is a port");

        CHECK((us::patterns_of("*://*.example.org:8080/a*", false) ==
               Patterns{"http://*.example.org:8080/a*", "https://*.example.org:8080/a*"}), "fix2_18: a port with any scheme");
        CHECK(runs("// @match *://*.example.org:8080/*\n", "https://sub.example.org:8080/") &&
                  !runs("// @match *://*.example.org:8080/*\n", "https://sub.example.org/"), "fix2_18: a port with any subdomain");
        CHECK((us::patterns_of("http://[::1]:8080/*", false) == Patterns{"http://[::1]:8080/*"}), "fix2_18: a port behind an IPv6 address");
        CHECK(!us::patterns_of("http://a.example:65535/*", false).empty() && !us::patterns_of("http://a.example:1/*", false).empty(),
              "fix2_18: the first and the last port");
        for (const char* bad : {"http://a.example:0/*", "http://a.example:65536/*", "http://a.example:999999999999/*",
                                "http://a.example:x/*", "http://a.example:80x/*", "http://a.example:-1/*", "http://a.example:/*",
                                "http://a.example:8:9/*", "http://:8080/*"}) {
            CHECK(us::patterns_of(bad, false).empty(), std::string("fix2_18: refused: ") + bad);
        }

        const std::string include = "// @include http*://a.example:8080/x*\n";
        CHECK(runs(include, "http://a.example:8080/xy") && runs(include, "https://a.example:8080/x") &&
                  !runs(include, "http://a.example:81/x") && !runs(include, "http://a.example:8080/y"), "fix2_18: a port in an @include");

        const std::string except = "// @match http://a.example/*\n// @exclude-match http://a.example:8080/*\n";
        CHECK(us::read_info("// ==UserScript==\n" + except + "// ==/UserScript==\n", i) && !i.bad_exclude && i.script.block.empty(),
              "fix2_18: WebKit's block list never gets a line that lost its port");
        CHECK(runs(except, "http://a.example/") && runs(except, "http://a.example:81/") && !runs(except, "http://a.example:8080/p"),
              "fix2_18: only that port is left out");

        CHECK(us::read_info("// ==UserScript==\n// @match http://*:8080/*\n// ==/UserScript==\n", i) && i.all_sites && i.hosts.empty(),
              "fix2_18: every website at one port is still every website");

        const std::string root = test_tmp_path("fix2_18_port").string();
        std::string id;
        CHECK(us::add(root, "// ==UserScript==\n" + line + "// ==/UserScript==\n", id).empty() && us::set_on(root, id, true).empty(),
              "fix2_18: a script with a port can be turned on");
        const std::string page = us::page_html(horeyeus::UserConfig(), root, "Ctrl+K");
        CHECK(has(page, "Runs on 127.0.0.1:8765") && !has(page, ">" + std::string(us::kNoSites) + "<"), "fix2_18: the row names the port");
    }

    // ==================== 3: THE QUERY BELONGS TO THE PATH ====================
    {
        const std::string one = "// @match http://h.example/page.html\n";
        CHECK(runs(one, "http://h.example/page.html") && runs(one, "http://h.example/page.html#top"), "fix2_18: the page, any fragment");
        CHECK(!runs(one, "http://h.example/page.html?v=2"), "fix2_18: not the page with a query");
        CHECK(!runs(one, "http://h.example/page.htmlx"), "fix2_18: not another page");
        const std::string star = "// @match http://h.example/page.html*\n";
        CHECK(runs(star, "http://h.example/page.html?v=2") && runs(star, "http://h.example/page.html"), "fix2_18: \"*\" takes the query");
        const std::string end = "// @match http://h.example/*.html\n";
        CHECK(runs(end, "http://h.example/a.html") && !runs(end, "http://h.example/a.html?x=1"), "fix2_18: the end is the end of the query");
        CHECK(runs(end, "http://h.example/view?file=a.html"), "fix2_18: a \"*\" in the middle may reach into the query");
        const std::string root_only = "// @include http://h.example\n";
        CHECK(runs(root_only, "http://h.example/") && !runs(root_only, "http://h.example/?a"), "fix2_18: the front page without a query");
        const std::string query = "// @match http://h.example/watch?v=*\n";
        CHECK(runs(query, "http://h.example/watch?v=1") && !runs(query, "http://h.example/watch") &&
                  !runs(query, "http://h.example/watch?x=1"), "fix2_18: a line that names a query, as before");

        const std::string except = "// @match http://h.example/*\n// @exclude-match http://h.example/page.html\n";
        us::Info i;
        CHECK(us::read_info("// ==UserScript==\n" + except + "// ==/UserScript==\n", i) && i.script.block.empty(),
              "fix2_18: WebKit would leave out the query too: the line stays the script's");
        CHECK(!runs(except, "http://h.example/page.html") && runs(except, "http://h.example/page.html?v=2"),
              "fix2_18: an exclusion leaves the page with a query alone");
        const std::string glob = "// @match http://h.example/*\n// @exclude http://h.example/private*\n";
        CHECK(us::read_info("// ==UserScript==\n" + glob + "// ==/UserScript==\n", i) &&
                  i.script.block == Patterns{"http://h.example/private*"} && !runs(glob, "http://h.example/private?x") &&
                  runs(glob, "http://h.example/public"), "fix2_18: an exclusion that ends in \"*\" is WebKit's too");
    }

    // ==================== 1: THE CODE OPENS BELOW THE ROW ====================
    {
        us::Info i;
        CHECK(us::read_info("// ==UserScript==\n// @name A\n// @match http://a.example/*\n// ==/UserScript==\n", i), "fix2_18: a script");
        const std::string row = us::row_html(i, "Ctrl+K");
        const std::size_t main_end = row.find("</div><div class=\"row-ctl\">");
        CHECK(main_end != std::string::npos && row.find("<details") > row.find("class=\"confirm\"") && row.find("<details") > main_end &&
                  has(row, "data-no>Cancel</button></div></div><details class=\"ck-tech sc-code\">"),
              "fix2_18: \"Show code\" is its own line after the switch and Remove");
        CHECK(has(us::page_css(), "#sc-list .sc-code{flex:0 0 100%;min-width:0"), "fix2_18: and takes the whole width");
    }

    // ==================== 4: KEYBOARD ====================
    {
        // The script of the page frame: Tab in an open question. Shift+Tab as WebKitGTK sends it (seen with 2.54.5).
        const std::string frame =
            "var handler,at='';var document={addEventListener:function(t,f){if(t==='keydown')handler=f;}};"
            "function button(n){return {name:n,disabled:false,offsetParent:1,focus:function(){at=n;}};}"
            "var yes=button('yes'),no=button('no'),out=button('out');"
            "var box={querySelectorAll:function(){return [yes,no];}};yes.closest=no.closest=function(){return box;};"
            "out.closest=function(){return null;};var stopped=false;"
            "function tab(target,shift){at='';stopped=false;handler({key:shift?'Unidentified':'Tab',keyCode:9,shiftKey:shift,target:target,preventDefault:function(){stopped=true;}});"
            "return at+':'+stopped;}";
        const std::string keys = horeyeus::tools_pages_detail::question_keys_js();
        CHECK(js({frame, keys}, "tab(no,false)") == "yes:true", "fix2_18: Tab goes from the last button to the first");
        CHECK(js({frame, keys}, "tab(yes,false)") == "no:true", "fix2_18: and on to the next one");
        CHECK(js({frame, keys}, "tab(yes,true)") == "no:true", "fix2_18: Shift+Tab goes back");
        CHECK(js({frame, keys}, "tab(out,false)") == ":false", "fix2_18: outside a question Tab is the browser's");

        const fs::path dir = test_tmp_path("fix2_18_focus");
        const std::string root = dir.string();
        std::string first, second;
        CHECK(us::add(root, "// ==UserScript==\n// @match http://a.example/*\n// ==/UserScript==\n", first).empty() &&
                  us::add(root, "// ==UserScript==\n// @match http://b.example/*\n// ==/UserScript==\n", second).empty(),
              "fix2_18: two scripts");
        const test_fix2_18_detail::DataDir data(root);
        us::just_added() = first;
#if defined(__linux__)
        const std::string page = us::page_html(horeyeus::UserConfig());
#else  // only the Linux port moves the data folder (data_dir_override): the folder is handed over here
        const std::string page = us::page_html(horeyeus::UserConfig(), root, "", us::just_added());
#endif
        CHECK(has(page, "<div class=\"row\" data-id=\"" + first + "\" data-new>") &&
                  has(page, "<div class=\"row\" data-id=\"" + second + "\"><"), "fix2_18: the row just added from its page is marked");
#if defined(__linux__)
        CHECK(us::just_added().empty() && !has(us::page_html(horeyeus::UserConfig()), "\" data-new>"), "fix2_18: once");
#endif
        CHECK(has(page, horeyeus::tools_pages_detail::question_keys_js()), "fix2_18: the page has the keys of its question");

        // The page's own script with a marked row: the focus is on its switch and the line says what happened.
        const std::string world =
            "var ready,at='',said={},marked={querySelector:function(s){var n=s.indexOf('input')===0?'switch':'remove';"
            "return {focus:function(){at=n;}};}};var sessionStorage={getItem:function(){return null;},removeItem:function(){}};"
            "var document={addEventListener:function(t,f){if(t==='DOMContentLoaded')ready=f;},querySelectorAll:function(){return [];},"
            "querySelector:function(s){return s==='#sc-list [data-new]'?marked:null;},"
            "getElementById:function(i){return said[i]||(said[i]={value:'',textContent:''});}};"
            "function setTimeout(f){f();}";
        CHECK(js({world, us::page_js(), "ready();"}, "at+'|'+said['sc-status'].textContent") ==
                  "switch|Added. It is off until you turn it on.", "fix2_18: added from its page: the switch has the focus");
        std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / "gtk_user_scripts.hpp");
        std::stringstream source;
        source << in.rdbuf();
        CHECK(has(source.str(), "user_scripts::just_added() = id;"), "fix2_18: \"Add\" on a .user.js page says which one it was");
    }

    // ==================== 5: NO SCRIPT IN TOR AND GOUDP TABS ====================
#if defined(__linux__)  // only the Linux port runs user scripts in its tabs
    {
        using test_fix2_18_detail::Manager;
        using test_fix2_18_detail::Tab;
        Manager ordinary, tor, goudp, isolated, nobody;
        const int helper = 0;
        std::vector<std::unique_ptr<Tab>> tabs;
        for (Manager* m : {&ordinary, &tor, &goudp, &isolated}) {
            tabs.push_back(std::make_unique<Tab>());
            tabs.back()->content_manager = m;
        }
        tabs[1]->tor_enabled = true;
        tabs[2]->udp = &helper;
        tabs[3]->isolated = true;
        CHECK(gtk::may_run(false, false, false, false) && gtk::manager_may_run(tabs, &ordinary, false), "fix2_18: an ordinary tab gets them");
        CHECK(!gtk::may_run(false, false, true, false) && !gtk::manager_may_run(tabs, &tor, false), "fix2_18: a Tor tab gets none");
        CHECK(!gtk::may_run(false, false, false, true) && !gtk::manager_may_run(tabs, &ordinary, true),
              "fix2_18: with the whole browser through Tor no tab gets one");
        CHECK(!gtk::may_run(true, false, false, false) && !gtk::manager_may_run(tabs, &goudp, false), "fix2_18: a goudp tab gets none");
        CHECK(!gtk::may_run(false, true, false, false) && !gtk::manager_may_run(tabs, &isolated, false), "fix2_18: an isolated tab gets none");
        CHECK(!gtk::manager_may_run(tabs, &nobody, false), "fix2_18: a manager of no tab gets none");
    }
#endif

    // ==================== 6: A SECOND PROFILE LEAVES MAIN'S FILES ALONE ====================
#if defined(__linux__)  // only the Linux port has profiles
    {
        namespace pf = horeyeus::profiles;
        const fs::path base = test_tmp_path("fix2_18_profiles");
        const std::string root = base.string(), script = "// ==UserScript==\n// @match http://a.example/*\n// ==/UserScript==\n";
        fs::create_directories(base);
        std::string mine, work, theirs;
        CHECK(us::add(root, script, mine).empty() && us::set_on(root, mine, true).empty(), "fix2_18: Main has a script");
        std::ofstream(base / "config.ini") << "vim_mode_enabled=0\n";
        CHECK(pf::create(root, "Work", work).empty(), "fix2_18: a second profile");
        const auto before = test_fix2_18_detail::main_files(base);
        CHECK(before.count("config.ini") && before.count("userscripts/state.tsv"), "fix2_18: what Main has");
        const test_fix2_18_detail::LeaveProfile leave;
        CHECK(pf::activate(root, work).empty(), "fix2_18: a window of the second profile");
        const std::string own = horeyeus::UserConfig::data_root_dir();
        CHECK(fs::path(own) == pf::dir_of(root, work), "fix2_18: its data folder is its own");
        horeyeus::UserConfig cfg;
        cfg.load();
        cfg.vim_mode_enabled = true;
        cfg.save();
        CHECK(fs::exists(fs::path(own) / "config.ini"), "fix2_18: its settings are written there");
        CHECK(us::list(own).empty() && us::add(own, script, theirs).empty() && us::set_on(own, theirs, true).empty(),
              "fix2_18: its scripts are its own");
        gtk::tell_windows(own);
        CHECK(us::set_on(own, mine, false) == us::kNotSaved && us::remove(own, mine).empty() && us::remove(own, theirs).empty(),
              "fix2_18: an id of Main's script reaches nothing");
        CHECK(test_fix2_18_detail::main_files(base) == before, "fix2_18: nothing of Main was written");
    }
#endif
    return 0;
}
