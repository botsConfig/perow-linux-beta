// Tests of fix fix2_14. Included by tests/test_suite.cpp after the CHECK macro.
// A text that is in no dictionary stays as it is; "Open {1}" must not take a whole sentence that begins with "Open".
static int run_fix2_14_tests() {
#if defined(__linux__)
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix2_14: no node here, the page runtime is not run\n";
        return 0;
    }
    const fs::path driver = test_tmp_path("fix2-14-driver.js"), runtime = test_tmp_path("fix2-14-runtime.js"), out = test_tmp_path("fix2-14-out.txt");
    std::ofstream(driver, std::ios::binary) << R"JS(
const code = require("fs").readFileSync(process.argv[2], "utf8");
const html = { nodeType: 1, tagName: "HTML", firstChild: null, childNodes: [], getAttribute: () => null, hasAttribute: () => false,
  setAttribute() {}, classList: { add() {}, remove() {} }, style: {}, getElementsByTagName: () => [], appendChild() {} };
const doc = { nodeType: 9, readyState: "complete", title: "", documentElement: html, head: html, body: html, addEventListener() {},
  getElementById: () => null, querySelector: () => null, createElement: () => html };
const w = { document: doc, location: { search: "", href: "perow://apps/" }, setTimeout() {}, localStorage: { getItem: () => null, setItem() {} },
  MutationObserver: function () { this.observe = () => {}; this.takeRecords = () => []; },
  __HOREYEUS_FORCE_LANG__: "de", __HOREYEUS_NO_LANG_PICKER__: 1,
  __HOREYEUS_I18N__: { lang: "de", d: { "Open {1}": "{1} \u00f6ffnen", "Failed: {1}": "Fehler: {1}", "Added {1}.": "{1} hinzugef\u00fcgt.",
    "Open a page and wait.": "Warten Sie." } } };
new Function("window", "module", code)(w, undefined);
const t = w.HoreyeusI18n.t, say = (name, text, want) => console.log((t(text) === want ? "ok " : "no ") + name + " " + JSON.stringify(t(text)));
say("sentence", "Open a website and choose Make this website an app in the menu.", "Open a website and choose Make this website an app in the menu.");
say("name", "Open St. Mary News", "St. Mary News \u00f6ffnen");
say("one-word", "Open Yahoo.", "Yahoo. \u00f6ffnen");
say("exact", "Open a page and wait.", "Warten Sie.");
say("reason", "Failed: The disk is full.", "Fehler: The disk is full.");
say("own-stop", "Added My page.", "My page hinzugef\u00fcgt.");
)JS";
    std::ofstream(runtime, std::ios::binary) << horeyeus::ui_i18n_data::join(horeyeus::ui_i18n_data::kRuntimeJs);
    const int status = std::system(("node '" + driver.string() + "' '" + runtime.string() + "' >'" + out.string() + "' 2>&1").c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said = "\n" + std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    CHECK(status == 0, "fix2_14: the page runtime runs:" + said);
    for (const char* name : {"sentence", "name", "one-word", "exact", "reason", "own-stop"})
        CHECK(said.find(std::string("\nok ") + name + " ") != std::string::npos, std::string("fix2_14: page runtime, ") + name + said);
#endif
    return 0;
}
