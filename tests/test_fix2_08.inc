// Tests of fix fix2_08: the storage page, "Where is it?", "What is new" and tags in Quick find. Included by
// tests/test_suite.cpp after the CHECK macro. Every path lives under test_tmp_path().
#include "../src/about_page.hpp"
#include "../src/help_page.hpp"
#include "../src/storage_page.hpp"
#include "../src/whats_new.hpp"

namespace fix2_08 {

static void put(const fs::path& file, const std::string& content) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    std::ofstream(file, std::ios::binary | std::ios::trunc) << content;
}

static std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static bool has(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

static std::string row(const std::string& page, const std::string& id) {
    const size_t at = page.find("<div class=\"row\" data-kind=\"" + id + "\">");
    if (at == std::string::npos) return "";
    const size_t end = page.find("<div class=\"row\" data-kind=", at + 10), section = page.find("</section>", at);
    return page.substr(at, std::min(end, section) - at);
}

// ==================== "STORED ON THIS COMPUTER" ====================
static int storage() {
    namespace sp = horeyeus::storage_page;
    const fs::path dir = test_tmp_path("fix2-08-storage");
    put(dir / "feeds" / "list.tsv",
        "https://a.example/feed\t0\tA\t\n# a comment\nhttps://b.example/rss\t5\tB\t\ndamaged line\nfile:///x\t0\tC\t\n");
    put(dir / "feeds" / "0123456789abcdef.tsv", "id\t0\t0\t0\thttps://a.example/1\tOne\tText\n");
    put(dir / "userscripts" / "s1.js", "// one");
    put(dir / "userscripts" / "sab12.js", "// two");
    put(dir / "userscripts" / "state.tsv", "s1\t0\n");
    put(dir / "userscripts.changed", "1\n");
    put(dir / "app-icons" / "a.png", "png");
    put(dir / "app-windows" / "abc" / "window-state.ini", "w=1\n");
    put(dir / "downloads.tsv", "1-1\tpaused\t0\t5\tName\thttps://a.example/f\t/x\n");
    put(dir / "downloads-paused.tsv", "1\t2\tpaused\t1\t5\tv\thttps://a.example/f\t/x\t/x.perow-part\n");
    put(dir / "downloads-paused.tsv.tmp", "half");
    put(dir / "downloads-paused.cleared", "1\n");

    const sp::Measured m = sp::measure(dir.string());
    CHECK(m.of("other").files == 0, "fix2-08: nothing the user did is under Everything else: " + std::to_string(m.of("other").files));
    CHECK(m.of("feeds").files == 2 && m.of("feeds").entries == 2, "fix2-08: two feeds, comment and damaged lines do not count");
    CHECK(m.of("user-scripts").files == 4 && m.of("user-scripts").entries == 2, "fix2-08: two user scripts, not state.tsv");
    CHECK(m.of("apps").files == 2, "fix2-08: icons and window sizes of website apps");
    CHECK(m.of("downloads").files == 4 && m.of("downloads").entries == 1, "fix2-08: paused downloads belong to the list of downloads");

    horeyeus::UserConfig cfg;
    const std::string page = sp::page_html(cfg, m, "");
    CHECK(has(row(page, "feeds"), ">2 feeds, ") && has(row(page, "feeds"), "href=\"perow://feeds/\">Open feeds</a>"), "fix2-08: the feeds row");
    CHECK(has(row(page, "user-scripts"), ">2 scripts, ") && has(row(page, "user-scripts"), "href=\"perow://scripts/\">Open user scripts</a>"),
          "fix2-08: the user scripts row");
    CHECK(has(row(page, "apps"), "href=\"perow://apps/\">Open apps</a>") && !has(row(page, "apps"), "file"), "fix2-08: the apps row");
    const size_t set_up = page.find("id=\"set-up\""), collected = page.find("id=\"collected\""), feeds = page.find("data-kind=\"feeds\"");
    CHECK(feeds > collected && feeds < set_up && page.find("data-kind=\"user-scripts\"") > set_up && page.find("data-kind=\"apps\"") > set_up,
          "fix2-08: the groups of the new rows");
    CHECK(!has(page, "a.example"), "fix2-08: no address on the page");
    return 0;
}

// ==================== "WHERE IS IT?" ====================
static const horeyeus::help_page::Entry* help_row(const std::string& ours) {
    for (const auto& e : horeyeus::help_page::entries())
        if (ours == e.ours) return &e;
    return nullptr;
}

// The row's markup with these keys, "" when there is no such row.
static std::string help_html(const std::string& ours, const horeyeus::keybinds::Keymap& keys = {}) {
    const auto* e = help_row(ours);
    return e ? horeyeus::help_page::row_html(*e, keys) : std::string();
}

static bool help_found(const std::string& query, const std::string& ours) {
    const auto* e = help_row(ours);
    if (!e) return false;
    std::istringstream words(query);
    for (std::string w; words >> w;)
        if (!has(horeyeus::help_page::find_text(*e), w)) return false;
    return true;
}

static int help() {
#if defined(__linux__)
    namespace hp = horeyeus::help_page;
    const horeyeus::UserConfig cfg;
    const std::string page = hp::page_html(cfg, {});
    CHECK(!has(page, "There are no profiles"), "fix2-08: the help page no longer says there are no profiles");
    const auto* profiles = help_row("Profiles");
    CHECK(profiles && std::string(profiles->group) == hp::kTabs && std::string(profiles->href) == "perow://profiles/" &&
              std::string(profiles->text) == "Each profile has its own bookmarks, history, passwords and sign-ins.",
          "fix2-08: the profiles row");
    CHECK(help_found("guest window", "Isolated tabs") && help_found("containers", "Isolated tabs") && !help_found("containers", "Profiles"),
          "fix2-08: guest window and containers lead to isolated tabs");
    const std::pair<const char*, const char*> asked[] = {
        {"autocomplete", "Remove from suggestions"}, {"@history", "Search one place only"}, {"@bookmarks", "Search one place only"},
        {"@tabs", "Search one place only"}, {"rss", "Feeds"}, {"follow website", "Feeds"}, {"greasemonkey", "User scripts"},
        {"bookmarklets", "User scripts"}, {"create shortcut", "Website apps"}, {"install app", "Website apps"},
        {"pause download", "Pause a download"}, {"bookmark tags", "Tags"}, {"delete history", "Select pages in History"},
        {"reload every", "Reload by itself"}, {"bottom", "Go to the top or end of the page"}};
    for (const auto& [query, ours] : asked) CHECK(help_found(query, ours), std::string("fix2-08: help finds ") + query);
    CHECK(has(help_html("Remove from suggestions"), "Shift+Delete"), "fix2-08: the fixed key is in the words");
    CHECK(has(help_html("Reload by itself"), "Right-click a tab, Reload by itself"), "fix2-08: the tab menu");
    horeyeus::keybinds::Keymap keys;
    keys.overrides["scroll_top"] = {"ctrl+alt+u"};
    CHECK(has(help_html("Go to the top or end of the page", keys), horeyeus::shortcut_kbd(horeyeus::keybinds::display("ctrl+alt+u"))),
          "fix2-08: the user's key for the top of the page");

    // The fixed key on both shortcut pages.
    const std::string note = "removes the marked suggestion from the history";
    std::string rows = "[";
    for (const auto& a : horeyeus::keybinds::actions()) rows += std::string(rows.size() > 1 ? "," : "") + "{\"action\":\"" + a.label + "\",\"keys\":[]}";
    const std::string shown = horeyeus::shortcuts_help_html(rows + "]", &cfg);
    const std::string card = horeyeus::shortcut_groups::rows_html({});
    for (const std::string& p : {shown, card}) {
        const size_t at = p.find(note), moving = p.find(">Moving around<"), next = p.find(">On the page<");
        CHECK(at != std::string::npos && moving < at && at < next, "fix2-08: Shift+Delete stands under Moving around");
    }
#endif
    return 0;
}

// ==================== "WHAT IS NEW" ====================
// The page runtime (argv[2]) with the dictionary argv[3] (key, tab, translation per line) on the pages argv[4..]. Prints
// the texts of the elements of the two "What is new" cards.
static const char* const kDriver = R"JS(
const fs = require("fs");
const runtime = fs.readFileSync(process.argv[2], "utf8"), dict = {};
for (const l of fs.readFileSync(process.argv[3], "utf8").split("\n")) { const c = l.split("\t"); if (c.length === 2) dict[c[0]] = c[1]; }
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
  querySelectorAll() { return this.getElementsByTagName().filter(e => e.hasAttribute("data-key") || e.hasAttribute("data-keys")); }
}
const plain = s => s.replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, "\"").replace(/&#39;/g, "'").replace(/&middot;/g, "\u00b7").replace(/&amp;/g, "&");
function parse(html) {
  const doc = { nodeType: 9, readyState: "complete", addEventListener() {}, getElementById: () => null, querySelector: () => null };
  doc.createElement = t => new Element(doc, t);
  doc.createTextNode = v => new Text(doc, v);
  doc.documentElement = doc.createElement("html");
  let at = doc.documentElement;
  const tag = /<!--[\s\S]*?-->|<![^>]*>|<(script|style)\b[^>]*>[\s\S]*?<\/\1>|<\/([a-zA-Z0-9]+)\s*>|<([a-zA-Z0-9]+)((?:\s+[^\s=\/>]+(?:=(?:"[^"]*"|'[^']*'|[^\s>]+))?)*)\s*(\/?)>|([^<]+|<)/g;
  for (let m; (m = tag.exec(html));) {
    if (m[2]) { let e = at; while (e && e.tagName !== m[2].toUpperCase()) e = e.parentNode; if (e && e.parentNode) at = e.parentNode; }
    else if (m[3] && m[3].toLowerCase() !== "html") {
      const e = at.appendChild(doc.createElement(m[3]));
      for (const a of m[4].matchAll(/([^\s=\/>]+)(?:=(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g)) e.a[a[1]] = plain(a[2] || a[3] || a[4] || "");
      if (!m[5] && !/^(meta|input|br|img|link|hr)$/i.test(m[3])) at = e;
    } else if (m[6]) at.appendChild(doc.createTextNode(plain(m[6])));
  }
  doc.body = doc.documentElement.getElementsByTagName().find(e => e.tagName === "BODY");
  doc.head = doc.documentElement.getElementsByTagName().find(e => e.tagName === "HEAD");
  Object.defineProperty(doc, "title", { get: () => "", set: () => {} });
  return doc;
}
for (const file of process.argv.slice(4)) {
  const doc = parse(fs.readFileSync(file, "utf8"));
  const w = { document: doc, location: { search: "", href: "perow://about/" }, setTimeout() {}, localStorage: { getItem: () => "", setItem() {} } };
  w.__HOREYEUS_FORCE_LANG__ = "de";
  w.__HOREYEUS_NO_LANG_PICKER__ = 1;
  w.__HOREYEUS_I18N__ = { lang: "de", d: dict };
  new Function("window", "module", runtime)(w, undefined);
  for (const card of doc.documentElement.getElementsByTagName().filter(e => e.a.id === "whats-new" || e.a.id === "home-news"))
    for (const e of card.getElementsByTagName().filter(e => e.a.class === "row-title" || e.a.class === "row-desc"))
      console.log(card.a.id + "\t" + e.textContent);
}
)JS";

// The key the page runtime looks a text node up by.
static std::string page_key(const std::string& text) {
    std::string out;
    for (const char c : text) out += c == '&' ? "&amp;" : c == '<' ? "&lt;" : std::string(1, c);
    return out;
}

static int looked_up() {
#if defined(__linux__)
    namespace wn = horeyeus::whats_new;
    horeyeus::UserConfig cfg;
    cfg.release_seen.clear();
    std::vector<wn::Note> notes;
    for (const auto& g : wn::parse_notes(horeyeus::kReleaseNotes))
        for (const auto& n : g.entries) notes.push_back(n);
    if (notes.empty() || std::string(horeyeus::kBetaRelease).empty()) return 0;
    for (const auto& n : notes)
        CHECK(n.sentence.empty() || n.sentence[0] < 'a' || n.sentence[0] > 'z', "fix2-08: a sentence of the notes begins with a capital: " + n.sentence);

    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix2 08: no node here, the page runtime is not run\n";
        return 0;
    }
    std::string dict;
    for (size_t i = 0; i < notes.size(); ++i) {
        dict += page_key(notes[i].title) + "\tTITLE" + std::to_string(i) + "\n";
        if (!notes[i].sentence.empty()) dict += page_key(notes[i].sentence) + "\tSENTENCE" + std::to_string(i) + "\n";
    }
    horeyeus::BookmarkManager bm;
    const fs::path driver = test_tmp_path("fix2-08-driver.js"), runtime = test_tmp_path("fix2-08-runtime.js"),
                   words = test_tmp_path("fix2-08-words.tsv"), about = test_tmp_path("fix2-08-about.html"),
                   home = test_tmp_path("fix2-08-home.html"), out = test_tmp_path("fix2-08-out.txt");
    put(driver, kDriver);
    put(runtime, horeyeus::ui_i18n_data::join(horeyeus::ui_i18n_data::kRuntimeJs));
    put(words, dict);
    put(about, horeyeus::about_page_html(horeyeus::collect(cfg, 2, "WebKitGTK", "GTK", "Wayland"), cfg));
    put(home, horeyeus::build_home_page_html(bm, cfg));
    const std::string run = "node '" + driver.string() + "' '" + runtime.string() + "' '" + words.string() + "' '" + about.string() + "' '" +
                            home.string() + "' >'" + out.string() + "' 2>&1";
    const int status = std::system(run.c_str());
    const std::string said = "\n" + slurp(out);
    CHECK(status == 0, "fix2-08: the runtime script runs:" + said.substr(0, 2000));
    for (size_t i = 0; i < notes.size(); ++i) {
        CHECK(has(said, "\nwhats-new\tTITLE" + std::to_string(i) + "\n"), "fix2-08: a title is looked up on the About page: " + notes[i].title);
        if (!notes[i].sentence.empty())
            CHECK(has(said, "\nwhats-new\tSENTENCE" + std::to_string(i) + "\n"), "fix2-08: a sentence is looked up: " + notes[i].sentence);
    }
    CHECK(has(said, "\nhome-news\tTITLE0\n"), "fix2-08: a title is looked up on the start page card");
#endif
    return 0;
}

static int whats_new_notes() {
    namespace wn = horeyeus::whats_new;
    const auto g = wn::parse_notes(
        "New\n- A: small start.\n- B: \"save\" is offered.\n- C: `about:config` opens.\n- D: uses `code` later.\n- e only a title\n- F: 3 things.\n");
    CHECK(g.size() == 1 && g[0].entries.size() == 6, "fix2-08: the notes are read");
    const auto& e = g[0].entries;
    CHECK(e[0].sentence == "Small start." && e[3].sentence == "Uses code later.", "fix2-08: the sentence begins with a capital");
    CHECK(e[1].sentence == "\"save\" is offered." && e[2].sentence == "about:config opens.",
          "fix2-08: a quote and a command in backquotes stay as written");
    CHECK(e[4].title == "e only a title" && e[5].sentence == "3 things.", "fix2-08: nothing else changes");
    return 0;
}

// ==================== TAGS IN QUICK FIND ====================
static int quick_find() {
    const std::string ui = slurp(fs::path(__FILE__).parent_path().parent_path() / "src" / "browser_ui.cpp");
    if (ui.empty()) return 0;  // a packaged test run has no sources
    const size_t from = ui.find("if (want_marks && !all) {"), to = ui.find("if (want_pages && !all) {", from);
    CHECK(from != std::string::npos && to != std::string::npos, "fix2-08: the Quick find list without a word is found");
    const std::string block = ui.substr(from, to - from);
    CHECK(has(block, "r.label = bookmark_tags::suggest_title(shown);") && has(block, "shown.title = palette_pretty_url(shown.url);"),
          "fix2-08: the list without a word names the tags, and the address when there is no title");
    return 0;
}

}  // namespace fix2_08

static int run_fix2_08_tests() {
    if (fix2_08::storage() != 0) return 1;
    if (fix2_08::help() != 0) return 1;
    if (fix2_08::whats_new_notes() != 0) return 1;
    if (fix2_08::looked_up() != 0) return 1;
    if (fix2_08::quick_find() != 0) return 1;
    return 0;
}
