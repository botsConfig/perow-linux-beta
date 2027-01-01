// Tests of fix 22 of 2.9.0 (the browser died when a form without a text field was sent). Included by tests/test_suite.cpp
// after the CHECK macro and after test_fix_01.inc (fix_01_source).
#include "../src/gtk_save_login.hpp"
#include "test_shared.hpp"

#include <cstdlib>

// The two page scripts on a fake page: argv[2] is the listener, argv[3] the scan. Each line of the output is one case and
// the answer of the scan.
static const char* const kFix22Driver = R"JS(
const fs = require("fs"), vm = require("vm");
const listen = fs.readFileSync(process.argv[2], "utf8"), scan = fs.readFileSync(process.argv[3], "utf8");
const input = (form, type, value, autocomplete) =>
    ({ form, type, value, tagName: "INPUT", getAttribute: (n) => n === "autocomplete" ? autocomplete || null : null });
function page(inputs, protocol = "https:") {
    const w = { time: 100, heard: [], location: { protocol, host: "example.com" } };
    w.window = w;
    w.performance = { now: () => w.time };
    w.addEventListener = (type, fn, capture) => w.heard.push({ type, fn, capture });
    w.document = { querySelectorAll: (q) => q === "input" ? inputs : [] };
    vm.createContext(w);
    return w;
}
const open = (inputs, protocol) => { const w = page(inputs, protocol); vm.runInContext(listen, w); return w; };
const fire = (w, type, target, more) => {
    const e = Object.assign({ type, target, isTrusted: true, composedPath: () => [target] }, more);
    w.heard.filter((h) => h.type === type).forEach((h) => h.fn(e));
};
const say = (name, w, later = 10) => { w.time += later; console.log(name + "=" + vm.runInContext(scan, w)); };
// What a person does: a click on the button, and the form goes.
const send = (w, form) => { fire(w, "click", {}); fire(w, "submit", form); };

const login = {}, other = {}, search = {};
const user = input(login, "email", "me@x.org"), pass = input(login, "password", "pw-one");
const form = [user, pass];
const two = [input(search, "text", "shoes"), ...form, input(other, "text", "bob"), input(other, "password", "pw-two")];
let w;
w = open(form); send(w, login); say("sent", w);
say("again", w);
w = open(form); fire(w, "submit", login); say("script-sent", w);
w = open(form); say("by-itself", w);
w = open(form); fire(w, "submit", login, { isTrusted: false }); say("made-up-submit", w);
w = open(form); fire(w, "click", pass, { isTrusted: false }); say("made-up-click", w);
w = open(form); fire(w, "click", pass, { isTrusted: false }); fire(w, "submit", login); say("made-up-click-sent", w);
w = open(form); fire(w, "click", {}); say("click", w);
w = open(form); fire(w, "keydown", pass, { key: "Enter" }); say("enter", w);
w = open(form); fire(w, "keydown", pass, { key: "a" }); say("other-key", w);
w = open(form); fire(w, "keydown", { tagName: "BODY" }, { key: "Enter" }); say("enter-outside", w);
w = open(form); send(w, login); say("just-in-time", w, 5000);
w = open(form); send(w, login); say("too-late", w, 5001);
w = open(form); fire(w, "click", pass); say("click-too-late", w, 5001);
w = open(form); fire(w, "submit", login); w.time += 6000; fire(w, "click", {}); say("old-submit-new-click", w);
w = open(form); send(w, login); say("slow-check", w, 3000);
w = open(two); send(w, other); say("second-form", w);
w = open(two); send(w, search); say("search-sent", w);
w = open(two); fire(w, "click", {}); say("two-filled", w);
w = open([...form, input(other, "password", "")]); fire(w, "click", {}); say("one-filled", w);
w = open([input(login, "password", "")]); fire(w, "click", {}); say("nothing-typed", w);
w = open([input(login, "text", "me"), input(login, "password", "123456", "one-time-code")]); send(w, login); say("code", w);
w = open([input(login, "password", "x".repeat(3000))]); send(w, login); say("long", w);
w = open(form, "perow:"); fire(w, "click", {}); say("own-page", w);
console.log("own-page-listens=" + w.heard.length);
w = page(form); say("no-listener", w);
w = open(form);
console.log("capture=" + w.heard.map((h) => h.type + ":" + h.capture).join(","));
)JS";

static int run_fix_22_script_tests() {
#if defined(__linux__)
    namespace sl = horeyeus::save_login;
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix 22: no node here, the page scripts are not run\n";
        return 0;
    }
    const fs::path driver = test_tmp_path("fix22-driver.js"), listen = test_tmp_path("fix22-listen.js"),
                   scan = test_tmp_path("fix22-scan.js"), out = test_tmp_path("fix22-out.txt");
    std::ofstream(driver, std::ios::binary) << kFix22Driver;
    std::ofstream(listen, std::ios::binary) << sl::listen_script();
    std::ofstream(scan, std::ios::binary) << sl::scan_script();
    const std::string run = "node '" + driver.string() + "' '" + listen.string() + "' '" + scan.string() + "' >'" + out.string() + "' 2>&1";
    const int status = std::system(run.c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said = "\n" + std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    CHECK(status == 0, "fix 22: the page scripts run:" + said);
    const auto answer = [&](const std::string& name) {
        const size_t at = said.find("\n" + name + "=");
        if (at == std::string::npos) return std::string("(missing)");
        const size_t from = at + name.size() + 2;
        return said.substr(from, said.find('\n', from) - from);
    };
    const auto offered = [&](const std::string& name, const std::string& user, const std::string& password) {
        sl::Login got;
        return sl::pick("https://example.com/in", answer(name), got) && got.user == user && got.password == password;
    };
    CHECK(offered("sent", "me@x.org", "pw-one"), "fix 22: the form of a submit event" + said);
    for (const char* name : {"script-sent", "made-up-click-sent", "again"})
        CHECK(answer(name).empty(), std::string("fix 22: a form a script sent, and one action twice: ") + name + said);
    for (const char* name : {"click", "enter", "just-in-time", "slow-check", "old-submit-new-click", "one-filled"})
        CHECK(offered(name, "me@x.org", "pw-one"), std::string("fix 22: the filled password form: ") + name + said);
    CHECK(offered("second-form", "bob", "pw-two"), "fix 22: the sent form, not another one of the page" + said);
    for (const char* name : {"by-itself", "made-up-submit", "made-up-click", "other-key", "enter-outside", "too-late",
                             "click-too-late", "search-sent", "two-filled", "nothing-typed", "code", "own-page", "no-listener"})
        CHECK(answer(name).empty(), std::string("fix 22: no answer: ") + name + said);
    sl::Login got;
    CHECK(answer("long").find(std::string(1025, 'x') + "\"") != std::string::npos &&
              answer("long").find(std::string(1026, 'x')) == std::string::npos && !sl::pick("https://example.com/", answer("long"), got),
          "fix 22: a long value is cut and then refused");
    CHECK(answer("own-page-listens") == "0", "fix 22: nothing listens on a page of the browser itself");
    CHECK(answer("capture") == "submit:true,click:true,keydown:true", "fix 22: heard before the page's handlers" + said);
#endif
    return 0;
}

static int run_fix_22_tests() {
    // ---- the two functions that crash are gone, and stay gone ----
    const fs::path src = fs::path(__FILE__).parent_path().parent_path() / "src";
    const std::string prefix = "webkit_form_submission_request_";
    const std::string listing = prefix + "list_text_fields", getting = prefix + "get_text_fields";
    size_t read = 0;
    std::string named;
    for (const auto& entry : fs::recursive_directory_iterator(src)) {
        if (!entry.is_regular_file()) continue;
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        ++read;
        if (text.find(listing) != std::string::npos || text.find(getting) != std::string::npos)
            named += " " + entry.path().filename().string();
    }
    CHECK(read > 100 && named.empty(), "fix 22: no file in src/ names the functions that crash:" + named);

    // ---- GTK code: the wiring is read from the source, the behaviour is seen in the browser ----
    const std::string gtk = fix_01_source("gtk_save_login.hpp"), browser = fix_01_source("browser_ui.cpp");
    CHECK(gtk.find("register_script_message_handler_in_world(manager, \"perowVault\", kWorld)") != std::string::npos,
          "fix 22: the script world keeps what the listener remembers");
    CHECK(gtk.find("webkit_user_script_new_for_world(source.c_str(), WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,") != std::string::npos &&
              gtk.find("WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, kWorld,") != std::string::npos,
          "fix 22: the listener is in the main frame only, from the start of the document");
    CHECK(std::string(horeyeus::save_login_ui::kWorld) == "horeyeus_vault", "fix 22: in the world of the vault");
    const size_t hook = browser.find("save_login_ui::watch(manager);");
    CHECK(hook != std::string::npos && hook > 400 &&
              browser.substr(hook - 400, 400).find("!t->isolated && !t->tor_enabled && !config_.tor_whole_browser") != std::string::npos,
          "fix 22: no listener in a private tab");
    const size_t udp = browser.find("if (std::any_of(tabs_.begin(), tabs_.end(), [manager](const auto& t) { return t->udp &&");
    CHECK(udp != std::string::npos && udp < hook, "fix 22: nor in a goudp tab, which is left out before every script");

    return run_fix_22_script_tests();
}
