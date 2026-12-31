// Tests of fix 18 of 2.9.0: texts that page scripts write. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/clear_data_form.hpp"
#include "../src/community_pages.hpp"
#include "../src/ui_i18n.hpp"

#include <cstdlib>

namespace fix18 {

// argv: the runtime, the line of the clear-data script that writes the result, then per language the scripts a
// built-in page gets (ui_i18n::page_script).
static const char* const kDriver = R"JS(
const fs = require("fs");
const [runtimeFile, splitFile, ...files] = process.argv.slice(2);
const runtime = fs.readFileSync(runtimeFile, "utf8"), splitCode = fs.readFileSync(splitFile, "utf8");
class Node {
  constructor(doc) { this.ownerDocument = doc; this.parentNode = null; this.childNodes = []; }
  get firstChild() { return this.childNodes[0] || null; }
  get nextSibling() { const p = this.parentNode; return p ? p.childNodes[p.childNodes.indexOf(this) + 1] || null : null; }
  appendChild(n) { if (n.parentNode) n.parentNode.removeChild(n); n.parentNode = this; this.childNodes.push(n); return n; }
  removeChild(n) { this.childNodes.splice(this.childNodes.indexOf(n), 1); n.parentNode = null; return n; }
  get textContent() { return this.nodeType === 3 ? this.nodeValue : this.childNodes.map(c => c.textContent).join(""); }
  set textContent(v) { while (this.firstChild) this.removeChild(this.firstChild); if (v !== "") this.appendChild(this.ownerDocument.createTextNode(v)); }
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
function page() {
  const doc = { nodeType: 9, readyState: "complete", title: "", addEventListener() {}, getElementById: () => null, querySelector: () => null };
  doc.createElement = t => new Element(doc, t);
  doc.createTextNode = v => new Text(doc, v);
  doc.documentElement = doc.createElement("html");
  doc.head = doc.documentElement.appendChild(doc.createElement("head"));
  doc.body = doc.documentElement.appendChild(doc.createElement("body"));
  return doc;
}
const el = (doc, tag, ...kids) => {
  const e = doc.createElement(tag);
  for (const c of kids) e.appendChild(typeof c === "string" ? doc.createTextNode(c) : c);
  return e;
};
function open(code, lang) {
  const doc = page(), asked = [];
  const w = { document: doc, location: { search: "", href: "perow://x/" }, setTimeout() {}, localStorage: { getItem: () => null, setItem() {} } };
  w.alert = function () { asked.push([this === w, ...arguments]); };
  w.confirm = function () { asked.push([this === w, ...arguments]); return true; };
  w.prompt = function () { asked.push([this === w, ...arguments]); return "typed"; };
  w.own = [w.alert, w.confirm, w.prompt];
  w.MutationObserver = function (cb) { w.changed = t => cb([{ type: "childList", target: t }]); this.observe = () => {}; this.takeRecords = () => []; };
  if (lang === "en") { w.__HOREYEUS_FORCE_LANG__ = "en"; w.__HOREYEUS_NO_LANG_PICKER__ = 1; }
  new Function("window", "module", code)(w, undefined);
  return { w, doc, asked };
}

// What a page script writes, the entry that has to answer, and the values it carries over.
const samples = [
  ["No mode chosen"], ["Subscription: Claude Sonnet"], ["Working..."], ["Add an item first."], ["Saved. Vote sent."],
  ["RAM free 1.2 GB of 15.6 GB, 8 cores. Ollama is not installed.", "RAM free {1} GB of {2} GB, {3} cores. Ollama is not installed.", "1.2", "15.6", "8"],
  ["Free option unavailable: needs about 3.9 GB free RAM, you have 1.2 GB", "Free option unavailable: needs about {1} GB free RAM, you have {2} GB", "3.9", "1.2"],
  ["This week: $0.00 of $1.00 (resets 1.1.2027)", "This week: {1} of {2} (resets {3})", "$0.00", "$1.00", "1.1.2027"],
  ["Import bookmarks, history and passwords"], ["New tabs"], ["Select all other pages"],
  ["Saved 2 pages", "Saved {1} pages", "2"], ["3 of 10 tabs", "{1} of {2} tabs", "3", "10"],
  ["3 of 10 shortcuts", "{1} of {2} shortcuts", "3", "10"], ["Closed 3 tabs", "Closed {1} tabs", "3"],
  ["Close 12 files?", "Close {1} files?", "12"], ["Close 12 tabs of a.example?", "Close {1} tabs of {2}?", "12", "a.example"],
  ["Remove the 2FA secret for Settings?", "Remove the 2FA secret for {1}?", "Settings"],
  ["Installed History.", "Installed {1}.", "History"],
  ["Downloads is not an extension. Nothing was installed.", "{1} is not an extension. Nothing was installed.", "Downloads"],
  ["Removed Ctrl+T. This action has no shortcut now.", "Removed {1}. This action has no shortcut now.", "Ctrl+T"],
  ["12 items", "{1} items", "12"], ["Note, locked", "{t1}, locked", "Note"],
  ["Keyword (optional)"], ["Save your changes?"], ["Keep editing"], ["Past search"], ["That address cannot be used"],
  ["Replace your 3 bookmarks with the 5 from 1 May? Your current bookmarks are backed up first.",
   "Replace your {1} bookmarks with the {2} from {3}? Your current bookmarks are backed up first.", "3", "5", "1 May"]];
const fill = (d, key, values) => d[key].replace(/\{(t?)(\d+)\}/g, (m, t, n) => t ? d[values[n - 1]] : values[n - 1]);

for (const file of files) {
  const lang = /page-([a-z]{2})\b/.exec(file)[1];  // test_tmp_path adds its own tag after the name
  const say = (name, wrong) => console.log((wrong ? "no " : "ok ") + lang + " " + name + (wrong ? " " + wrong : ""));
  const { w, doc, asked } = open(fs.readFileSync(file, "utf8"), lang);
  const d = w.__HOREYEUS_I18N__.d, t = s => w.HoreyeusI18n.t(s);

  let wrong = "";
  for (const [text, key, ...values] of samples) {
    const k = key || text, got = t(text);
    if (!d[k] || got !== fill(d, k, values) || got === text && lang !== "es") wrong += " [" + text + " -> " + got + "]";
  }
  say("texts", wrong);

  // The three questions: looked up like the page's texts; a name in them stays, so does the typed value.
  const board = 'Delete the board "{1}"? This cannot be undone.', two = "Use at least 8 characters.\nThe two passwords differ.";
  const yes = w.confirm('Delete the board "Settings"? This cannot be undone.');
  w.confirm("Delete the password for Settings?");
  w.alert(two);
  const typed = w.prompt("Image address (https://...)", "Settings");
  w.alert();
  const want = JSON.stringify([[true, fill(d, board, ["Settings"])], [true, fill(d, "Delete the password for {1}?", ["Settings"])],
    [true, d["Use at least 8 characters."] + "\n" + d["The two passwords differ."]], [true, d["Image address (https://...)"], "Settings"], [true]]);
  say("dialogs", JSON.stringify(asked) === want && yes === true && typed === "typed" && fill(d, board, ["Settings"]).includes("Settings") &&
      d[board] !== board ? "" : JSON.stringify(asked));

  // Lines with an element inside are one entry each.
  const show = el(doc, "a", "Show it");
  const saved = doc.body.appendChild(el(doc, "p", "You already saved this address.", " ", show));
  const find = el(doc, "a", "Neuer Tab");
  const keys = doc.body.appendChild(el(doc, "p", "Ctrl+X now runs Find. It was the shortcut of ", find, "."));
  const author = el(doc, "span", "Settings");
  author.setAttribute("translate", "no");
  const who = doc.body.appendChild(el(doc, "span", "General", " \u00b7 by ", author));
  w.changed(doc.body);
  const one = d["You already saved this address. <1>Show it</1>"].replace(/<\/?1>/g, "");
  const run = fill(d, "{1} now runs {2}. It was the shortcut of <1>{3}</1>.", ["Ctrl+X", "Find", "Neuer Tab"]).replace(/<\/?1>/g, "");
  say("units", saved.textContent === one && saved.childNodes.includes(show) && keys.textContent === run && keys.childNodes.includes(find) &&
      who.textContent === d["General"] + " " + d["\u00b7 by"] + " Settings" ? "" : [saved.textContent, keys.textContent, who.textContent].join(" / "));

  // The line after "Delete browsing data": its parts are elements of their own.
  const line = doc.body.appendChild(doc.createElement("span"));
  const text = "Deleted from the last hour: browsing history, cached files. The whole download list was cleared.";
  new Function("text", "document", splitCode)(text, { getElementById: () => line, createElement: x => doc.createElement(x) });
  const before = line.textContent;
  w.changed(line);
  const after = d["Deleted from the last hour"] + ": " + d["browsing history"] + ", " + d["cached files"] + ". " +
      d["The whole download list was cleared"] + ".";
  say("cleared", before === text && line.textContent === after ? "" : before + " / " + line.textContent);
}

const english = open(runtime, "en"), w = english.w;
console.log(w.alert === w.own[0] && w.confirm === w.own[1] && w.prompt === w.own[2] ? "ok en untouched" : "no en untouched");
)JS";

static int run_runtime() {
#if defined(__linux__)
    namespace ui_i18n = horeyeus::ui_i18n;
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix 18: no node here, the page runtime is not run\n";
        return 0;
    }
    const std::string script = horeyeus::clear_data_form::script();
    const size_t from = script.find("var out=document.getElementById('clear-done-t')"), to = script.find("out.appendChild(s);});");
    CHECK(from != std::string::npos && to != std::string::npos && from < to, "fix 18: the clear-data line is written in parts");
    const auto write = [](const std::string& name, const std::string& text) {
        const fs::path path = test_tmp_path("fix18-" + name);
        std::ofstream(path, std::ios::binary) << text;
        return path.string();
    };
    const std::string driver = write("driver.js", kDriver),
                      runtime = write("runtime.js", horeyeus::ui_i18n_data::join(horeyeus::ui_i18n_data::kRuntimeJs)),
                      split = write("split.js", script.substr(from, to - from) + "out.appendChild(s);});");
    std::string run = "node '" + driver + "' '" + runtime + "' '" + split + "'";
    const std::vector<std::string> languages = {"de", "es", "fr", "ru", "zh"};
    for (const std::string& lang : languages) run += " '" + write("page-" + lang + ".js", ui_i18n::page_script(lang)) + "'";
    const fs::path out = test_tmp_path("fix18-out.txt");
    const int status = std::system((run + " >'" + out.string() + "' 2>&1").c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said = "\n" + std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    CHECK(status == 0, "fix 18: the runtime script runs:" + said.substr(0, 2000));
    const auto ok = [&](const std::string& what) { return said.find("\nok " + what + "\n") != std::string::npos; };
    const auto wrong = [&](const std::string& what) {
        const size_t at = said.find("\nno " + what);
        return at == std::string::npos ? std::string() : said.substr(at, 900);
    };
    for (const std::string& lang : languages) {
        CHECK(ok(lang + " texts"), "fix 18: the texts a page script writes, " + lang + ":" + wrong(lang + " texts"));
        CHECK(ok(lang + " dialogs") && ok("en untouched"),
              "fix 18: confirm, alert and prompt, " + lang + " (in English the browser's own):" + wrong(lang + " dialogs") + wrong("en"));
        CHECK(ok(lang + " units"), "fix 18: lines with a link or two texts, " + lang + ":" + wrong(lang + " units"));
        CHECK(ok(lang + " cleared"), "fix 18: the line after deleting browsing data, " + lang + ":" + wrong(lang + " cleared"));
    }
#endif
    return 0;
}

}  // namespace fix18

static int run_fix_18_tests() {
    horeyeus::UserConfig cfg;
    cfg.bridge_token = "tok";
    CHECK(horeyeus::build_forum_page_html(cfg, {"member", "t"}).find("who.append(' \xc2\xb7 by ');") != std::string::npos,
          "fix 18: a thread's category and \"by\" are two texts");
    return fix18::run_runtime();
}
