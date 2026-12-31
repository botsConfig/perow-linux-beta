// Tests of fix 07 of 2.9.0 (key names in translated languages). Included by tests/test_suite.cpp after the CHECK macro.
// The language files hold no "key:" entries yet, so the display is proved with the small tables below.
#include <set>

namespace fix07 {

namespace kb = horeyeus::keybinds;
using Names = std::map<std::string, std::string>;

static const std::map<std::string, Names>& tables() {
    static const std::map<std::string, Names> k = {
        {"en", {}},
        {"de", {{"key:Ctrl", "Strg"}, {"key:Shift", "Umschalt"}, {"key:Enter", "Eingabe"}, {"key:Delete", "Entf"},
                {"key:Insert", "Einfg"}, {"key:Home", "Pos1"}, {"key:End", "Ende"}, {"key:PgUp", "Bild auf"}, {"key:PgDn", "Bild ab"},
                {"key:Left", "Links"}, {"key:Right", "Rechts"}, {"key:Up", "Oben"}, {"key:Down", "Unten"}, {"key:Space", "Leertaste"},
                {"key:Backspace", "R\u00fccktaste"}, {"key:Print", "Druck"}, {"key:Menu", "Men\u00fc"},
                {"key:Right Shift", "Umschalt rechts"}, {"key:Left Shift", "Umschalt links"}, {"key:Right Ctrl", "Strg rechts"}}},
        {"fr", {{"key:Shift", "Maj"}, {"key:Enter", "Entr\u00e9e"}, {"key:Esc", "\u00c9chap"}, {"key:Delete", "Suppr"},
                {"key:Insert", "Inser"}, {"key:Home", "Origine"}, {"key:End", "Fin"}, {"key:PgUp", "Pg pr\u00e9c"}, {"key:Left", "Gauche"},
                {"key:Right", "Droite"}, {"key:Up", "Haut"}, {"key:Down", "Bas"}, {"key:Space", "Espace"}, {"key:Backspace", "Retour"},
                {"key:Print", "Impr"}, {"key:Right Shift", "Maj droite"}}},
        {"es", {{"key:Shift", "May\u00fas"}, {"key:Enter", "Intro"}, {"key:Delete", "Supr"}, {"key:Insert", "Insertar"},
                {"key:Home", "Inicio"}, {"key:End", "Fin"}, {"key:PgUp", "Re P\u00e1g"}, {"key:Left", "Izquierda"}, {"key:Right", "Derecha"},
                {"key:Up", "Arriba"}, {"key:Down", "Abajo"}, {"key:Space", "Espacio"}, {"key:Backspace", "Retroceso"},
                {"key:Print", "Imprimir"}, {"key:Pause", "Pausa"}, {"key:Right Shift", "May\u00fas derecha"}}},
        {"ru", {{"key:Enter", "\u0412\u0432\u043e\u0434"}, {"key:Space", "\u041f\u0440\u043e\u0431\u0435\u043b"},
                {"key:Left", "\u0412\u043b\u0435\u0432\u043e"}, {"key:Right Shift", "\u041f\u0440\u0430\u0432\u044b\u0439 Shift"}}},
        {"zh", {{"key:Enter", "\u56de\u8f66"}, {"key:Space", "\u7a7a\u683c"}, {"key:Delete", "\u5220\u9664"}, {"key:Left", "\u5de6"},
                {"key:Right Shift", "\u53f3 Shift"}}}};
    return k;
}

static const std::vector<std::string>& taps() {
    static const std::vector<std::string> k = {"shift_l", "shift_r", "control_l", "control_r", "alt_l", "alt_r",
                                               "super_l", "super_r", "meta_l", "meta_r", "iso_level3_shift"};
    return k;
}

static const std::vector<std::string>& plain_names() {
    static const std::vector<std::string> k = {
        "comma", "period", "slash", "backslash", "plus", "equal", "minus", "semicolon", "apostrophe", "bracketleft", "bracketright",
        "grave", "escape", "return", "page_up", "page_down", "tab", "space", "backspace", "delete", "insert", "home", "end", "left",
        "right", "up", "down", "print", "pause", "menu", "f5", "a", "t", "0"};
    return k;
}

static std::string with_modifiers(int bits, const std::string& key) {
    return std::string(bits & 1 ? "ctrl+" : "") + (bits & 2 ? "alt+" : "") + (bits & 4 ? "shift+" : "") + (bits & 8 ? "super+" : "") + key;
}

static std::set<std::string> default_combos() {
    std::set<std::string> out;
    for (const auto& a : kb::actions())
        for (const auto& c : a.defaults) out.insert(c);
    return out;
}

static std::vector<std::string> every_combo() {
    std::set<std::string> out = default_combos();
    for (const auto& key : plain_names())
        for (int bits = 0; bits < 16; ++bits) out.insert(with_modifiers(bits, key));
    out.insert(taps().begin(), taps().end());
    return {out.begin(), out.end()};
}

// What a user records: every default, every tap, and every key with one or three modifiers.
static std::vector<std::string> recorded_combos() {
    std::set<std::string> out = default_combos();
    for (const auto& key : plain_names()) {
        out.insert(with_modifiers(1, key));
        out.insert(with_modifiers(1 | 2 | 4, key));
    }
    out.insert(taps().begin(), taps().end());
    out.insert("t");  // refused: would get in the way of typing
    return {out.begin(), out.end()};
}

static bool presses(const kb::Keymap& km, const std::string& combo, const std::string& action) {
    if (kb::is_modifier_key(combo)) return km.action_for(combo) == action;
    const size_t plus = combo.rfind('+');
    const std::string key = plus == std::string::npos ? combo : combo.substr(plus + 1);
    return km.match(combo.find("ctrl+") != std::string::npos, combo.find("alt+") != std::string::npos,
                    combo.find("shift+") != std::string::npos, combo.find("super+") != std::string::npos, key) == action;
}

// Only [a-z0-9_+|=] in the entries of keybinds.ini.
static bool plain_file(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::string line;
    bool entries = false;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        entries = true;
        if (line.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_+|=") != std::string::npos) return false;
    }
    return entries;
}

static std::string json(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

// The page runtime (argv[2]) on a small DOM. argv[3]: {"tables":{lang:{..}},"combos":[..]}.
static const char* const kDriver = R"JS(
const fs = require("fs");
const runtime = fs.readFileSync(process.argv[2], "utf8"), input = JSON.parse(fs.readFileSync(process.argv[3], "utf8"));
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
  querySelectorAll(s) { if (s !== "[data-key],[data-keys]") throw new Error(s); return this.getElementsByTagName().filter(e => e.hasAttribute("data-key") || e.hasAttribute("data-keys")); }
  contains(n) { for (; n; n = n.parentNode) if (n === this) return true; return false; }
}
function start(lang, d) {
  const doc = { nodeType: 9, readyState: "complete", addEventListener() {}, getElementById: () => null, querySelector: () => null };
  doc.createElement = t => new Element(doc, t);
  doc.createTextNode = v => new Text(doc, v);
  doc.documentElement = doc.createElement("html");
  doc.head = doc.documentElement.appendChild(doc.createElement("head"));
  doc.body = doc.documentElement.appendChild(doc.createElement("body"));
  Object.defineProperty(doc, "title", { get: () => "", set: () => {} });
  const w = { document: doc, location: { search: "", href: "perow://shortcuts/" }, setTimeout() {}, localStorage: { getItem: () => "", setItem() {} } };
  w.MutationObserver = function (cb) { w.changed = t => cb([{ type: "childList", target: t }]); this.observe = () => {}; this.takeRecords = () => []; };
  w.__HOREYEUS_FORCE_LANG__ = lang;
  w.__HOREYEUS_NO_LANG_PICKER__ = 1;
  if (lang !== "en") w.__HOREYEUS_I18N__ = { lang, d };
  return { doc, w, run: () => new Function("window", "module", runtime)(w, undefined) };
}
function el(parent, tag, attrs, ...kids) {
  const e = parent.ownerDocument.createElement(tag);
  for (const k in attrs) e.setAttribute(k, attrs[k]);
  for (const c of kids) e.appendChild(typeof c === "string" ? e.ownerDocument.createTextNode(c) : c);
  return parent.appendChild(e);
}
// Every combo in every language, as a key cap inside an opted-out chip and as search words.
for (const lang in input.tables) {
  const p = start(lang, Object.assign({}, input.tables[lang]));
  const rows = input.combos.map(c => {
    const chip = el(p.doc.body, "span", { translate: "no", "data-keys": c, "data-find": "x", "data-text": c });
    return { c, chip, kbd: el(chip, "kbd", { "data-key": c }, c) };
  });
  p.run();
  for (const r of rows) console.log([lang, r.c, r.kbd.textContent, r.chip.getAttribute("data-text"), r.chip.getAttribute("data-find")].join("\t"));
}
// One German page.
const p = start("de", Object.assign({ "Delete": "L\u00f6schen", "Home": "Start", "Default: {1}": "Standard: {1}",
  "Remove {1} from {2}": "{1} von {2} entfernen" }, input.tables.de));
const body = p.doc.body;
const own = el(body, "p", {}, el(body, "kbd", {}, "Delete")), cap = el(body, "kbd", { "data-key": "Delete" }, "Delete");
const word = el(body, "span", {}, "Home"), whole = el(body, "kbd", { "data-key": "Ctrl+K" }, "Ctrl+K");
const other = el(body, "kbd", { "data-key": "Tab" }, "Tab"), wrong = el(body, "kbd", { "data-key": "Delete" }, "my Delete");
const mark = el(body, "span", { "data-key": "Delete" }, "Delete key");
const chip = el(body, "span", { translate: "no", "data-c": "ctrl+home", "data-text": "Ctrl+Home", "data-find": "ctrl home", "data-keys": "Ctrl+Home" });
const inChip = el(chip, "kbd", { "data-key": "Home" }, "Home");
const shut = el(chip, "button", { "data-keys": "Ctrl+Home", title: "Remove Ctrl+Home from Home page" }, "x");
const desc = el(body, "span", { "data-keys": "Ctrl+T|Ctrl+Tab" }, "Default: Ctrl+T, Ctrl+Tab");
const open = el(body, "button", { "data-keys": "Home", title: "Remove Home from Home page", "aria-label": "Remove Home from Home page" }, "x");
const td = el(body, "td", { "data-find": "ctrl shift t|f5", "data-keys": "Ctrl+Shift+T|F5" });
p.run();
const say = (name, got, want) => console.log("page\t" + (got === want ? "ok " + name : "no " + name + ": " + JSON.stringify(got)));
say("cap", cap.textContent, "Entf");
say("users-kbd", own.textContent, "Delete");
say("page-word", word.textContent, "Start");
say("whole", whole.textContent, "Strg+K");
say("no-entry", other.textContent, "Tab");
say("only-the-whole-name", wrong.textContent + "|" + mark.textContent, "my Delete|Delete key");
say("chip", [inChip.textContent, chip.getAttribute("data-text"), chip.getAttribute("data-find"), chip.getAttribute("data-c")].join("|"),
    "Pos1|Strg+Pos1|ctrl home|strg pos1|ctrl+home");
say("opted-out-sentence", shut.getAttribute("title"), "Remove Ctrl+Home from Home page");
say("default-row", desc.textContent, "Standard: Strg+T, Strg+Tab");
say("remove-button", open.getAttribute("title") + "|" + open.getAttribute("aria-label"), "Pos1 von Home page entfernen|Pos1 von Home page entfernen");
say("search-words", td.getAttribute("data-find"), "ctrl shift t|f5|strg umschalt t");
for (const e of [td, chip, desc, open, cap, p.doc.documentElement]) p.w.changed(e);
say("twice", [td.getAttribute("data-find"), chip.getAttribute("data-find"), desc.textContent, cap.textContent, open.getAttribute("title")].join("/"),
    "ctrl shift t|f5|strg umschalt t/ctrl home|strg pos1/Standard: Strg+T, Strg+Tab/Entf/Pos1 von Home page entfernen");
const late = el(body, "kbd", { "data-key": "Enter" }, "Enter");
p.w.changed(body);
say("later", late.textContent, "Eingabe");
)JS";

static int run_runtime() {
#if defined(__linux__)
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix 07: no node here, the page runtime is not run\n";
        return 0;
    }
    std::vector<std::string> combos;
    for (const auto& c : every_combo()) combos.push_back(kb::display(c));
    std::string input = "{\"tables\":{";
    for (const auto& [lang, names] : tables()) {
        input += std::string(input.back() == '{' ? "" : ",") + json(lang) + ":{";
        for (const auto& [key, value] : names) input += std::string(input.back() == '{' ? "" : ",") + json(key) + ":" + json(value);
        input += "}";
    }
    input += "},\"combos\":[";
    for (size_t i = 0; i < combos.size(); ++i) input += (i ? "," : "") + json(combos[i]);
    input += "]}";
    const fs::path driver = test_tmp_path("fix07-driver.js"), runtime = test_tmp_path("fix07-runtime.js"),
                   data = test_tmp_path("fix07-input.json"), out = test_tmp_path("fix07-out.txt");
    std::ofstream(driver, std::ios::binary) << kDriver;
    std::ofstream(runtime, std::ios::binary) << horeyeus::ui_i18n_data::join(horeyeus::ui_i18n_data::kRuntimeJs);
    std::ofstream(data, std::ios::binary) << input;
    const std::string run = "node '" + driver.string() + "' '" + runtime.string() + "' '" + data.string() + "' >'" + out.string() + "' 2>&1";
    const int status = std::system(run.c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said = "\n" + std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    CHECK(status == 0, "fix 07: the runtime script runs:" + said.substr(0, 2000));
    for (const auto& [lang, names] : tables()) {
        std::string wrong;
        for (const auto& shown : combos) {
            // The page says what the browser says, and finds both spellings.
            const std::string local = horeyeus::ui_i18n::keys_in(names, shown);
            std::string find = "x";
            if (local != shown) {
                std::string words;
                for (const auto& part : kb::shown_parts(shown)) {
                    const auto found = names.find("key:" + part);
                    std::string w = found == names.end() ? part : found->second;
                    for (auto& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    words += (words.empty() ? "" : " ") + w;
                }
                find += "|" + words;
            }
            const std::string head = "\n" + lang + "\t" + shown + "\t" + local + "\t" + local + "\t";
            const size_t at = said.find(head);
            std::string got = at == std::string::npos ? std::string() : said.substr(at + head.size(), said.find('\n', at + head.size()) - at - head.size());
            // JavaScript lower-cases letters such as E-acute too; only compare ASCII words then.
            bool ascii = true;
            for (const char c : find) ascii = ascii && static_cast<unsigned char>(c) < 128;
            if (at == std::string::npos || (ascii && got != find) || (!ascii && got.find('|') == std::string::npos))
                wrong += " [" + shown + " -> " + local + " / " + got + "]";
        }
        // English pages are served without any change.
        CHECK(wrong.empty(), "fix 07: key caps and search words in " + lang + ":" + wrong.substr(0, 600));
    }
    for (const char* name : {"cap", "users-kbd", "page-word", "whole", "no-entry", "only-the-whole-name", "chip", "opted-out-sentence",
                             "default-row", "remove-button", "search-words", "twice", "later"})
        CHECK(said.find(std::string("\npage\tok ") + name + "\n") != std::string::npos,
              std::string("fix 07: page runtime, ") + name + said.substr(said.find("\npage\t") == std::string::npos ? 0 : said.find("\npage\t"), 1500));
#endif
    return 0;
}

}  // namespace fix07

static int run_fix_07_tests() {
    namespace ui_i18n = horeyeus::ui_i18n;
    namespace kb = horeyeus::keybinds;
    namespace sg = horeyeus::shortcut_groups;

    // ---- canonical(display(c)) == c, for every key with every modifier, the taps and every default ----
    const auto combos = fix07::every_combo();
    std::string wrong;
    for (const auto& c : combos)
        if (kb::canonical(c) != c || kb::canonical(kb::display(c)) != c) wrong += " [" + c + " shown " + kb::display(c) + "]";
    CHECK(wrong.empty(), "fix 07: what is shown reads back as the stored form:" + wrong.substr(0, 600));
    CHECK(kb::canonical("super") == "super_l" && kb::canonical("Right Super") == "super_r" && kb::canonical("Super+").empty() &&
              kb::canonical("Ctrl+Super").empty() && kb::canonical("Ctrl+").empty(),
          "fix 07: the taps of the Super keys");

    // ---- a translated name is never taken for a key, in six languages ----
    CHECK(fix07::tables().size() == 6, "fix 07: six languages");
    for (const auto& [lang, names] : fix07::tables()) {
        std::string bad;
        for (const auto& c : combos) {
            const std::string shown = kb::display(c), local = ui_i18n::keys_in(names, shown);
            if (kb::canonical(local) != (local == shown ? c : "")) bad += " [" + c + " as " + local + " -> " + kb::canonical(local) + "]";
        }
        for (const auto& [key, value] : names) {
            const std::string english = key.substr(4);
            if (value != english && !kb::canonical(value).empty()) bad += " [" + value + " is taken as a key]";
        }
        CHECK(bad.empty() && (lang == "en") == names.empty(), "fix 07: canonical() refuses translated names, " + lang + ":" + bad.substr(0, 600));
    }
    // The same for whatever "key:" entries the language files hold.
    std::string held;
    for (const char* lang : {"de", "es", "fr", "ru", "zh"})
        for (const auto& name : kb::key_names()) {
            const std::string local = ui_i18n::plain_keys(lang, name);
            if (local != name && !kb::canonical(local).empty()) held += std::string(" [") + lang + " " + name + " = " + local + "]";
        }
    CHECK(held.empty() && ui_i18n::plain_keys("en", "Ctrl+Home") == "Ctrl+Home", "fix 07: the dictionaries' key names are refused too:" + held);

    // ---- record, show translated, save, load, press again ----
    const fs::path dir = test_tmp_path("fix07-keys");
    const std::string* before = ui_i18n::ui_language_source();
    for (const auto& [lang, names] : fix07::tables()) {
        // The test's own table stands in for the names of the language file in this round; those come back after it.
        auto& exact = const_cast<ui_i18n::detail::Table&>(ui_i18n::detail::table_of(lang == "en" ? "de" : lang)).exact;
        std::vector<std::string> added;
        std::map<std::string, std::string> replaced;
        for (auto it = exact.begin(); it != exact.end();) {
            const std::string key(it->first);
            if (key.rfind("key:", 0) != 0 || names.count(key)) { ++it; continue; }
            replaced[key] = it->second;
            it = exact.erase(it);
        }
        for (const auto& [key, value] : names) {
            const auto found = exact.find(key);
            if (found == exact.end()) added.push_back(key);
            else replaced[key] = found->second;
            exact[key] = value;
        }
        ui_i18n::ui_language_source() = &lang;
        std::string bad;
        for (const auto& c : fix07::recorded_combos()) {
            std::error_code ec;
            fs::remove_all(dir, ec);
            kb::Keymap km;
            const std::string shown = ui_i18n::keys_in(names, kb::display(c));
            const std::string note = horeyeus::port::save_recorded_shortcut("new_tab", c, km, dir.string());
            if (ui_i18n::say_keys(kb::display(c)) != shown) bad += " [not shown as " + shown + "]";
            if (!kb::is_safe(c)) {
                if (note.rfind("Not saved: " + shown + " would", 0) != 0) bad += " [" + note + "]";
                continue;
            }
            kb::Keymap loaded;
            const bool saved = km.save(dir.string());
            loaded.load(dir.string());
            const auto list = loaded.combos("new_tab");
            if (note.rfind("Shortcut saved: " + shown + " -> " + ui_i18n::say("New tab"), 0) != 0 || !saved || !fix07::plain_file(kb::Keymap::path(dir.string())) ||
                std::find(list.begin(), list.end(), c) == list.end() || !fix07::presses(loaded, c, "new_tab"))
                bad += " [" + c + ": " + note + "]";
        }
        ui_i18n::ui_language_source() = before;
        for (const auto& key : added) exact.erase(key);
        for (const auto& [key, value] : replaced) exact[key] = value;
        CHECK(bad.empty(), "fix 07: record, show, save, load and press in " + lang + ":" + bad.substr(0, 600));
    }

    // ---- the key names ----
    const auto& de = fix07::tables().at("de");
    CHECK(ui_i18n::keys_in(de, "Ctrl+Shift+PgDn") == "Strg+Umschalt+Bild ab" && ui_i18n::keys_in(de, "Right Shift") == "Umschalt rechts" &&
              ui_i18n::keys_in(de, "Ctrl++") == "Strg++" && ui_i18n::keys_in(de, "Ctrl+Tab") == "Strg+Tab" &&
              ui_i18n::keys_in({{"Home", "Start"}}, "Alt+Home") == "Alt+Home",
          "fix 07: a shortcut is translated name by name, and a page's word is no key name");
    std::string missing;
    for (const auto& c : combos)
        for (const auto& part : kb::shown_parts(kb::display(c)))
            if (kb::has_key_name(part) != (part.size() > 1 && part[0] != 'F' && part.compare(0, 4, "Meta") != 0 && part.compare(0, 3, "Iso") != 0))
                missing += " " + part;
    CHECK(missing.empty(), "fix 07: every named key of the display is in the table:" + missing.substr(0, 300));

    // ---- native labels ----
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / "browser_ui.cpp", std::ios::binary);
    const std::string browser((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t labels = 0;
    for (size_t at = browser.find("ui_i18n::say_keys(keybinds::display(list.front()))"); at != std::string::npos;
         at = browser.find("ui_i18n::say_keys(keybinds::display(list.front()))", at + 1))
        ++labels;
    CHECK(labels == 2, "fix 07: the menu and the command list show the names of the language");

    // ---- what the pages carry for the runtime ----
    CHECK(horeyeus::shortcut_kbd("Ctrl+Shift+Delete", false) ==
              "<kbd data-key=\"Ctrl\">Ctrl</kbd>+<kbd data-key=\"Shift\">Shift</kbd>+<kbd data-key=\"Delete\">Delete</kbd>" &&
              horeyeus::shortcut_kbd("Ctrl+T", true).find("data-key") == std::string::npos && horeyeus::keys_attr({"Ctrl+T"}, true).empty() &&
              horeyeus::keys_attr({"F5"}, false).empty() && horeyeus::keys_attr({"Ctrl+T", "F5"}, false) == " data-keys=\"Ctrl+T\"",
          "fix 07: key caps say which key they show; Mac symbols are left as they are");
#if !defined(__APPLE__)
    kb::Keymap km;
    km.overrides["mute"] = {"ctrl+shift+delete"};
    const std::string row = sg::row_html(*kb::find_action("mute"), km);
    CHECK(row.find("data-c=\"ctrl+shift+delete\" data-text=\"Ctrl+Shift+Delete\" data-find=\"ctrl shift delete\" "
                   "data-keys=\"Ctrl+Shift+Delete\">") != std::string::npos &&
              row.find("data-kb=\"del\" data-keys=\"Ctrl+Shift+Delete\"") != std::string::npos &&
              row.find("<span class=\"row-desc\" data-keys=\"Ctrl+M\">Default: Ctrl+M</span>") != std::string::npos,
          "fix 07: the settings card carries the combos, data-c stays stored form:" + row.substr(0, 700));
    horeyeus::UserConfig cfg;
    const std::string page = horeyeus::shortcuts_help_html(R"([{"action":"New tab","keys":["Ctrl+T","F5"]}])", &cfg);
    CHECK(page.find("<td data-find=\"ctrl t|f5\" data-keys=\"Ctrl+T\">") != std::string::npos,
          "fix 07: the shortcuts page carries the combos for its search");
#endif
    return fix07::run_runtime();
}
