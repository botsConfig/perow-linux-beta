// Tests of fix fix2_04. Included by tests/test_suite.cpp after the CHECK macro.
// A: a link inside a frame of an app window stays there. B: "Reload by itself" with forms and silent videos.
#include "../src/app_window.hpp"
#include "../src/tab_reload.hpp"

static std::string fix2_04_source(const char* name) {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static int fix2_04_test_app_links() {
    namespace aw = horeyeus::app_window;
    const std::string app = "http://127.0.0.1:8765/app.html", out = "http://localhost:8765/other.html";

    CHECK(aw::waits(out, false, false), "fix2 04: an http link in the window waits for its response");
    CHECK(!aw::waits(out, true, false) && !aw::waits(out, false, true), "fix2 04: a new window or a Ctrl click goes out at once");
    CHECK(!aw::waits("perow://home/", false, false) && !aw::waits("go://x/", false, false) &&
              !aw::waits("goudp://x/", false, false),
          "fix2 04: addresses of PEROW go out at once");

    // A link in a frame: no load of the page, a response that is not the main one.
    aw::OnWay n{out, false};
    CHECK(aw::answered(n, false, true, app, app, out).empty() && n.url == out, "fix2 04: a frame's link stays in its frame");

    // A link of the page (or target=_top): the page starts to load it, and the response is the main one.
    n = {out, false};
    aw::page_started(n, out);
    CHECK(n.started && n.url == out, "fix2 04: the page's own load is seen");
    CHECK(aw::answered(n, true, true, app, app, out) == out && n.url.empty(), "fix2 04: a link of the page leaves");

    n = {out, false};
    aw::page_started(n, out);
    CHECK(aw::answered(n, true, true, app, app, "http://localhost:8765/moved.html") == out,
          "fix2 04: redirected further outside: the address clicked is opened");
    n = {out, false};
    aw::page_started(n, out);
    CHECK(aw::answered(n, true, true, app, app, "http://127.0.0.1:8765/back.html").empty() && n.url.empty(),
          "fix2 04: redirected back into the app's website: it stays");
    n = {out, false};
    aw::page_started(n, out);
    CHECK(aw::answered(n, true, false, app, app, out).empty() && n.url.empty(), "fix2 04: a file from another host downloads");

    // HTTPS-only mode asks for the https form.
    n = {"http://example.org/a", false};
    aw::page_started(n, "https://example.org/a");
    CHECK(n.started, "fix2 04: the https form of the noted address is the same load");

    // Any other load of the page clears the note.
    n = {out, false};
    aw::page_started(n, "http://127.0.0.1:8765/two.html");
    CHECK(n.url.empty(), "fix2 04: another load of the page clears the note");
    n = {out, false};
    aw::page_started(n, out);
    aw::page_started(n, "http://127.0.0.1:8765/two.html");
    CHECK(n.url.empty(), "fix2 04: a load that follows the noted one clears it");
    CHECK(aw::answered(n, true, true, app, app, "http://login.example.net/").empty(), "fix2 04: and the next response stays");
    n = {out, false};
    aw::page_finished(n);
    CHECK(n.url == out, "fix2 04: the page shown finishing late keeps the note");
    aw::page_started(n, out);
    aw::page_finished(n);
    CHECK(n.url.empty(), "fix2 04: the noted load ended");

    // Did not load at all.
    n = {out, false};
    aw::page_started(n, out);
    CHECK(aw::failed(n, "http://localhost:8765/redirected") == out && n.url.empty(),
          "fix2 04: a link that did not load is opened outside");
    n = {out, false};
    CHECK(aw::failed(n, "http://127.0.0.1:8765/app.html").empty() && n.url == out,
          "fix2 04: another failure is the window's own");

    const std::string ui = fix2_04_source("browser_ui.cpp");
    CHECK(ui.find("!app_window::hold(view, action, uri,") != std::string::npos &&
              ui.find("app_window::outside_at_response(view, resp)") != std::string::npos &&
              ui.find("app_window::outside_after_failure(view, uri)") != std::string::npos,
          "fix2 04: the window asks at the navigation, the response and the failure");
    CHECK(ui.find("app_window::outside_at_response(view, resp)") < ui.find("gtk_https_only::refuse_response(") &&
              ui.find("app_window::outside_at_response(view, resp)") < ui.find("is_mime_type_supported(resp)"),
          "fix2 04: before HTTPS-only mode and the download check");
    const size_t first = ui.find("set_link_hints(view, true);\n            set_media_stream(view, false);\n");
    CHECK(first != std::string::npos && ui.find("set_media_stream(view, false);\n        set_media_stream(view, false);") == std::string::npos,
          "fix2 04: the media stream is switched off once");
    return 0;
}

static int fix2_04_test_forms() {
    namespace tr = horeyeus::tab_reload;
    const std::string search = "http://example.com/search?q=a", sent = "http://example.com/order";
    // type: 0 link, 1 form sent, 2 back/forward, 4 form sent again, 5 other
    tr::State s;
    tr::navigating(s, search, 1, "GET");
    tr::load_committed(s, search, false);
    CHECK(!s.form_answer, "fix2 04: the answer to a GET form is an ordinary page");
    tr::navigating(s, search, 1, "");
    tr::load_committed(s, search, false);
    CHECK(!s.form_answer, "fix2 04: no method means GET");
    tr::navigating(s, search, 4, "GET");
    tr::load_committed(s, search, false);
    CHECK(!s.form_answer, "fix2 04: a GET form sent again too");

    tr::navigating(s, sent, 1, "POST");
    tr::load_committed(s, sent, false);
    CHECK(s.form_answer, "fix2 04: the answer to a POST form is not asked for again");
    tr::navigating(s, sent, 2, "GET");
    tr::load_committed(s, sent, false);
    CHECK(s.form_answer, "fix2 04: Back to it is still one");
    tr::navigating(s, sent, 0, "GET");
    tr::load_committed(s, sent, false);
    CHECK(!s.form_answer && s.form_seen.empty(), "fix2 04: a GET of the address is an ordinary page");
    tr::navigating(s, sent, 2, "GET");
    tr::load_committed(s, sent, false);
    CHECK(!s.form_answer, "fix2 04: and Back to it afterwards too");

    tr::State r;  // the form posts to its own page, which redirects back to it
    tr::choose(r, 30, sent, 0);
    tr::navigating(r, sent, 1, "POST");
    tr::navigating(r, sent, 1, "GET");
    CHECK(tr::load_committed(r, sent, false) == tr::Stop::No && !r.form_answer && r.seconds == 30,
          "fix2 04: the page a sent form redirects to reloads");
    return 0;
}

// The script expression of the answer of the page, run with made-up media elements.
static int fix2_04_test_video() {
    namespace tr = horeyeus::tab_reload;
    const std::string rule = tr::playing_js();
    CHECK(fix2_04_source("gtk_tab_reload.hpp").find("var playing=\" + tab_reload::playing_js() + \";\"") != std::string::npos,
          "fix2 04: the page is asked with the rule");
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        CHECK(rule.find("!(m.muted||m.volume===0))return true;return !(m.loop||(m.autoplay&&!m.controls));") != std::string::npos,
              "fix2 04: the video rule");
        std::cout << "[skip] fix2 04: no node here, the video rule is not run\n";
        return 0;
    }
    // name, element, counts
    const char* cases = R"JS(
var cases=[
 ['plain video',{tagName:'VIDEO',volume:1},true],
 ['paused video',{tagName:'VIDEO',volume:1,paused:true},false],
 ['ended video',{tagName:'VIDEO',volume:1,ended:true},false],
 ['looping video with sound',{tagName:'VIDEO',volume:1,loop:true,autoplay:true},true],
 ['silent looping background',{tagName:'VIDEO',volume:1,muted:true,loop:true},false],
 ['volume 0 looping background',{tagName:'VIDEO',volume:0,loop:true,autoplay:true},false],
 ['silent autoplay without controls',{tagName:'VIDEO',volume:1,muted:true,autoplay:true},false],
 ['silent autoplay with controls',{tagName:'VIDEO',volume:1,muted:true,autoplay:true,controls:true},true],
 ['silent video the reader started',{tagName:'VIDEO',volume:1,muted:true},true],
 ['video in XHTML',{tagName:'video',volume:1,muted:true,loop:true},false],
 ['audio',{tagName:'AUDIO',volume:1,loop:true,autoplay:true},true]];
var bad=[];
cases.forEach(function(c){
  var m=Object.assign({paused:false,ended:false,muted:false,loop:false,autoplay:false,controls:false},c[1]);
  global.document={querySelectorAll:function(){return [m];}};
  if(RULE!==c[2])bad.push(c[0]);
});
process.stdout.write(bad.length?'wrong: '+bad.join(', '):'ok');
)JS";
    std::string program = cases;
    program.replace(program.find("RULE"), 4, rule);
    const fs::path script = test_tmp_path("fix2-04-video.js"), out = test_tmp_path("fix2-04-video.txt");
    std::ofstream(script, std::ios::binary) << program;
    const int status = std::system(("node '" + script.string() + "' >'" + out.string() + "' 2>&1").c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(status == 0 && said == "ok", "fix2 04: which media hold the reload back: " + said.substr(0, 600));
    return 0;
}

static int run_fix2_04_tests() {
    if (int r = fix2_04_test_app_links()) return r;
    if (int r = fix2_04_test_forms()) return r;
    return fix2_04_test_video();
}
