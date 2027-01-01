// Tests of item r211_01b. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/side_panel.hpp"
#if defined(__linux__)
#include "../src/gtk_side_panel.hpp"
#endif

#include "test_js_mac.hpp"
#include "test_js_win.hpp"
#if !defined(_WIN32)
#include <dlfcn.h>
#endif

// The panel's page script in a JavaScript engine, with just as much page around it as the script touches.
namespace test_r211_01b_detail {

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

inline const char* kPage = R"JS(
var timers=[],focused=[],heard={},winHeard={};
function setTimeout(f){timers.push(f);return timers.length;}
function clearTimeout(){}
function runTimers(){var t=timers;timers=[];t.forEach(function(f){f();});}
function El(tag){this.tag=tag;this.attrs={};this.children=[];this.on={};this.className='';this.textContent='';this.parentNode=null;
  var e=this;this.classList={add:function(c){e.className+=' '+c;},contains:function(c){return (' '+e.className+' ').indexOf(' '+c+' ')>=0;}};
  this.content={firstChild:{cloneNode:function(){return new El('svg');}}};}
El.prototype.setAttribute=function(n,v){this.attrs[n]=String(v);};
El.prototype.getAttribute=function(n){return n in this.attrs?this.attrs[n]:null;};
El.prototype.appendChild=function(c){var self=this;
  (c.tag==='#fragment'?c.children.slice():[c]).forEach(function(k){k.parentNode=self;self.children.push(k);});return c;};
El.prototype.replaceChildren=function(c){this.children=[];this.appendChild(c);};
El.prototype.addEventListener=function(t,f){this.on[t]=f;};
El.prototype.all=function(){var out=[];this.children.forEach(function(c){out.push(c);out=out.concat(c.all());});return out;};
El.prototype.querySelectorAll=function(){return this.all().filter(function(e){return 'data-key' in e.attrs;});};
El.prototype.querySelector=function(){return null;};
El.prototype.contains=function(e){return this.all().indexOf(e)>=0;};
El.prototype.focus=function(o){document.activeElement=this;focused.push(!!(o&&o.preventScroll));};
var ids={},tabs=['bookmarks','history','reading'].map(function(n){var t=new El('button');t.setAttribute('data-s',n);t.id='tab-'+n;return t;});
var document={body:new El('body'),activeElement:null,
  getElementById:function(i){return ids[i]||(ids[i]=new El('div'));},
  querySelectorAll:function(){return tabs;},
  createElement:function(t){return new El(t);},
  createDocumentFragment:function(){return new El('#fragment');},
  addEventListener:function(t,f){heard[t]=f;}};
var window={scrollY:0,scrollTo:function(x,y){this.scrollY=y;},addEventListener:function(t,f){winHeard[t]=f;},
  HoreyeusI18n:{t:function(s){return 'de:'+s;}}};
function answer(n){var rows=[];for(var i=0;i<n;i++)rows.push({kind:'history',url:'https://e.example/'+i,title:'t'+i,group:'Today',tags:'',time:0,read:false,minutes:0});
  sideRows({section:section,query:'',number:number,more:false,rows:rows});}
function count(){return ids.list.querySelectorAll().length;}
)JS";

inline std::string panel(const std::string& ask) {
    return js({kPage, std::string("var SIDE_PREFIX='',SIDE_SECTION='history';") + horeyeus::side_panel::page_script()}, ask);
}

}  // namespace test_r211_01b_detail

static int run_r211_01b_tests() {
#if defined(__linux__)  // which messages the GTK panel takes
    using horeyeus::side_panel_gtk::accepts;
    const std::string prefix = "@internal:tok123:", page = "perow://side/";
    CHECK(accepts(prefix + "side-close", prefix, page), "r211 01b: the panel's own page is heard");
    CHECK(!accepts("side-close", prefix, page), "r211 01b: a message without the prefix is refused");
    CHECK(!accepts("@internal:wrong:side-close", prefix, page), "r211 01b: another token is refused");
    CHECK(!accepts(" " + prefix + "side-close", prefix, page), "r211 01b: the prefix stands in front");
    CHECK(!accepts(prefix + "side-close", prefix, "perow://settings/"), "r211 01b: another internal page is refused");
    CHECK(!accepts(prefix + "side-close", prefix, "http://example.com/"), "r211 01b: a website is refused");
    CHECK(!accepts(prefix + "side-close", prefix, "perow://side/x"), "r211 01b: only the exact address counts");
    CHECK(!accepts(prefix + "side-close", prefix, ""), "r211 01b: a view that shows nothing yet is refused");
    CHECK(accepts(prefix + std::string(16 * 1024 - prefix.size(), 'a'), prefix, page), "r211 01b: 16 KB is taken");
    CHECK(!accepts(prefix + std::string(16 * 1024 - prefix.size() + 1, 'a'), prefix, page), "r211 01b: more than 16 KB is refused");
#endif
    // ---- the page: names set by its script, and a redraw under the user's hand ----
    using test_r211_01b_detail::panel;
    CHECK(panel("ids.q.placeholder+'|'+ids.q.getAttribute('aria-label')") == "de:Search history|de:Search history",
          "r211 01b: the search field's names are translated by the script that sets them");
    CHECK(panel("tabs[2].on.click();ids.q.placeholder") == "de:Search reading list",
          "r211 01b: also after a change of the section");
    CHECK(panel("answer(3);window.scrollY=120;document.activeElement=ids.list.querySelectorAll()[1];focused=[];answer(4);"
                "count()+' '+window.scrollY+' '+focused.join()") == "4 120 true",
          "r211 01b: a redraw keeps the scroll position and gives the focus back without scrolling");
    CHECK(panel("answer(3);heard.mousedown({});answer(5);var a=count();heard.mouseup({});var b=count();runTimers();a+' '+b+' '+count()") == "3 3 5",
          "r211 01b: a redraw waits for the release and the click that comes with it");
    CHECK(panel("answer(3);heard.mousedown({});answer(5);heard.mousedown({});heard.contextmenu({});runTimers();''+count()") == "5",
          "r211 01b: a context menu counts as a release");
    CHECK(panel("answer(3);heard.mousedown({});answer(5);heard.mousemove({buttons:1});runTimers();var a=count();"
                "heard.mousemove({buttons:0});runTimers();a+' '+count()") == "3 5",
          "r211 01b: a release that happened elsewhere is noticed");
    CHECK(panel("sideCanSave(false);var a=ids.save.disabled;sideCanSave(true);a+' '+ids.save.disabled") == "true false",
          "r211 01b: Save this page follows what the browser says");

    // ---- history rows, and what makes the list anew ----
#if defined(__linux__)  // the GTK panel's rows and stamps
    {
        namespace side = horeyeus::side_panel_gtk;
        const fs::path dir = test_tmp_path("r211_01b");
        std::error_code ec;
        fs::create_directories(dir, ec);
        horeyeus::PrivacyManager privacy;
        privacy.init_directories((dir / "saved").string());
        horeyeus::BookmarkManager bookmarks;
        bookmarks.init(dir.string());
        horeyeus::ReadingList reading;
        reading.init(dir.string());
        horeyeus::UserConfig cfg;
        side::g_ui = side::Ui();
        side::g_ui.host.cfg = &cfg;
        side::g_ui.host.privacy = &privacy;
        side::g_ui.host.bookmarks = &bookmarks;
        side::g_ui.host.reading = &reading;
        side::g_ui.host.history_title = [](const std::string&) { return std::string(); };

        const std::int64_t now = 1800000000;
        privacy.record_history_at("https://first.example/", now - 60);
        privacy.record_history_at("https://second.example/", now - 60);
        const auto rows = side::rows_of("history");
        CHECK(rows.size() == 2 && rows[0].url == "https://first.example/", "r211 01b: the history is handed over oldest first");
        horeyeus::side_panel::List list;
        list.ok = true;
        list.section = "history";
        bool more = false;
        const auto shown = horeyeus::side_panel::pick(list, rows, now, more);
        CHECK(shown.size() == 2 && shown[0].url == "https://second.example/",
              "r211 01b: of two visits in the same second the later one stands first");

        auto stamp = [&](const char* section, std::int64_t at) { return side::list_stamp(section, at); };
        std::string h = stamp("history", now), b = stamp("bookmarks", now), r = stamp("reading", now);
        CHECK(h == stamp("history", now + 1) && b == stamp("bookmarks", now + 1) && r == stamp("reading", now + 1),
              "r211 01b: nothing changed, the same stamp");
        CHECK(h != stamp("history", now + 2 * 86400), "r211 01b: another day makes the list anew");
        privacy.record_history_at("https://first.example/", now);
        CHECK(h != stamp("history", now), "r211 01b: a visit makes the history anew");
        CHECK(b == stamp("bookmarks", now) && r == stamp("reading", now), "r211 01b: a visit leaves the other lists alone");
        h = stamp("history", now);
        side::title_changed();
        CHECK(h != stamp("history", now), "r211 01b: a late title makes the history anew");
        bookmarks.add_or_update_page("https://kept.example/", "Kept");
        CHECK(b != stamp("bookmarks", now), "r211 01b: a new bookmark makes its list anew");
        b = stamp("bookmarks", now);
        bookmarks.add_or_update_page("https://kept.example/", "Kept under another name");
        CHECK(b != stamp("bookmarks", now), "r211 01b: so does a changed title");
        reading.add("https://later.example/", "Later");
        CHECK(r != stamp("reading", now), "r211 01b: a saved page makes the reading list anew");
        r = stamp("reading", now);
        reading.set_read("https://later.example/", true);
        CHECK(r != stamp("reading", now), "r211 01b: so does marking it read");

        const std::string look = side::page_key();
        CHECK(look == side::page_key(), "r211 01b: the same settings, the same page");
        cfg.ui_language = "de";
        const std::string german = side::page_key();
        cfg.theme = cfg.theme == horeyeus::ThemeMode::PureBlack ? horeyeus::ThemeMode::HighContrastLight : horeyeus::ThemeMode::PureBlack;
        CHECK(look != german && german != side::page_key(), "r211 01b: language and theme load the page again");
        side::g_ui = side::Ui();
        fs::remove_all(dir, ec);
    }
#endif

    // ---- browser side: the hooks stand where they have to ----
    {
        auto source = [](const char* name) {
            std::ifstream in(std::filesystem::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        };
        const std::string ui = source("browser_ui.cpp");
        const std::size_t key = ui.find("keyval == GDK_KEY_colon && !ctrl && !alt");
        const std::size_t prompt = key == std::string::npos ? key : ui.find("app->open_command_prompt()", key);
        CHECK(prompt != std::string::npos && ui.substr(key, prompt - key).find("side_panel_gtk::is_view(") != std::string::npos,
              "r211 01b: ':' typed in the panel's search opens no command line");
        CHECK(ui.find("host.front_address = ") != std::string::npos && ui.find("side_panel_gtk::title_changed()") != std::string::npos,
              "r211 01b: the panel is told the address in front and late titles");
    }
    return 0;
}
