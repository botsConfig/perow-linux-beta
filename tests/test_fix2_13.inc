// Tests of fix fix2_13. Included by tests/test_suite.cpp after the CHECK macro.
// App windows: no Tor or isolated switch, no address on a command line, nothing left behind, identity by the full
// address, one window for each click.
#include "../src/app_window.hpp"
#include "../src/profiles.hpp"
#include "../src/profiles_gtk.hpp"
#include "../src/site_apps_page.hpp"
#include "../src/start_url.hpp"

#include <dlfcn.h>

namespace test_fix2_13_detail {

inline std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
inline void put(const fs::path& file, const std::string& text) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}
inline std::string source(const char* file) { return slurp(fs::path(__FILE__).parent_path().parent_path() / "src" / file); }

// The text of one function: from its first line to the closing brace at the start of a line.
inline std::string body(const std::string& text, const std::string& head) {
    const std::size_t a = text.find(head);
    if (a == std::string::npos) return "";
    return text.substr(a, text.find("\n}\n", a) - a);
}
inline std::size_t count(const std::string& text, const std::string& part) {
    std::size_t n = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}

// Evaluates the steps in one fresh JavaScript engine and answers `ask` as text. "(no engine)" without JavaScriptCore.
inline std::string js(const std::vector<std::string>& steps, const std::string& ask) {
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
}
inline std::string js_text(const std::string& s) {
    std::string out = "'";
    for (const char c : s) {
        if (c == '\'' || c == '\\') out += std::string("\\") + c;
        else if (c == '\t') out += "\\t";
        else if (c == '\r') out += "\\r";
        else if (c == '\n') out += "\\n";
        else out.push_back(c);
    }
    return out + "'";
}

// Just enough of a document for the script of perow://apps: one app at `app_url`, the address field holding `filled`.
inline std::vector<std::string> apps_page(const std::string& script, const std::string& app_url, const std::string& filled) {
    return {
        "var els={};function el(id){return els[id]||(els[id]={id:id,hidden:true,value:'',textContent:'',dataset:{value:''},on:{},"
        "addEventListener:function(t,f){this.on[t]=f;},setAttribute:function(){},hasAttribute:function(){return false;},"
        "focus:function(){},select:function(){}});}"
        "var rows=[{dataset:{url:" + js_text(app_url) + "}}];"
        "var document={getElementById:el,addEventListener:function(){},querySelector:function(){return null;},"
        "querySelectorAll:function(s){return s==='.row[data-url]'?rows:[];}};"
        "var window={webkit:{messageHandlers:{horeyeus:{postMessage:function(){}}}}};"
        "var sessionStorage={getItem:function(){return'';},setItem:function(){},removeItem:function(){}};"
        "el('ap-url').dataset.value=" + js_text(filled) + ";",
        script};
}

}  // namespace test_fix2_13_detail

#include "test_fix2_25.inc"  // test_suite.cpp has no line for it

static int run_fix2_13_tests() {
    using namespace test_fix2_13_detail;
    namespace aw = horeyeus::app_window;
    namespace sa = horeyeus::site_apps;
    namespace su = horeyeus::start_url;
    namespace pf = horeyeus::profiles;

    const std::string ui = source("browser_ui.cpp");

    // ==================== 1. NO TOR AND NO ISOLATED SWITCH ====================
    // A link out is a normal window, which reads the stored settings. (tab Tor, tab isolated, Tor everywhere here,
    // stored Tor, stored "isolate every tab")
    CHECK(aw::would_lose_privacy(false, true, false, false, false), "fix2-13: a link out of an isolated app tab is refused");
    CHECK(aw::would_lose_privacy(true, true, false, false, true), "fix2-13: a link out of a Tor app tab is refused");
    CHECK(aw::would_lose_privacy(false, false, true, false, false),
          "fix2-13: Tor everywhere here, not in the new window: refused, never loaded directly");
    CHECK(!aw::would_lose_privacy(true, true, true, true, false) && !aw::would_lose_privacy(false, true, false, false, true) &&
              !aw::would_lose_privacy(false, false, false, false, false),
          "fix2-13: a window that is just as private opens");
    {
        const std::string open_tab = body(ui, "BrowserTab* BrowserApp::open_tab(");
        CHECK(open_tab.find("stored.load();") != std::string::npos &&
                  open_tab.find("current_tab_ && current_tab_->tor_enabled") != std::string::npos &&
                  open_tab.find("current_tab_ && current_tab_->isolated") != std::string::npos &&
                  open_tab.find("open_outside(url.empty() ? config_.new_tab_url() : url, lost,") != std::string::npos,
              "fix2-13: open_tab asks with the app's own tab and the stored settings");
    }
    for (const char* head : {"void BrowserApp::toggle_active_tab_isolation()", "void BrowserApp::toggle_tor_whole_browser()",
                             "void BrowserApp::toggle_active_tab_tor()"}) {
        const std::string fn = body(ui, head);
        CHECK(fn.find("if (app_window::active()) { show_status_toast(app_window::kNoSwitch); return; }") < fn.find("rebuild_tab_webview"),
              std::string("fix2-13: no effect in an app window: ") + head);
    }
    CHECK(std::string(aw::kNoSwitch) == "Not available in an app window.", "fix2-13: the sentence");
    CHECK(count(ui, "if (!app_window::active()) {  // no switch in an app window") == 3 &&
              ui.find("if (!app_window::active())\n        add(menu_entry(\"Tor for the whole browser\"") != std::string::npos &&
              ui.find("if (!app_window::active()) {\n        sep(menu);\n        item(menu, tab->tor_enabled") != std::string::npos,
          "fix2-13: no menu row and no panel button offers the switch in an app window");
    CHECK(ui.find("else if(app_window::active()) { app->show_status_toast(app_window::kNoSwitch); return; }") <
              ui.find("else if(app->config_.tor_whole_browser) app->toggle_tor_whole_browser();"),
          "fix2-13: \"Open directly\" of the Tor page does nothing in an app window");
    CHECK(source("app_window.hpp").find("page-added") != std::string::npos &&
              body(source("app_window.hpp"), "inline void watch(const LinePtr& line").find("line->on_way = OnWay{};") != std::string::npos,
          "fix2-13: the address line goes over to the new view of a rebuilt tab");

    // ==================== 2. NOTHING ON A COMMAND LINE ====================
    CHECK(su::acceptable("https://a.example/") && su::acceptable(std::string(su::kMaxBytes, 'a')) &&
              !su::acceptable(std::string(su::kMaxBytes + 1, 'a')) && !su::acceptable("--profile=x") && !su::acceptable("") &&
              !su::acceptable(std::string("a\0b", 3)),
          "fix2-13: what the variable may hold; over 100 KB is refused");
    CHECK(su::first_address("https://typed.example/", "https://handed.example/") == "https://typed.example/" &&
              su::first_address("", "https://handed.example/") == "https://handed.example/",
          "fix2-13: the command line goes first");
    {
        const char* bare[] = {"perow", "--app"};
        const char* named[] = {"perow", "--app=https://menu.example/"};
        CHECK(aw::argument(2, bare, "https://handed.example/").valid &&
                  aw::argument(2, bare, "https://handed.example/").url == "https://handed.example/" &&
                  !aw::argument(2, bare).given && !aw::argument(2, bare, "file:///etc/passwd").valid &&
                  aw::argument(2, named, "https://handed.example/").url == "https://menu.example/",
              "fix2-13: \"--app\" takes the handed address, the entry's own address goes first");
    }
    const std::string secret = "https://mail.example/reset?token=fix2-13-secret";
#if defined(__linux__)
    {
        ::setenv(su::kVariable, secret.c_str(), 1);
        const std::string got = su::take_env();
        CHECK(got == secret && std::getenv(su::kVariable) == nullptr && su::take_env().empty(),
              "fix2-13: read once and gone, so no program inherits it");
        ::setenv(su::kVariable, std::string(su::kMaxBytes + 1, 'a').c_str(), 1);
        CHECK(su::take_env().empty() && std::getenv(su::kVariable) == nullptr, "fix2-13: a too long one is dropped");

        const char* base[] = {"PATH=/bin", "PEROW_OPEN_URL=https://old.example/", "HOME=/x", nullptr};
        CHECK((su::child_environment(base, secret) ==
               std::vector<std::string>{"PATH=/bin", "HOME=/x", "PEROW_OPEN_URL=" + secret}) &&
                  (su::child_environment(base, "") == std::vector<std::string>{"PATH=/bin", "HOME=/x"}),
              "fix2-13: the environment built for the child");

        // A real program started the way the new windows are: its command line and its environment, as it sees them.
        const fs::path dir = test_tmp_path("fix2_13_spawn");
        fs::create_directories(dir);
        const std::string script =
            "tr '\\0' '\\n' </proc/$$/cmdline >\"$0/cmd\"; printf %s \"$PEROW_OPEN_URL\" >\"$0/env\"; : >\"$0/done\"";
        ::setenv(su::kVariable, "https://stale.example/", 1);
        const bool started = su::spawn_detached("/bin/sh", {"sh", "-c", script, dir.string()}, secret);
        ::unsetenv(su::kVariable);
        for (int i = 0; i < 500 && !fs::exists(dir / "done"); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        CHECK(started && fs::exists(dir / "done") && slurp(dir / "env") == secret &&
                  slurp(dir / "cmd").find("fix2-13-secret") == std::string::npos && !slurp(dir / "cmd").empty(),
              "fix2-13: the address is in the child's environment and not on its command line");
        CHECK(!su::spawn_detached("/bin/sh", {"sh", "-c", ":"}, std::string(su::kMaxBytes + 1, 'a')),
              "fix2-13: a too long address starts nothing");
    }
#endif
    CHECK(horeyeus::profiles_gtk::child_args("/x/perow", "work").size() == 2 && pf::window_args("/x/perow").size() == 1 &&
              (aw::spawn_args("/x/perow").back() == "--app"),
          "fix2-13: no command line names an address");
    {
        const std::string helpers = source("gtk_system_helpers.hpp"), profiles_gtk = source("profiles_gtk.hpp");
        CHECK(body(helpers, "inline bool spawn_browser_window(").find("start_url::spawn_detached(exe, profiles::window_args(exe), arg)") !=
                      std::string::npos &&
                  body(source("app_window.hpp"), "inline bool spawn(const std::string& url)").find(
                      "start_url::spawn_detached(exe, spawn_args(exe), url)") != std::string::npos &&
                  body(profiles_gtk, "inline bool open_window(").find("start_url::spawn_detached(") != std::string::npos,
              "fix2-13: all three ways to a new window hand the address over");
        const std::string start = source("main.cpp"), launcher = source("launcher.cpp");
        CHECK(start.find("start_url::take_env()") < start.find("hand_over_to_launcher(argc, argv, ") &&
                  body(start, "void hand_over_to_launcher(").find("start_url::set_env(handed);") <
                      body(start, "void hand_over_to_launcher(").find("::execv("),
              "fix2-13: main takes the address first and gives it to the launcher in the environment");
        CHECK(launcher.find("start_url::take_env()") < launcher.find("fetch_url_text(manifest_url") &&
                  body(launcher, "int launch_binary(").find("start_url::set_env(handed);") != std::string::npos,
              "fix2-13: the launcher holds it back from its update check and gives it to the browser");
    }

    // ==================== 3 AND 4. ENTRIES AND FOLDERS ====================
    const fs::path base = test_tmp_path("fix2_13_apps");
    const fs::path apps = base / "apps", data = base / "data";
    fs::create_directories(apps);
    fs::create_directories(data);
    const std::string mail = "https://mail.example.org/", work = "https://work.example.net/";
    std::string first, again;
    bool updated = true;
    CHECK(sa::create_in(apps, data, "Mail", mail, "", first, "main", &updated).empty() && !updated,
          "fix2-13: a new app is not an update");
    CHECK(sa::create_in(apps, data, "Post", "HTTPS://user@Mail.Example.org", "", again, "main", &updated).empty() && updated &&
              again == first && sa::list_in(apps, "main").size() == 1 && sa::list_in(apps, "main")[0].name == "Post",
          "fix2-13: the same address again is an update, and said so");

    // Two addresses with one id: an entry of another address stands where this address's id says.
    const std::string other = "https://two.example.org/", taken = sa::id_for(other, "main");
    put(apps / sa::file_name(taken), sa::desktop_entry(taken, "Alpha", "https://one.example.org/", "perow"));
    std::string second;
    CHECK(sa::create_in(apps, data, "Beta", other, "", second, "main", &updated).empty() && !updated && second == taken + "-2" &&
              slurp(apps / sa::file_name(taken)).find("Name=Alpha") != std::string::npos,
          "fix2-13: a collision gets another name and replaces nothing");
    {
        sa::App found;
        CHECK(sa::find_in(apps, other, "main", found) && found.name == "Beta" && found.id == second &&
                  sa::id_in(apps, other, "main") == second && !sa::find_in(apps, "https://three.example.org/", "main", found),
              "fix2-13: an entry is found by its address, not by the id alone");
        const std::string aw_source = source("app_window.hpp");
        CHECK(body(aw_source, "inline std::string program_name(").find("site_apps::id_in(") != std::string::npos &&
                  body(aw_source, "inline std::string app_name(").find("site_apps::find_in(") != std::string::npos,
              "fix2-13: the window's program name and name go by the address");
    }
    CHECK(sa::create_in(apps, data, "Beta", other, "", second, "main", &updated).empty() && updated && second == taken + "-2",
          "fix2-13: the suffixed app is updated, not made a third time");

    // ---- the folder of a window ----
    const fs::path place = sa::window_place(apps, data, mail, "main", false);
    CHECK(place.parent_path() == data / "app-windows" && place.filename().string().size() == 16 &&
              place.filename().string().find_first_not_of("0123456789abcdef") == std::string::npos &&
              place == sa::window_place(apps, data, mail, "main", false),
          "fix2-13: the folder of a window does not name the website");
    CHECK(slurp(data / "app-windows" / "key").size() == 32 &&
              place.filename().string() != horeyeus::updater::sha256_string(mail).substr(0, 16) &&
              sa::window_folder(base / "other-data", mail, true).filename() != place.filename(),
          "fix2-13: the name cannot be found from the address alone");
    CHECK(sa::window_place(apps, data, "https://not-made.example/", "main", false).empty(),
          "fix2-13: nothing is kept for an address that is not a made app");
    CHECK(sa::window_place(apps, data, mail, "main", true).empty(), "fix2-13: nothing is kept with Tor for the whole browser");

    const fs::path old = data / "app-windows" / sa::id_for(work, "main");
    fs::create_directories(old);
    put(old / "window-state.ini", "x=1\n");
    std::string id;
    CHECK(sa::create_in(apps, data, "Work", work, "", id, "main").empty(), "fix2-13: a second app");
    const fs::path moved = sa::window_place(apps, data, work, "main", false);
    CHECK(!fs::exists(old) && slurp(moved / "window-state.ini") == "x=1\n",
          "fix2-13: the old folder named after the website is renamed at the first start");
    fs::create_directories(old);
    CHECK(sa::window_place(apps, data, work, "main", true).empty() && !fs::exists(old),
          "fix2-13: and removed when nothing may be kept");

    fs::create_directories(old);
    CHECK(sa::remove_in(apps, data, id, "main").empty() && !fs::exists(moved) && !fs::exists(old),
          "fix2-13: removing the app removes its window's folders");

    // ---- "Forget this site" ----
    const fs::path mail_dir = sa::window_place(apps, data, mail, "main", false);
    CHECK(sa::create_in(apps, data, "Work", work, "", id, "main").empty(), "fix2-13: the second app again");
    const fs::path work_dir = sa::window_place(apps, data, work, "main", false);
    fs::create_directories(mail_dir);
    fs::create_directories(work_dir);
    const fs::path named = data / "app-windows" / "old-mail-example-org-0123456789abcdef";
    const fs::path unrelated = data / "app-windows" / "example-net-0123456789abcdef";
    fs::create_directories(named);
    fs::create_directories(unrelated);
    sa::forget_windows(apps, data, "example.org", "main");
    CHECK(!fs::exists(mail_dir) && !fs::exists(named) && fs::exists(work_dir) && fs::exists(unrelated) &&
              sa::list_in(apps, "main").size() == 4,
          "fix2-13: forgetting a site removes its windows' folders, and no app");
    CHECK(body(ui, "void BrowserApp::forget_site_for_tab(").find("site_apps::forget_windows(") != std::string::npos,
          "fix2-13: \"Forget this site\" does that");
    {
        const std::string restore = body(source("app_window.hpp"), "inline void restore_size(");
        CHECK(restore.find("site_apps::window_place(") != std::string::npos &&
                  restore.find("\"app-windows\"") == std::string::npos &&
                  body(source("app_window.hpp"), "inline void save_size()").find("!size().root.empty()") != std::string::npos &&
                  ui.find("is_html_fullscreen_; }, config_.tor_whole_browser);") != std::string::npos,
              "fix2-13: the window keeps its size only there");
    }

    // ==================== 5. A WINDOW ONLY AFTER A CLICK, ONE FOR EACH ====================
    {
        aw::Opened last;
        CHECK(!aw::page_may_open(last, false, 1, 100), "fix2-13: a script without a click gets nothing");
        CHECK(aw::page_may_open(last, true, 1, 100), "fix2-13: a click opens one window");
        CHECK(!aw::page_may_open(last, true, 1, 101) && !aw::page_may_open(last, true, 1, 100 + aw::kAgainMs - 1),
              "fix2-13: and no second one");
        CHECK(aw::page_may_open(last, true, 2, 300), "fix2-13: the next click opens the next");
        aw::Opened reader;
        CHECK(aw::page_may_open(reader, true, 0, 10) && !aw::page_may_open(reader, true, 0, 20) &&
                  aw::page_may_open(reader, true, 0, 10 + aw::kAgainMs),
              "fix2-13: an activation without any input still works, one at a time");
    }
    {
        const std::string create = body(ui, "GtkWidget* BrowserApp::on_create_popup(");
        const std::size_t wall = create.find("gtk_perow_access::new_window(view, want)"),
                          click = create.find("if (!app_window::may_open(action)) return nullptr;");
        CHECK(wall < click && click < create.find("open_link_tab") && click < create.find("popups_ok"),
              "fix2-13: on_create_popup asks for the click after the perow:// wall, then the pop-up setting");
        const std::string decide = body(ui, "gboolean BrowserApp::on_decide_policy(");
        CHECK(decide.find("if (app_leaves && !app_window::may_open(action))") < decide.find("app_window::hold(") &&
                  decide.find("if (!app_window::may_open(action)) return 1;") < decide.find("app->open_link_tab(src, uri"),
              "fix2-13: a new-window link and a link out ask for it too");
        CHECK(body(source("app_window.hpp"), "inline void watch(const LinePtr& line").find("count_input(view);") != std::string::npos,
              "fix2-13: clicks and keys on the page are counted");
    }

    // ==================== 6. THE PAGE SAYS THAT IT IS AN APP ALREADY ====================
    {
        horeyeus::UserConfig cfg;
        const std::vector<sa::App> one = {{"id-1", "Mail", "https://mail.example.org/", "main"}};
        const std::string html = horeyeus::site_apps_page::page_html(cfg, "perow://apps/", one);
        CHECK(html.find("<div role=\"status\"><span class=\"row-desc\" id=\"ap-again\" hidden>This website is already an app. "
                        "Create updates its name and icon.</span></div>") != std::string::npos &&
                  html.find("data-url=\"https://mail.example.org/\"") != std::string::npos,
              "fix2-13: the note stands in a status and the rows carry their address");
        const std::size_t from = html.find("<script>") + 8;
        const std::string script = html.substr(from, html.find("</script>") - from);
        const std::string note = "String(els['ap-again'].hidden)";
        // Spellings create_in() takes as one address, and ones it does not.
        const char* spellings[] = {"https://mail.example.org", "  HTTPS://Mail.Example.ORG/ ", "https://me:pw@mail.example.org/",
                                   "https://mail.example.org:", "https://mail.example.org?q=1", "https://mail.example.org#x",
                                   "https://mail.example.org:443/", "http://mail.example.org/", "https://mail.example.org/A",
                                   "https://www.mail.example.org/", "ftp://mail.example.org/", "mail.example.org"};
        for (const char* typed : spellings) {
            const std::string full = sa::canonical_url(std::string(typed).substr(std::string(typed).find_first_not_of(' '),
                                     std::string(typed).find_last_not_of(' ') + 1 - std::string(typed).find_first_not_of(' ')));
            for (const std::string& app_url : {std::string("https://mail.example.org/"), full}) {
                if (app_url.empty()) continue;
                const std::string got = js(apps_page(script, app_url, typed), note);
                CHECK(got == (full == app_url ? "false" : "true"),
                      std::string("fix2-13: the page compares like create_in: ") + typed + " against " + app_url + " -> " + got);
            }
        }
        std::vector<std::string> steps = apps_page(script, "https://mail.example.org/", "");
        CHECK(js(steps, note) == "true", "fix2-13: an empty form says nothing");
        steps.push_back("els['ap-url'].value='https://mail.example.org';els['ap-url'].on.input();");
        CHECK(js(steps, note) == "false", "fix2-13: typing the address of an app shows the note");
    }
#if defined(__linux__)
    {
        const char* before = std::getenv("XDG_DATA_HOME");
        const std::string was = before ? before : "";
        setenv("XDG_DATA_HOME", (base / "xdg").string().c_str(), 1);
        const std::map<std::string, std::string> fields = {{"name", "Toast"}, {"url", "https://toast.example/"}};
        const aw::PageStep made = aw::page_message("app-create:", fields, "");
        const aw::PageStep remade = aw::page_message("app-create:", fields, "");
        if (before) setenv("XDG_DATA_HOME", was.c_str(), 1);
        else unsetenv("XDG_DATA_HOME");
        CHECK(made.toast == "Toast is now in your program menu." && remade.toast == "Updated Toast" && remade.created &&
                  remade.open_url == "https://toast.example/",
              "fix2-13: the toast says Updated the second time");
    }
#endif

    // ==================== 7. REOPEN CLOSED TAB ====================
    {
        const std::string fn = body(ui, "void BrowserApp::reopen_closed_tab()");
        CHECK(fn.find("show_status_toast(\"No recently closed tabs\");") < fn.find("g_closed_tabs.pop()") &&
                  fn.find("return;") < fn.find("g_closed_tabs.pop()"),
              "fix2-13: an app window says there are none and takes none");
    }

    // ==================== 8. A DELETED PROFILE ====================
#if defined(__linux__)
    {
        const std::string root = (base / "profiles-root").string();
        fs::create_directories(fs::path(root) / "profiles" / "pboth");
        const auto keyring_before = pf::keyring_erase();
        const auto menu_before = pf::apps_erase();
        pf::keyring_erase() = [](const std::string&) { return false; };
        pf::apps_erase() = [](const std::string&, const fs::path&) { return false; };
        // A keyring entry is only asked for when the profile has one.
        put(fs::path(root) / "profiles" / "pboth" / "passkeys.json",
            "{\"version\":1,\"osSecret\":{\"provider\":\"secret-service\",\"id\":\"fix213\"},\"credentials\":[]}");
        const std::string said = pf::remove(root, "pboth");
        pf::keyring_erase() = keyring_before;
        pf::apps_erase() = menu_before;
        CHECK(said == "Not everything of this profile could be deleted.",
              "fix2-13: key and menu entries both stay: not only the key is told: " + said);
    }
#endif
    std::error_code ec;
    fs::remove_all(base, ec);
    return run_fix2_25_tests();
}
