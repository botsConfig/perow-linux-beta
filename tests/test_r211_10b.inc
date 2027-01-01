// Tests of item r211_10b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/user_scripts_page.hpp"
#include "../src/web_suggest.hpp"
#include "test_shared.hpp"

#include "test_js_mac.hpp"
#include "test_js_win.hpp"
#if !defined(_WIN32)
#include <dlfcn.h>
#endif

namespace test_r211_10b_detail {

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

}  // namespace test_r211_10b_detail

static int run_r211_10b_tests() {
    using namespace horeyeus;
    using test_r211_10b_detail::js;

    // ==================== NOTHING MATCHES, NOTHING IS LISTED ====================
    {
        const std::vector<std::string> h;
        const std::vector<SuggestBookmark> bm;
        const auto abc = suggest_combined(h, bm, "abc");
        CHECK(abc.empty(), "r211_10b: \"abc\" lists no starters");
        CHECK(abc.empty() && suggest_merge_web(abc, {"abc news"}, "abc").size() == 1,
              "r211_10b: the empty list still lets the web rows in");
        const auto wea = suggest_combined(h, bm, "wea");
        CHECK(wea.size() == 1 && wea[0].value == "weather today" && suggest_combined(h, bm, "qqzz").empty(),
              "r211_10b: a starter that matches stays, no other list comes up");

        // The start page's own script, typed into.
        const std::string world =
            "var ready,typed,open=false,count=0,window={},location={search:''};"
            "function node(){return {style:{},setAttribute:function(){},addEventListener:function(){},append:function(){}};}"
            "var input={value:'',addEventListener:function(t,f){if(t==='input')typed=f;},setAttribute:function(){},removeAttribute:function(){}};"
            "var box={set textContent(v){count=0;},classList:{add:function(){open=true;},remove:function(){open=false;},"
            "contains:function(){return open;}},appendChild:function(){count++;},querySelectorAll:function(){return [];}};"
            "var document={addEventListener:function(t,f){if(t==='DOMContentLoaded')ready=f;},"
            "getElementById:function(i){return i==='q'?input:box;},createElement:node,createElementNS:node};"
            "var SUGGEST_DATA=[{t:'rec',k:'weather today',l:'weather today',v:'weather today'},"
            "{t:'rec',k:'latest news',l:'latest news',v:'latest news'}];"
            "function type(v){input.value=v;typed();return open+':'+count;}";
        const std::string script = home_suggest_script();
        CHECK(js({world, script, "ready();"}, "type('abc')") == "false:0", "r211_10b: the start page lists nothing for \"abc\"");
        CHECK(js({world, script, "ready();"}, "type('wea')+'|'+type('abc')+'|'+type('wea')") == "true:1|false:0|true:1",
              "r211_10b: one row for \"wea\", closed again for \"abc\"");
    }

    // ==================== A BOOKMARKLET WITH A NAME LINE ====================
    {
        // The page with its elements: put(text) types into the box, named(text) into "Name".
        const std::string world =
            "var on={},sent=[],els={},kept=null;"
            "function el0(){return {value:'',textContent:'',hidden:true,disabled:false,focus:function(){}};}"
            "var document={addEventListener:function(t,f){on[t]=f;},querySelectorAll:function(){return [];},"
            "querySelector:function(){return null;},getElementById:function(i){return els[i]||(els[i]=el0());}};"
            "var sessionStorage={setItem:function(k,v){kept=v;},getItem:function(){return kept;},removeItem:function(){kept=null;}};"
            "var window={scrollY:0,scrollTo:function(){}};function setTimeout(){}"
            "function TextEncoder(){this.encode=function(s){return {length:s.length};};}"
            "function post(m){sent.push(m);}"
            "function type(i,v){var e=document.getElementById(i);e.value=v;on.input({target:{id:i}});}"
            "function put(v){type('sc-text',v);}function named(v){type('sc-name',v);}"
            "function get(i){return document.getElementById(i);}"
            "function state(){return get('sc-name-box').hidden+'|'+get('sc-name').value+'|'+get('sc-add').disabled;}"
            "function wire(){return sent.length?JSON.parse(sent[sent.length-1].slice(11)).text:'';}";
        const std::string page = user_scripts::page_js();
        const auto run = [&](const std::string& steps, const std::string& ask) { return js({world, page, steps}, ask); };

        const std::string named = "put('// @name Hello\\njavascript:alert(1)');add();";
        CHECK(run(named, "state()") == "false|Hello|true", "r211_10b: the name field shows the name of the line");
        CHECK(run(named, "sent.length+'|'+sent[0].slice(0,11)+'|'+wire()+'|'+get('sc-err').textContent") ==
                  "1|script-add:|// @name Hello\njavascript:alert(1)|",
              "r211_10b: a bookmarklet with a name line is sent, with one name line and no error");
        CHECK(run("put('  // @name Hello  \\r\\n\\r\\n  JavaScript:alert(1)  ');add();", "wire()") ==
                  "// @name Hello\nJavaScript:alert(1)",
              "r211_10b: blanks around the two parts go, the scheme in any case");
        CHECK(run("put('// @name Hello\\njavascript:alert(1)');named('Mine');put('// @name Hello\\njavascript:alert(2)');add();",
                  "wire()") == "// @name Mine\njavascript:alert(2)",
              "r211_10b: a name typed by hand wins");
        CHECK(run("put('// @name One\\njavascript:a');put('// @name Two\\njavascript:b');", "state()") == "false|Two|false" &&
                  run("put('// @name One\\njavascript:a');put('javascript:b');", "state()") == "false||false",
              "r211_10b: a name taken from a line goes with that line");
        CHECK(run("put('// @name\\njavascript:x');add();", "state()+'|'+sent.length+'|'+get('sc-err').textContent") ==
                  "false||false|0|Enter a name.",
              "r211_10b: an empty name line asks for a name, and Add stays pressable");
        CHECK(run("put('// @name\\njavascript:x');var at='';get('sc-name').focus=function(){at='name';};add();", "at") == "name",
              "r211_10b: the cursor goes to the missing name");
        CHECK(run("put('// @name\\njavascript:x');add();named('Mine');add();", "wire()") == "// @name Mine\njavascript:x",
              "r211_10b: with the name typed it is sent");
        CHECK(run("put('// @name Hello\\njavascript:  ');add();", "sent.length+'|'+get('sc-err').textContent") ==
                  "0|This is not a user script. It has no header.",
              "r211_10b: a name line does not count as code");
        CHECK(run("put('// note\\njavascript:x');add();", "get('sc-name-box').hidden+'|'+sent.length+'|'+get('sc-err').textContent") ==
                  "true|0|This is not a user script. It has no header.",
              "r211_10b: another comment in front is still refused");
        CHECK(run("put('// ==UserScript==\\n// @name S\\n// ==/UserScript==\\n  x=1;\\n\\n');add();",
                  "get('sc-name-box').hidden+'|'+wire()") ==
                  "true|// ==UserScript==\n// @name S\n// ==/UserScript==\n  x=1;\n\n",
              "r211_10b: a script with a header is sent byte for byte");
        CHECK(run("put('// @name Hello\\njavascript:a');named('Mine');add();els={};on.DOMContentLoaded();",
                  "get('sc-text').value+'|'+get('sc-name').value") == "// @name Hello\njavascript:a|Mine",
              "r211_10b: after a failure the text and the typed name are back");

        user_scripts::Info info;
        CHECK(user_scripts::read_info(run(named, "wire()"), info) && info.script.by_hand && info.script.name == "Hello",
              "r211_10b: the browser takes what was sent, with that name");
    }

    // ==================== THE OFFLINE NOTE GOES WITH ITS TAB ====================
    {
        using test_fix2_13_detail::body;
        const std::string ui = test_fix2_13_detail::source("browser_ui.cpp");
        const auto has = [](const std::string& hay, const char* needle) { return hay.find(needle) != std::string::npos; };
        CHECK(has(body(ui, "void BrowserApp::select_tab("), "if (tab != g_site_bar_tab) answer_site_mode_bar(\"cancel\");"),
              "r211-10b: the question how a website opens goes when another tab comes to the front");
        CHECK(has(body(ui, "void BrowserApp::show_site_mode_bar("), "g_site_bar_tab = current_tab_;"),
              "r211-10b: the question how a website opens belongs to the tab in front");
        CHECK(has(body(ui, "static void load_note_drop("), "g_load_note == gtk_label_get_text("),
              "r211_10b: a later message in the same bar stays");
        CHECK(has(body(ui, "gboolean BrowserApp::on_load_failed("), "g_load_note_view = view;"),
              "r211_10b: the note is remembered with the tab that failed");
        CHECK(has(body(ui, "void BrowserApp::close_tab("),
                  "if (tab->web_view == g_load_note_view) load_note_drop(toast_bar_, toast_lbl_);"),
              "r211_10b: it goes when that tab is closed");
        CHECK(has(body(ui, "void BrowserApp::select_tab("),
                  "if (tab->web_view != g_load_note_view) load_note_drop(toast_bar_, toast_lbl_);"),
              "r211_10b: it goes when another tab comes to the front");
        CHECK(has(body(ui, "void BrowserApp::on_load_changed("),
                  "if (mark != 1) load_note_drop(app->toast_bar_, app->toast_lbl_);"),
              "r211_10b: it goes when a load works, not when the error page itself commits");
    }
    return 0;
}
