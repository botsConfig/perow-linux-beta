// Tests of fix 23 of 2.9.0 (every website could read the account name). Included by tests/test_suite.cpp after the CHECK
// macro and after test_fix_01.inc (fix_01_source). Made-up account data only.
#include "../src/page_identity.hpp"
#include "test_shared.hpp"

#include <cstdlib>

// The scripts on fake pages. argv[2] is a folder with the script files. One line per page and script set:
// what the page reads afterwards.
static const char* const kFix23Driver = R"JS(
const fs = require("fs"), vm = require("vm"), dir = process.argv[2];
const read = (n) => fs.readFileSync(dir + "/" + n, "utf8");
function page(protocol, host, framed) {
    const w = { events: [], stored: {}, console };
    w.window = w;
    w.top = framed ? {} : w;
    w.location = { protocol, hostname: host, origin: protocol === "perow:" ? "null" : protocol + "//" + host,
                   href: protocol + "//" + host + "/a.html" };
    w.URL = URL;
    w.localStorage = { setItem: (k, v) => { w.stored[k] = v; }, removeItem: (k) => { delete w.stored[k]; } };
    w.CustomEvent = function (type) { this.type = type; };
    w.dispatchEvent = (e) => { w.events.push(e.type); };
    vm.createContext(w);
    return w;
}
const pages = {
    site: ["https:", "example.org"], frame: ["https:", "example.org", true], project: ["https:", "horeyeus.com"],
    "project-frame": ["https:", "horeyeus.com", true], "project-http": ["http:", "horeyeus.com"],
    "look-alike": ["https:", "horeyeus.com.example.org"], "look-alike-2": ["https:", "nothoreyeus.com"],
    subdomain: ["https:", "www.horeyeus.com"], "other-port": ["https:", "horeyeus.com:8443"], perow: ["perow:", "home"],
};
const seen = (w) => {
    const a = w.__HOREYEUS_ACCOUNT__, b = w.__HOREYEUS_BROWSER__ || {};
    return [a ? (a.signedIn ? a.username : "signed-out") : "-", w.__HOREYEUS_THEME__ || "-", b.version || "-",
            "__HOREYEUS_VIM_MODE__" in w ? "switches" : "-", b.product || "-", b.bridge ? "bridge" : "-",
            w.stored.horeyeus_comm_token || "-", w.events.join("+") || "-", w.__HOREYEUS_SKIN__ ? "skin" : "-"].join(" ");
};
for (const [name, p] of Object.entries(pages)) {
    let w = page(...p);
    vm.runInContext(read("web.js"), w);
    vm.runInContext(read("own.js"), w);
    console.log(name + " in: " + seen(w));
    w = page(...p);
    vm.runInContext(read("web.js"), w);
    vm.runInContext(read("own-out.js"), w);
    console.log(name + " out: " + seen(w));
    w = page(...p);
    vm.runInContext(read("sign-in.js"), w);
    console.log(name + " sync: " + seen(w));
    w.stored.horeyeus_comm_token = "old";
    w.events = [];
    delete w.__HOREYEUS_ACCOUNT__;
    vm.runInContext(read("sign-out.js"), w);
    console.log(name + " off: " + seen(w));
    w = page(...p);
    w.document = { querySelectorAll: () => [], createElement: () => ({ setAttribute() {} }), head: { appendChild() {} } };
    vm.runInContext(read("apply.js"), w);
    console.log(name + " apply: " + Object.getOwnPropertyNames(w).filter((n) => /horeyeusExt/i.test(n)).length);
    w = page(...p);
    vm.runInContext(read("ext.js"), w);
    console.log(name + " ext: " + (w.__HOREYEUS_SKIN__ ? "skin" : "-"));
}

// The boot script: the switches are its own, a change reaches it as an event, the page reads nothing.
const sent = [], heard = [];
const w = page("https:", "example.org");
const listen = (type, fn) => heard.push({ type, fn });
w.addEventListener = listen;
w.document = { addEventListener: listen, getElementById: () => null, querySelectorAll: () => [] };
w.webkit = { messageHandlers: { horeyeus: { postMessage: (m) => sent.push(m) } } };
w.performance = { getEntriesByType: () => [] };
vm.runInContext(read("boot.js"), w);
const colon = () => {
    sent.length = 0;
    const e = { key: ":", target: {}, preventDefault() {}, stopPropagation() {} };
    heard.filter((h) => h.type === "keydown").forEach((h) => h.fn(e));
    return sent.includes("open_cmd") ? "prompt" : "none";
};
console.log("boot on: " + colon() + " " + ("__HOREYEUS_VIM_MODE__" in w) + " " + ("__HOREYEUS_AUTO_FS_VIDEO__" in w));
const change = (file) => vm.runInContext(read(file), vm.createContext({
    UIEvent: function (type, init) { this.type = type; this.detail = init.detail; },
    document: { dispatchEvent: (e) => heard.filter((h) => h.type === e.type).forEach((h) => h.fn(e)) },
}));
change("switch-off.js");
console.log("boot switched off: " + colon());
change("switch-on.js");
console.log("boot switched on: " + colon());
)JS";

static int run_fix_23_runtime_tests(const horeyeus::UserConfig& cfg, const horeyeus::AccountSession& account) {
#if defined(__linux__)
    namespace pi = horeyeus::page_identity;
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix 23: no node here, the page scripts are not run\n";
        return 0;
    }
    const fs::path dir = test_tmp_path("fix23-scripts");
    fs::create_directories(dir);
    const auto put = [&dir](const char* name, const std::string& text) { std::ofstream(dir / name, std::ios::binary) << text; };
    horeyeus::HoreyeusExtension ext;
    ext.id = "probe-ext";
    ext.enabled = true;
    ext.global = false;
    ext.site_pattern = "example.org";
    horeyeus::UserConfig off = cfg;
    off.vim_mode_enabled = false;
    put("driver.js", kFix23Driver);
    put("web.js", pi::web_script());
    put("own.js", pi::own_script(cfg, account, true));
    put("own-out.js", pi::own_script(cfg, horeyeus::AccountSession{}, false));
    put("sign-in.js", pi::sign_in_script(account));
    put("sign-out.js", pi::sign_out_script(account.api_origin));
    put("ext.js", "(function(){try{var href=String(location.href||''),on=false;\non = on || (function(){\n" +
                      horeyeus::ExtensionsManager::match_site_js(ext) +
                      "return matchSite();\n})();\nif(on){window.__HOREYEUS_SKIN__={source:'browser'};}\n}catch(_){}})();");
    put("apply.js", horeyeus::ExtensionsManager::build_live_apply_script(ext));
    put("boot.js", pi::boot_script(horeyeus::kBootUserScript, cfg));
    put("switch-off.js", pi::switches_changed_script(off));
    put("switch-on.js", pi::switches_changed_script(cfg));
    const fs::path out = test_tmp_path("fix23-out.txt");
    const std::string run = "node '" + (dir / "driver.js").string() + "' '" + dir.string() + "' >'" + out.string() + "' 2>&1";
    const int status = std::system(run.c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said = "\n" + std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    CHECK(status == 0, "fix 23: the page scripts run:" + said);
    const auto has = [&said](const std::string& line) { return said.find("\n" + line + "\n") != std::string::npos; };
    const std::string version = horeyeus::updater::kHorEyeUsVersion;

    for (const char* name : {"site", "frame", "project-frame", "project-http", "look-alike", "look-alike-2", "subdomain", "other-port"}) {
        const std::string n = name;
        CHECK(has(n + " in: - - - - HorEYEuS bridge - - -"), "fix 23: " + n + " learns product and bridge only, signed in" + said);
        CHECK(has(n + " out: - - - - HorEYEuS bridge - - -"), "fix 23: " + n + " learns nothing of a signed-out account" + said);
        CHECK(has(n + " sync: - - - - - - - - -"), "fix 23: the sign-in script does nothing on " + n + said);
        CHECK(has(n + " off: - - - - - - old - -"), "fix 23: the sign-out script does nothing on " + n + said);
    }
    for (const char* name : {"project", "perow"}) {
        const std::string n = name;
        const std::string skin = horeyeus::reskin::build_skin_json(cfg).empty() || n != "perow" ? "-" : "skin";
        CHECK(said.find("\n" + n + " in: probe_user_23 solarized " + version + " switches HorEYEuS bridge - horeyeus-theme-change") !=
                  std::string::npos, "fix 23: " + n + " reads account, theme, version and switches" + said);
        CHECK(said.find("\n" + n + " out: signed-out solarized " + version + " switches HorEYEuS bridge") != std::string::npos,
              "fix 23: " + n + " reads that nobody is signed in" + said);
        CHECK(has(n + " sync: probe_user_23 - - - - - probe_token_23 horeyeus-account-change -"), "fix 23: sign-in reaches " + n + said);
        CHECK(has(n + " off: signed-out - - - - - - - -"), "fix 23: sign-out reaches " + n + said);
    }
    CHECK(has("site ext: skin") && has("frame ext: skin"), "fix 23: an extension's own website gets the skin" + said);
    CHECK(has("project ext: -") && has("look-alike ext: -") && has("perow ext: -"), "fix 23: no skin where no extension is active" + said);
    CHECK(has("site apply: 2") && has("project apply: 0") && has("look-alike apply: 0"),
          "fix 23: a website without an active extension learns nothing of the extensions" + said);
    CHECK(has("boot on: prompt false false"), "fix 23: the boot script has the switches, the page does not" + said);
    CHECK(has("boot switched off: none"), "fix 23: an open page learns that vim mode was switched off" + said);
    CHECK(has("boot switched on: prompt"), "fix 23: an open page learns that vim mode was switched on" + said);
#else
    (void)cfg;
    (void)account;
#endif
    return 0;
}

static int run_fix_23_tests() {
    namespace pi = horeyeus::page_identity;
    horeyeus::UserConfig cfg;
    cfg.set_theme_by_name("solarized");
    cfg.vim_mode_enabled = true;
    cfg.auto_fullscreen_videos = true;
    horeyeus::AccountSession account;
    account.username = "probe_user_23";
    account.token = "probe_token_23";
    account.karma = 7;
    account.api_origin = "https://horeyeus.com";
    CHECK(cfg.theme_name() == "solarized", "fix 23: the test theme is set");

    CHECK(pi::project_origin("https://horeyeus.com") == "https://horeyeus.com", "fix 23: the project's website");
    CHECK(pi::project_origin("") == "https://horeyeus.com", "fix 23: an empty address is the project's website");
    CHECK(pi::project_origin("https://HorEyeUs.com:443/api/") == "https://horeyeus.com", "fix 23: written as location.origin does");
    CHECK(pi::project_origin("http://horeyeus.com").empty(), "fix 23: never over http");

    const std::string origin = "https://horeyeus.com";
    CHECK(pi::may_tell("https://horeyeus.com/forum", origin, false) && pi::may_tell("perow://home/", origin, false),
          "fix 23: the project's website and PEROW's pages may be told");
    CHECK(!pi::may_tell("https://horeyeus.com/forum", origin, true) && !pi::may_tell("perow://home/", origin, true),
          "fix 23: never in an isolated or Tor tab");
    for (const char* other : {"", "https://example.org/", "http://horeyeus.com/", "https://horeyeus.com.example.org/",
                              "https://horeyeus.com:8443/", "https://example.org/?https://horeyeus.com"})
        CHECK(!pi::may_tell(other, origin, false), std::string("fix 23: not told: ") + other);
    CHECK(!pi::may_tell("https://horeyeus.com/", "", false), "fix 23: no https project website, no website at all");

    CHECK((pi::allow_list(origin) == std::vector<std::string>{"perow://*/*", "https://horeyeus.com/*"}), "fix 23: the allow list");
    CHECK((pi::allow_list("") == std::vector<std::string>{"perow://*/*"}), "fix 23: the allow list without a website");

    // What reaches any website: no name, token, theme or version in the text.
    for (const std::string& text : {pi::web_script(), pi::boot_script(horeyeus::kBootUserScript, cfg), pi::switches_changed_script(cfg)}) {
        for (const std::string& secret : {std::string("probe_user_23"), std::string("probe_token_23"), std::string("solarized"),
                                          std::string(horeyeus::updater::kHorEyeUsVersion), std::string("__HOREYEUS_ACCOUNT__=")})
            CHECK(text.find(secret) == std::string::npos, "fix 23: a script for every website holds no " + secret);
    }
    const std::string boot = pi::boot_script(horeyeus::kBootUserScript, cfg);
    CHECK(boot.find("{vim:true,autoFs:true,smooth:true}") != std::string::npos && boot.find("/*perow-") == std::string::npos,
          "fix 23: the boot script is filled in");

    const std::string ua = pi::user_agent(horeyeus::updater::kHorEyeUsVersion);
    CHECK(ua.find("Theme") == std::string::npos && ua.find("PEROW/") != std::string::npos && ua.find(" Horeyeus/") != std::string::npos,
          "fix 23: the user agent names product and version, no theme");

    // The browser writes the account, theme and version nowhere else.
    const std::string browser = fix_01_source("browser_ui.cpp");
    for (const char* gone : {"__HOREYEUS_ACCOUNT__", "__HOREYEUS_THEME__", "__HOREYEUS_BROWSER__", "Theme/"})
        CHECK(browser.find(gone) == std::string::npos, std::string("fix 23: browser_ui.cpp no longer writes ") + gone);

    CHECK(browser.find("origin_of_url(committed_uri(sender->web_view)) != allowed_proj_origin) return;") != std::string::npos,
          "fix 23: sign-in and sign-out are taken only from the page shown, not from one that is still loading");

    // Which pages have an active extension.
    const horeyeus::ExtensionsManager none;
    CHECK(!none.active_on("https://example.org/") && none.build_if_active_script("x();").empty(),
          "fix 23: no enabled extension, nothing for a website");
    CHECK(horeyeus::ExtensionsManager::build_live_remove_script("a").find("delete window.__HOREYEUS_SKIN__") != std::string::npos,
          "fix 23: removing the last extension of a page takes the skin along");

    return run_fix_23_runtime_tests(cfg, account);
}
