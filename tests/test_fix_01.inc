// Tests of fix 01 of 2.9.0. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/https_only.hpp"
#include "../src/page_finish.hpp"
#include "../src/reading_aids.hpp"

#include <cstdlib>

static std::string fix_01_source(const char* name) {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Just enough of a DOM for the page runtime: argv[2] is kRuntimeJs, argv[3] what ui_i18n::page_script("de") gives.
static const char* const kFix01Driver = R"JS(
const fs = require("fs");
const runtime = fs.readFileSync(process.argv[2], "utf8"), injected = fs.readFileSync(process.argv[3], "utf8");
class Node {
  constructor(doc) { this.ownerDocument = doc; this.parentNode = null; this.childNodes = []; }
  get firstChild() { return this.childNodes[0] || null; }
  get nextSibling() { const p = this.parentNode; return p ? p.childNodes[p.childNodes.indexOf(this) + 1] || null : null; }
  appendChild(n) { if (n.parentNode) n.parentNode.removeChild(n); n.parentNode = this; this.childNodes.push(n); return n; }
  removeChild(n) { this.childNodes.splice(this.childNodes.indexOf(n), 1); n.parentNode = null; return n; }
  get textContent() { return this.nodeType === 3 ? this.nodeValue : this.childNodes.map(c => c.textContent).join(""); }
  set textContent(v) { while (this.firstChild) this.removeChild(this.firstChild); this.appendChild(this.ownerDocument.createTextNode(v)); }
}
class Text extends Node { constructor(doc, v) { super(doc); this.nodeType = 3; this.nodeValue = v; } }
class Element extends Node {
  constructor(doc, tag) { super(doc); this.nodeType = 1; this.tagName = tag.toUpperCase(); this.a = {}; this.style = {}; this.classList = { add() {}, remove() {} }; }
  getAttribute(n) { return n in this.a ? this.a[n] : null; }
  setAttribute(n, v) { this.a[n] = String(v); }
  hasAttribute(n) { return n in this.a; }
  getElementsByTagName() { const out = []; (function go(e) { for (const c of e.childNodes) if (c.nodeType === 1) { out.push(c); go(c); } })(this); return out; }
  contains(n) { for (; n; n = n.parentNode) if (n === this) return true; return false; }
}
function page(title) {
  const doc = { nodeType: 9, readyState: "complete", addEventListener() {}, getElementById: () => null, querySelector: () => null };
  doc.createElement = t => new Element(doc, t);
  doc.createTextNode = v => new Text(doc, v);
  doc.documentElement = doc.createElement("html");
  doc.head = doc.documentElement.appendChild(doc.createElement("head"));
  doc.body = doc.documentElement.appendChild(doc.createElement("body"));
  const t = doc.head.appendChild(doc.createElement("title"));
  t.textContent = title;
  Object.defineProperty(doc, "title", { get: () => t.textContent, set: v => { t.textContent = v; } });
  return doc;
}
function el(doc, tag, attrs, ...kids) {
  const e = doc.createElement(tag);
  for (const k in attrs) e.setAttribute(k, attrs[k]);
  for (const c of kids) e.appendChild(typeof c === "string" ? doc.createTextNode(c) : c);
  return doc.body.appendChild(e);
}
// A website's address with ?lang= and a stored language of its own.
function win(doc) {
  const w = { document: doc, storage: 0, location: { search: "?lang=fr", href: "https://a.example/?lang=fr" }, setTimeout() {} };
  w.localStorage = { getItem() { w.storage++; return "es"; }, setItem() { w.storage++; } };
  w.MutationObserver = function (cb) { w.changed = t => cb([{ type: "childList", target: t }]); this.observe = () => {}; this.takeRecords = () => []; };
  return w;
}
const run = (code, w) => new Function("window", "module", code)(w, undefined);
const say = (name, got, want) => console.log(got === want ? "ok " + name : "no " + name + ": " + JSON.stringify(got));

const long = "x".repeat(800);
const doc = page("Page 2"), w = win(doc);
w.__HOREYEUS_FORCE_LANG__ = "de";
w.__HOREYEUS_NO_LANG_PICKER__ = 1;
w.__HOREYEUS_I18N__ = { lang: "de", d: {
  "{1} blocked": "{1} blockiert", "At least {1} blocked": "Mindestens {1} blockiert", "Blocking for {1}": "Gesperrt: {1}",
  "Turn {t1} off": "{t1} ausschalten", "Dark mode": "Dunkelmodus", "{1} of {2} on {t3}": "{t3}: {2} / {1}",
  "{1} of {2}": "{1} von {2}", "<1>{1}</1> was stopped": "Gestoppt wurde <1>{1}</1>", "Version {1}": "Version {1} (neu)",
  "Page {1}": "Page {1}!", "Delete": "L\u00f6schen", "Note for {1}": "Notiz f\u00fcr {1}", "{1}{2} touching": "nie" } };
w.__HOREYEUS_I18N__.d[long + " {1}"] = "nie {1}";

const least = el(doc, "p", {}, "At least 7 blocked");
const odd = el(doc, "p", {}, "Blocking for x<y&z $& $1 {t1}");
const marked = el(doc, "p", {}, "Blocking for ", (() => { const b = doc.createElement("b"); b.textContent = "a.example"; return b; })());
const off = el(doc, "p", {}, "Turn Dark mode off"), unknown = el(doc, "p", {}, "Turn Night mode off");
const three = el(doc, "p", {}, "3 of 5 on Dark mode"), two = el(doc, "p", {}, "3 of 5"), bank = el(doc, "p", {}, "Bank of England");
const b = doc.createElement("b");
b.textContent = "ads.example";
const stopped = el(doc, "p", {}, b, " was stopped");
const fits = el(doc, "p", {}, "Blocking for " + "y".repeat(300)), over = el(doc, "p", {}, "Blocking for " + "y".repeat(301));
const huge = el(doc, "p", {}, long + " " + "y".repeat(250)), touching = el(doc, "p", {}, "ab touching");
const version = el(doc, "span", {}, "Version 3");
const field = el(doc, "textarea", { placeholder: "Delete", title: "Delete", "aria-label": "Note for Ann" }, "Delete");
const own = el(doc, "textarea", { placeholder: "Delete", translate: "no" }, "Delete");

run(runtime, w);
say("number", least.textContent, "Mindestens 7 blockiert");
say("as-it-is", odd.textContent, "Gesperrt: x<y&z $& $1 {t1}");
say("markup-not-captured", marked.textContent + marked.childNodes.length, "Blocking for a.example2");
say("looked-up", off.textContent + "|" + unknown.textContent, "Dunkelmodus ausschalten|Night mode ausschalten");
say("other-order", three.textContent, "Dunkelmodus: 5 / 3");
say("numbers-only", two.textContent + "|" + bank.textContent, "3 von 5|Bank of England");
say("inside-markup", stopped.textContent + "|" + (stopped.childNodes[1] === b), "Gestoppt wurde ads.example|true");
say("value-length", [fits.textContent.slice(0, 10), over.textContent.slice(0, 12), huge.textContent.slice(0, 3), touching.textContent].join("|"),
    "Gesperrt: |Blocking for|xxx|ab touching");
say("field", [field.getAttribute("placeholder"), field.getAttribute("title"), field.getAttribute("aria-label"), field.textContent].join("|"),
    "L\u00f6schen|L\u00f6schen|Notiz f\u00fcr Ann|Delete");
say("field-opted-out", own.getAttribute("placeholder") + "|" + field.getAttribute("title"), "Delete|L\u00f6schen");
say("title-once", doc.title, "Page 2!");
w.changed(version); w.changed(doc.body); w.changed(doc.documentElement);
const copy = el(doc, "span", {}, version.textContent);
w.changed(copy);
say("not-twice", version.textContent + "|" + copy.textContent + "|" + doc.title, "Version 3 (neu)|Version 3 (neu)|Page 2!");
const holder = el(doc, "div", { translate: "no" }), name = doc.createElement("span");
name.textContent = "At least 7 blocked";
holder.appendChild(name);
w.changed(name); w.changed(holder);
say("opted-out-parent", name.textContent, "At least 7 blocked");
const many = el(doc, "p", {}, "1,204 of 57");
w.changed(many);
say("long-numbers", many.textContent, "1,204 von 57");
least.textContent = "At least 9 blocked";
w.changed(least);
say("later-change", least.textContent, "Mindestens 9 blockiert");
say("api-t", w.HoreyeusI18n.t("At least 5 blocked") + "|" + w.HoreyeusI18n.t("Nothing"), "Mindestens 5 blockiert|Nothing");
say("forced-wins", w.HoreyeusI18n.lang + doc.documentElement.getAttribute("lang") + w.storage, "dede0");

const doc2 = page("x"), w2 = win(doc2);
const list = el(doc2, "p", {}, "Reading list");
run(injected, w2);
say("injected", list.textContent + "|" + w2.storage, "Leseliste|0");
)JS";

static int run_fix_01_runtime_tests() {
#if defined(__linux__)
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix 01: no node here, the page runtime is not run\n";
        return 0;
    }
    const fs::path driver = test_tmp_path("fix01-driver.js"), runtime = test_tmp_path("fix01-runtime.js"),
                   injected = test_tmp_path("fix01-injected.js"), out = test_tmp_path("fix01-out.txt");
    std::ofstream(driver, std::ios::binary) << kFix01Driver;
    std::ofstream(runtime, std::ios::binary) << horeyeus::ui_i18n_data::join(horeyeus::ui_i18n_data::kRuntimeJs);
    std::ofstream(injected, std::ios::binary) << horeyeus::ui_i18n::page_script("de");
    const std::string run = "node '" + driver.string() + "' '" + runtime.string() + "' '" + injected.string() + "' >'" + out.string() + "' 2>&1";
    const int status = std::system(run.c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said = "\n" + std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    CHECK(status == 0, "fix 01: the runtime script runs:" + said);
    for (const char* name : {"number", "as-it-is", "markup-not-captured", "looked-up", "other-order", "numbers-only", "inside-markup",
                             "value-length", "field", "field-opted-out", "title-once", "not-twice", "later-change", "api-t",
                             "forced-wins", "injected", "opted-out-parent", "long-numbers"})
        CHECK(said.find(std::string("\nok ") + name + "\n") != std::string::npos, std::string("fix 01: page runtime, ") + name + said);
#endif
    return 0;
}

static int run_fix_01_tests() {
    namespace ui_i18n = horeyeus::ui_i18n;

    // ---- the three pages that are loaded from a string ----
    const std::string browser = fix_01_source("browser_ui.cpp"), https = fix_01_source("gtk_https_only.hpp");
    horeyeus::UserConfig de, en;
    de.ui_language = "de";
    const std::string error = horeyeus::build_load_error_page_html(en, "https://a.example/?lang=fr", "not found");
    const std::string fallback = horeyeus::build_http_fallback_page_html(en, "https://a.example/", "http://a.example/");
    const std::string only = horeyeus::https_only::page_html(en, "http://a.example/");
    const std::string forced = "window.__HOREYEUS_FORCE_LANG__=\"de\";window.__HOREYEUS_NO_LANG_PICKER__=1;";
    bool carried = true, unchanged = true;
    for (const std::string& page : {error, fallback, only}) {
        carried = carried && horeyeus::finish_builtin_page(page, de, false).find(forced) != std::string::npos;
        unchanged = unchanged && horeyeus::finish_builtin_page(page, en, false) == horeyeus::corners::apply_to_page(page, en.corner_style);  // corners only
    }
    CHECK(browser.find("finish_builtin_page(build_http_fallback_page_html(app->config_, uri, *fb), app->config_, false)") != std::string::npos &&
              carried && unchanged,
          "fix 01: the page without a secure connection gets the language");
    CHECK(browser.find("load_html(view, finish_builtin_page(html, app->config_, false).c_str(), uri.c_str())") != std::string::npos &&
              carried && unchanged,
          "fix 01: the error page gets the language");
    CHECK(https.find("load_html(view, finish_builtin_page(https_only::page_html(cfg, http_url), cfg, false).c_str()") != std::string::npos &&
              carried && unchanged,
          "fix 01: the HTTPS-only page gets the language");
    const std::string script = ui_i18n::page_script("de");
    CHECK(ui_i18n::page_script("en").empty() && script.find(forced) != std::string::npos && script.find("<script>") == std::string::npos &&
              script.find("</script>") == std::string::npos &&
              browser.find("ui_i18n::page_script(app->config_.ui_language)") != std::string::npos,
          "fix 01: with the JavaScript blocker on, the browser runs the language scripts itself");

    // ---- the line under "Make websites dark" ----
#if defined(__linux__)
    horeyeus::UserConfig cfg;
    cfg.aid_contrast = true;
    horeyeus::ExtensionsManager exts;
    const std::string settings = horeyeus::build_settings_page_html(cfg, exts, "browsing", nullptr, horeyeus::AccountSession(), true);
    CHECK(settings.find("turn it off if one does.</span><span class=\"row-desc\" id=\"aid-dark-note\">High contrast is on, so it "
                        "decides the colours.</span></div>") != std::string::npos,
          "fix 01: the note is an element of its own under the description");
#endif

    // ---- page patterns are no texts of the browser's own, and the text list knows them ----
    ui_i18n::detail::Table table;
    ui_i18n::detail::add_pairs(table, "\"Blocked {1}\":\"a {1}\",\"For {t2}\":\"b {t2}\",\"Plain {x}\":\"c\",", 0, false);
    CHECK(table.exact.size() == 1 && table.exact.count("Plain {x}") && table.patterns.empty(),
          "fix 01: a page pattern is not a text the browser draws");
    std::vector<std::string> marks;
    CHECK(n1_10b_marks("{t2} of {1} <3/>", marks) && marks == std::vector<std::string>({"<3/>", "{1}", "{t2}"}),
          "fix 01: {1} and {t1} are placeholders of the text list");
    std::set<std::string> done, done2;
    CHECK(n1_10b_entries("\"{1} a\":\"{2} b\",", {"{1} a"}, false, done).find("other placeholders") == 0 &&
              n1_10b_entries("\"{1}{t2} a\":\"{1} {t2} b\",", {"{1}{t2} a"}, false, done2).find("two values touch") == 0,
          "fix 01: the text list wants the same values, and not touching");
    return run_fix_01_runtime_tests();
}
