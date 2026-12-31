// Tests of fix 02 of 2.9.0. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/about_page.hpp"
#include "../src/community_pages.hpp"
#include "../src/extensions_section.hpp"
#include "../src/help_page.hpp"
#include "../src/highlights_page.hpp"
#include "../src/https_only.hpp"
#include "../src/storage_page.hpp"
#include "../src/tabs_page.hpp"
#include "../src/tools_pages.hpp"
#include "test_fix_02_texts.inc"

#include <cstdlib>

// Names a user, a file or a website could carry: texts of the dictionary, and texts that fit a pattern of a page.
static const std::array<std::string, 7> kFix02Hostile = {"Settings", "Delete", "At least 7 blocked", "Blocking for x",
                                                         "Downloads", "History", "Day 3"};
// Their stand-ins, which no dictionary knows. Same first letter, so the letter tiles are the same.
static const std::array<std::string, 7> kFix02Plain = {"Sqqvaa", "Dqqvbb", "Aqqvcc", "Bqqvdd", "Dqqvee", "Hqqvff", "Dqqvgg"};
using Fix02Names = std::array<std::string, 7>;

struct Fix02Page {
    std::string name, html;
    std::vector<std::string> listed;  // texts of the list that have to be found on this page
};

// The start page shows one of its tips in turn: the two runs would differ in it.
static std::string fix_02_without_tip(std::string html) {
    if (const size_t at = html.find("<p class=\"hint home-tip\""); at != std::string::npos) html.erase(at, html.find("</p>", at) + 4 - at);
    return html;
}

// Every built-in page that shows names from outside. `u` holds the names, `now` is the same for both runs.
static std::vector<Fix02Page> fix_02_pages(const Fix02Names& u, int64_t now) {
    using namespace horeyeus;
    std::vector<Fix02Page> out;
    UserConfig cfg;
    cfg.bridge_token = "tok";
    AccountSession me;
    me.username = u[0];
    me.token = "t";
    me.karma = 3;

    const std::vector<BookmarkPageRow> rows = {{"https://bm.example/a", u[0], "", "2026-12-01", u[3]},
                                               {"https://bm.example/b", u[1], u[4], "2026-12-01", ""},
                                               {"https://bm.example/c", u[5], u[4], "2026-12-01", u[6]}};
    const std::vector<std::vector<std::string>> dups = {{"https://bm.example/a", "https://bm.example/b"}};
    out.push_back({"bookmarks", build_bookmarks_page_html(rows, cfg, nullptr, &dups),
                   {"These {1} bookmarks open the same page", "Folder menu: {1}", "Edit bookmark: {1}"}});

    BookmarkManager bm;
    bm.init(test_tmp_path("fix02-bookmarks-" + u[0]).string());  // without a folder it writes into the current one
    for (size_t i = 0; i < u.size(); ++i) bm.add_or_update_page("https://s" + std::to_string(i) + ".example/", u[i]);
    PrivacyManager pm;
    EngagementStats eng;
    eng.current_streak = 2;
    eng.best_streak = 5;
    eng.days_used = 9;
    eng.pages_total = 120;
    UserConfig home = cfg;
    home.home_pins = "https://pin.example/\t" + u[3];
    home.engagement_badges_enabled = true;
    home.beta.prompted = true;
    ExtensionsManager exts;
    out.push_back({"home", fix_02_without_tip(build_home_page_html(bm, home, &pm, me, &exts.all(), &eng)), {"{1} of {2} badges earned", "Edit site: {1}"}});
    home.beta.set(beta::kHome, "board");
    out.push_back({"home-board", fix_02_without_tip(build_home_page_html(bm, home, &pm, me, &exts.all(), &eng)), {}});

    std::vector<HistoryEntry> history = {{"https://old.example/", 1000000, u[0]}};
    for (size_t i = 0; i < u.size(); ++i) history.push_back({"https://one.example/" + std::to_string(i), now - 3600, u[i]});
    history.push_back({"https://one.example/0", now - 3600, u[0]});
    out.push_back({"history", build_history_page_dated_html(history, cfg, now, 0), {"{1} pages", "{1} visits", "{1} Jan {2}"}});

    std::vector<DownloadItemInfo> downloads;
    for (size_t i = 0; i < u.size(); ++i) {
        DownloadItemInfo d;
        d.id = i + 1;
        d.filename = u[i];
        d.url = "https://files.example/f";
        d.dest_path = "Downloads/" + d.filename;
        d.status = i % 4 == 0 ? "downloading" : i % 4 == 1 ? "completed" : i % 4 == 2 ? "failed: " + u[2] : std::string("canceled");
        d.progress = 0.4;
        d.bytes = 12345;
        downloads.push_back(d);
    }
    out.push_back({"downloads", build_downloads_page_html(downloads, cfg, "/srv/files"),
                   {"This list clears when PEROW closes. Paused downloads stay. Your files stay in {1}.", "Failed: {1}", "More for {1}"}});

    ReadingList reading;
    reading.init(test_tmp_path("fix02-reading-" + u[0]).string());
    for (size_t i = 0; i < u.size(); ++i) reading.add("https://read.example/" + std::to_string(i), u[i], now - 86400 * 3);
    out.push_back({"reading", build_reading_page_html(reading, cfg, now), {"added {1} days ago", "{1} pages to read", "Done: {1}"}});

    const std::vector<highlights::Mark> marks = {
        {"1", "https://hl.example/p", u[0], u[1], "", "", u[2], "yellow", now - 100, false},
        {"2", "https://hl.example/p", u[0], u[3], "", "", u[5], "blue", now - 86400 * 3, true}};
    out.push_back({"highlights", highlights::page_html(cfg, marks, "", true),
                   {"{1} highlights", "{1} d ago", "Not found on the page any more", "Show on the page: {1}"}});

    std::string closed = "[";
    for (size_t i = 0; i < u.size(); ++i)
        closed += std::string(i ? "," : "") + "{\"index\":0,\"url\":\"https://closed.example/\",\"title\":\"" + u[i] +
                  "\",\"closed_at\":" + std::to_string(now - 600) + "}";
    out.push_back({"closed", recently_closed_html(closed + "]", now, &cfg), {"· {1} min ago", "Closed tabs ({1})"}});

    std::vector<tabs_page::TabRow> tabs;
    for (size_t i = 0; i < u.size(); ++i) {
        tabs_page::TabRow row;
        row.id = i + 1;
        row.title = u[i];
        row.url = "https://same.example/";
        tabs.push_back(row);
    }
    out.push_back({"tabs", tabs_page::tabs_page_html(tabs, &cfg), {"Close duplicates ({1})", "Go to tab: {1}", "Select all tabs of {1}"}});

    const std::string dir = test_tmp_path("fix02-sessions-" + u[0]).string();
    fs::create_directories(dir);
    save_named_session(dir, u[4], {{"https://s.example/", u[0], true}, {"https://t.example/", u[2], false}, {"https://v.example/", u[3], false}});
    out.push_back({"sessions", sessions_html({u[4]}, &cfg, dir), {"{1} tabs, saved just now", "Open session {1}", "Remove from this session: {1}"}});

    std::string cookies = "[";
    for (size_t i = 0; i < u.size(); ++i) cookies += std::string(i ? "," : "") + "{\"domain\":\"c.example\",\"name\":\"" + u[i] + "\"}";
    out.push_back({"cookies", cookies_html(cookies + "]", &cfg, now), {"{1} cookies", "Delete the cookie {1} of {2}"}});

    passkeys::PasskeyEntry key;
    key.cred_id = "abc";
    key.rp_id = "rp.example";
    key.user_name = u[0];
    key.created_at = now;
    key.sign_count = 2;
    out.push_back({"passkeys", build_passkeys_page_html({key}, cfg), {"Created {1} · used {2} time(s)", "Saved passkeys ({1})"}});

    const VaultEntry first{"id1", "v.example", u[0], "p"}, second{"id2", "w.example", u[1], "p"};
    out.push_back({"passwords", build_passwords_page_html(true, true, {first, second}, cfg), {"Saved passwords ({1})"}});
    out.push_back({"passwords-locked", build_passwords_page_html(true, false, {}, cfg), {"Vault locked"}});
    out.push_back({"passwords-new", build_passwords_page_html(false, false, {}, cfg), {"Create your vault"}});

    std::vector<data_import::SourceProfile> profiles(1);
    profiles[0].browser = "Firefox";
    profiles[0].profile_label = u[0];
    profiles[0].has_bookmarks = true;
    out.push_back({"import", build_import_page_html(profiles, cfg, true, false), {"· Found profile: {1}"}});

    UserConfig changed = cfg;
    changed.has_custom_theme = true;
    changed.custom_theme_label = u[0];
    changed.aid_contrast = true;
    changed.aid_skip_sites = "aid.example";
    changed.cookie_keep_sites = "keep.example,other.example";
    changed.https_only = true;
    changed.https_only_sites = "plain.example";
    out.push_back({"settings", build_settings_page_html(changed, exts, "privacy", &pm, me, true),
                   {"{1} things you can change.", "{1} protections on.", "Back to default: {t1}", "Show {t1} in Settings",
                    "{t1}. 1 website. Change it there.", "Remove {1} from the list", "Signed in as @{1}"}});

    HoreyeusExtension ext;
    ext.id = "e1";
    ext.name = u[0];
    ext.description = u[1];
    ext.author = u[2];
    ext.excluded_hosts = {"off.example"};
    out.push_back({"extension", "<html><head><title>Extensions // PEROW</title></head><body>" + extensions_section::row_html(ext) + "</body></html>",
                   {"More for {1}", "Version {1} by {2}"}});

    out.push_back({"error", build_load_error_page_html(cfg, "https://gone.example/", "Unknown host", u[1], "DuckDuckGo", "https://duckduckgo.com/?q=x"),
                   {"This site could not be found", "Search for {1} with {2}"}});
    out.push_back({"error-guess", build_load_error_page_html(cfg, "perow://histroy/", "not known: there is no such PEROW page"),
                   {"Did you mean <1>{t1}</1>?"}});
    out.push_back({"fallback", build_http_fallback_page_html(cfg, "https://f.example/", "http://f.example/"), {"This site doesn't offer a secure connection"}});
    out.push_back({"https-only", https_only::page_html(cfg, "http://h.example/"), {"This site has no secure version"}});

    PageInfoData info;
    info.url = "https://i.example/a";
    info.host = "i.example";
    info.certificate.subject = u[0];
    info.certificate.issuer = u[5];
    info.certificate.valid_until = now + 86400 * 100;
    info.kind = page_facts::kind_of(info.url, false, info.certificate);
    info.tracker_count = 7;
    out.push_back({"page-info", page_info_html(info, &cfg),
                   {"Camera for {1}", "{1} tracker addresses seen in this window since it was opened, on all pages together"}});
    out.push_back({"page-info-none", page_info_html(PageInfoData{}, &cfg), {"There is no page to describe yet."}});

    std::string lines;
    for (const std::string& name : u) lines += name + "\n";
    out.push_back({"source", source_view_html("https://src.example/", lines, &cfg), {"{1} lines"}});
    out.push_back({"account", build_account_page_html(me, cfg), {"Karma: {1}"}});
    out.push_back({"privacy-report",
                   privacy_report_html("{\"blocked_total\":7,\"top_blocked\":[[\"t.example\",7]],\"cookie_sites\":2,\"cookies_total\":5,\"kept_total\":2,"
                                       "\"top_kept\":[[\"k.example\",2]]}",
                                       &cfg),
                   {"At least <1>{1}</1> <2>blocked</2>", "{1} cookies from {2} sites"}});
    out.push_back({"pages", pages_html(cfg), {"{1} pages"}});

    storage_page::Amount amount;
    amount.entries = 3;
    amount.bytes = 4096;
    out.push_back({"storage", "<html><head><title>x</title></head><body>" +
                                  storage_page::detail::row_html(storage_page::kinds()[0], amount) + "</body></html>",
                   {"{1} pages, {2}", "History"}});
    return out;
}

// The other states of the pages: nothing on them comes from outside, they hold more of the listed texts.
static std::vector<std::string> fix_02_states(int64_t now) {
    using namespace horeyeus;
    UserConfig cfg;
    cfg.bridge_token = "tok";
    AccountSession none;
    const std::vector<std::string> found = {"Firefox", "Brave"};
    BookmarkManager bm;
    PrivacyManager pm;
    ExtensionsManager exts;
    ReadingList reading;
    std::vector<std::string> out = {
        build_downloads_page_html({}, cfg),
        build_history_page_dated_html({}, cfg, now, 0),
        build_reading_page_html(reading, cfg, now),
        build_account_page_html(none, cfg),
        build_passkeys_page_html({}, cfg),
        build_passwords_page_html(true, true, {}, cfg, "Could not read the vault file."),
        build_import_page_html({}, cfg, true, false),
        build_import_page_html({}, cfg, false, false),
        build_ai_page_html(cfg),
        build_ai_page_html(cfg, true),
        build_onboarding_page_html(cfg, &found),
        build_reskins_page_html(cfg, false, nullptr),
        build_tor_blocked_page_html(cfg),
        build_market_page_html(cfg),
        build_forum_page_html(cfg, none),
        build_forum_page_html(cfg, {"member", "t"}),
        build_bookmarks_page_html(bm, cfg),
        build_home_page_html(bm, cfg, &pm, none, &exts.all(), nullptr, nullptr, &found),
        build_notes_page_html(cfg),
        build_unavailable_page_html(cfg, "Passkeys", "PEROW has no passkeys on this system yet."),
        help_page::page_html(cfg),
        highlights::page_html(cfg, {}, "", true),
        clear_data_html(&cfg),
        shortcuts_help_html("[{\"action\":\"New tab\",\"keys\":[\"Ctrl+T\"]},{\"action\":\"Find\",\"keys\":[]}]", &cfg),
        shortcuts_help_html("[]", &cfg),
        recently_closed_html("[]", now, &cfg),
        cookies_html("[]", &cfg, now),
        tabs_page::tabs_page_html({}, &cfg),
        site_settings_html("[]", &cfg),
        site_settings_html("[{\"host\":\"a.example\",\"zoom\":150,\"camera\":\"allow\",\"microphone\":\"block\",\"notifications\":\"allow\","
                           "\"popups\":\"block\",\"autoplay\":\"block\",\"user_agent\":\"x\",\"reader\":true,\"hidden\":3,\"blocking_off\":true},"
                           "{\"host\":\"b.example\",\"hidden\":1}]",
                           {}, &cfg),
        about_page_html(horeyeus::collect(cfg, 2, "WebKitGTK", "GTK", "Wayland"), cfg),
    };
    for (const char* reason : {"not known: there is no such PEROW page", "Connection timed out", "TLS certificate error", "Unknown host",
                               "Connection refused", "Network is unreachable", "something else"})
        for (const NetState net : {NetState::Unknown, NetState::Offline, NetState::NoInternet, NetState::Portal})
            out.push_back(build_load_error_page_html(cfg, "https://e.example/", reason, "typed", "", "https://duckduckgo.com/?q=x", net));
    int i = 0;
    for (const char* url : {"http://i.example/", "perow://market/", "perow://history/", "file:///f", "about:blank", "https://i.example/fail",
                            "https://i.example/problem"}) {
        PageInfoData d;
        d.url = url;
        d.host = SitePrefs::host_of(d.url);
        d.certificate.subject = "CN=i.example";
        d.certificate.valid_until = now + 86400 * 100;
        d.certificate.problems = i == 6;
        d.kind = page_facts::kind_of(d.url, i == 5, d.certificate);
        d.tracker_count = i == 0 ? 1 : 0;
        ++i;
        out.push_back(page_info_html(d, &cfg));
        d.is_private = true;
        out.push_back(page_info_html(d, &cfg));
        d.is_tor = true;
        out.push_back(page_info_html(d, &cfg));
    }
    UserConfig other = cfg;
    other.tor_whole_browser = true;
    other.isolate_tabs = true;
    other.remember_downloads = true;
    out.push_back(build_settings_page_html(other, exts, "general", &pm, none, true));
    out.push_back(build_downloads_page_html({}, other));
    other.password_manager_enabled = false;
    out.push_back(build_passwords_page_html(true, true, {}, other));
    for (const auto& kind : storage_page::kinds()) {
        storage_page::Amount amount;
        amount.entries = 3;
        amount.files = 3;
        amount.bytes = 4096;
        out.push_back("<html><body>" + storage_page::detail::row_html(kind, amount) + "</body></html>");
    }
    return out;
}

static std::string fix_02_json(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) < 0x20) out += ' ';
        else out += c;
    }
    return out + "\"";
}

template <typename List>
static std::string fix_02_json_list(const List& list) {
    std::string out = "[";
    for (const std::string& s : list) out += (out.size() > 1 ? "," : "") + fix_02_json(s);
    return out + "]";
}

// A small HTML parser and DOM for the built-in pages, and the checks.
// argv: the runtime, the German dictionary, its additions, the pages and lists, the source folder.
static const char* const kFix02Driver = R"JS(
const fs = require("fs");
const [runtimeFile, dictFile, moreFile, specFile, sources] = process.argv.slice(2);
const runtime = fs.readFileSync(runtimeFile, "utf8"), spec = JSON.parse(fs.readFileSync(specFile, "utf8"));
const ENT = { amp: "&", lt: "<", gt: ">", quot: '"', apos: "'", nbsp: "\u00a0", middot: "\u00b7", rarr: "\u2192", larr: "\u2190",
  times: "\u00d7", hellip: "\u2026", ndash: "\u2013", mdash: "\u2014", ldquo: "\u201c", rdquo: "\u201d", uarr: "\u2191", darr: "\u2193" };
const dec = s => s.replace(/&(#x?[0-9a-fA-F]+|[a-z]+);/g, (m, e) =>
  e[0] === "#" ? String.fromCodePoint(e[1] === "x" ? parseInt(e.slice(2), 16) : +e.slice(1)) : (e in ENT ? ENT[e] : m));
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
  getElementsByTagName(t) {
    const out = [], T = String(t || "*").toUpperCase();
    (function go(e) { for (const c of e.childNodes) if (c.nodeType === 1) { if (T === "*" || c.tagName === T) out.push(c); go(c); } })(this);
    return out;
  }
  contains(n) { for (; n; n = n.parentNode) if (n === this) return true; return false; }
}
const VOID = { area: 1, base: 1, br: 1, col: 1, embed: 1, hr: 1, img: 1, input: 1, link: 1, meta: 1, source: 1, wbr: 1 };
function parse(html) {
  const doc = { nodeType: 9, readyState: "complete", addEventListener() {}, getElementById: () => null, querySelector: () => null };
  doc.createElement = t => new Element(doc, t);
  doc.createTextNode = v => new Text(doc, v);
  const root = doc.createElement("#root"), stack = [root];
  const re = /<!--[\s\S]*?-->|<!doctype[^>]*>|<(script|style|textarea|title)\b((?:"[^"]*"|'[^']*'|[^>"'])*)>([\s\S]*?)<\/\1\s*>|<\/([a-zA-Z][\w:-]*)\s*>|<([a-zA-Z][\w:-]*)((?:"[^"]*"|'[^']*'|[^>"'])*)>|([^<]+|<)/gi;
  const attrs = (e, s) => {
    const a = /([^\s"'\/=<>]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g;
    let m;
    while ((m = a.exec(s))) e.setAttribute(m[1].toLowerCase(), dec(m[2] !== undefined ? m[2] : m[3] !== undefined ? m[3] : m[4] || ""));
  };
  const text = s => {
    const top = stack[stack.length - 1], last = top.childNodes[top.childNodes.length - 1];
    if (last && last.nodeType === 3) last.nodeValue += s; else top.appendChild(doc.createTextNode(s));
  };
  let m;
  while ((m = re.exec(html))) {
    if (m[1]) {
      const e = stack[stack.length - 1].appendChild(doc.createElement(m[1]));
      attrs(e, m[2]);
      e.appendChild(doc.createTextNode(/script|style/i.test(m[1]) ? m[3] : dec(m[3])));
    } else if (m[4]) {
      const T = m[4].toUpperCase();
      for (let i = stack.length - 1; i > 0; i--) if (stack[i].tagName === T) { stack.length = i; break; }
    } else if (m[5]) {
      const e = stack[stack.length - 1].appendChild(doc.createElement(m[5]));
      attrs(e, m[6]);
      if (!VOID[m[5].toLowerCase()] && !/\/\s*$/.test(m[6])) stack.push(e);
    } else if (m[7] !== undefined) text(dec(m[7]));
  }
  const all = root.getElementsByTagName("*"), find = t => all.find(e => e.tagName === t);
  doc.documentElement = find("HTML") || root;
  doc.head = find("HEAD") || doc.documentElement;
  doc.body = find("BODY") || doc.documentElement;
  const title = find("TITLE");
  Object.defineProperty(doc, "title", { get: () => title ? title.textContent : "", set: v => { if (title) title.textContent = v; } });
  doc.getElementsByTagName = t => root.getElementsByTagName(t);
  return doc;
}

const window_ = {};
new Function("window", fs.readFileSync(dictFile, "utf8"))(window_);
const d = Object.assign({}, window_.__HOREYEUS_I18N__.d, new Function("return ({" + fs.readFileSync(moreFile, "utf8") + "})")());
// Every text a page is asked for is "translated" by a mark in front of it, so that it is found again.
spec.listed.forEach((k, i) => { d[k] = "\u00a7" + i + "\u00a7" + k; });

const run = doc => {
  const w = { document: doc, location: { search: "", href: "perow://x/" }, setTimeout() {}, __HOREYEUS_FORCE_LANG__: "de",
    __HOREYEUS_NO_LANG_PICKER__: 1, __HOREYEUS_I18N__: { lang: "de", d: d } };
  w.localStorage = { getItem: () => null, setItem() {} };
  w.MutationObserver = function (cb) { w.changed = t => cb([{ type: "childList", target: t }]); this.observe = () => {}; this.takeRecords = () => []; };
  new Function("window", "module", runtime)(w, undefined);
  return w;
};
const optedOut = n => { for (; n; n = n.parentNode) if (n.nodeType === 1 && n.getAttribute("translate") === "no") return true; return false; };
const SKIPPED = { SCRIPT: 1, STYLE: 1, SVG: 1, CODE: 1, TEXTAREA: 1, PRE: 1, KBD: 1 };
// What is read on the page or by a screen reader: texts and the four attributes, each with its element.
const shown = doc => {
  const out = [{ v: doc.title, node: null }];
  (function go(e, hidden) {
    if (e.nodeType === 3) { if (!hidden && e.nodeValue.trim()) out.push({ v: e.nodeValue, node: e }); return; }
    if (e.tagName === "SCRIPT" || e.tagName === "STYLE") return;
    for (const n of ["placeholder", "title", "aria-label", "alt"]) if (e.hasAttribute(n)) out.push({ v: e.getAttribute(n), node: e });
    for (const c of e.childNodes) go(c, hidden || e.tagName === "TITLE");
  })(doc.documentElement, false);
  return out;
};
const say = (name, problem) => console.log(problem ? "no " + name + ": " + problem : "ok " + name);

for (const page of spec.pages) {
  const a = parse(fs.readFileSync(page.a, "utf8")), b = parse(fs.readFileSync(page.b, "utf8"));
  // An element that holds nothing but a name from outside says so itself.
  const bare = shown(a).find(x => x.node && spec.plain.includes(x.v.trim()) && !optedOut(x.node) && !SKIPPED[x.node.tagName || x.node.parentNode.tagName]);
  say("marked " + page.name, bare ? JSON.stringify(bare.v) + " in <" + (bare.node.tagName || bare.node.parentNode.tagName) + ">" : "");

  run(a);
  const w = run(b);
  const named = s => spec.plain.reduce((t, p, i) => t.split(p).join(spec.hostile[i]), s);
  const want = shown(a).map(x => named(x.v)), got = shown(b).map(x => x.v);
  let at = want.findIndex((v, i) => v !== got[i]);
  if (at < 0 && want.length !== got.length) at = want.length;
  say("unchanged " + page.name, at < 0 ? "" : JSON.stringify(got[at]) + " instead of " + JSON.stringify(want[at]));

  // Later changes: the runtime looks at everything again, and a page script writes into a marked element.
  for (const e of [b.body, b.documentElement].concat(b.documentElement.getElementsByTagName("*").filter(optedOut))) w.changed(e);
  const even = s => s.trim().replace(/\s+/g, " ");  // the lookup may drop the blanks around a text of the page
  const again = shown(b).map(x => x.v), after = again.findIndex((v, i) => even(v) !== even(got[i]));
  let later = after < 0 ? "" : "seen again: " + JSON.stringify(again[after]) + " instead of " + JSON.stringify(got[after]);
  for (const e of b.documentElement.getElementsByTagName("*")) {
    if (later || e.getAttribute("translate") !== "no" || e.tagName === "TITLE" || e.getElementsByTagName("*").length) continue;
    for (const name of spec.hostile) {
      e.textContent = name;
      w.changed(e);
      if (e.textContent !== name) later = JSON.stringify(name) + " became " + JSON.stringify(e.textContent);
    }
  }
  say("later " + page.name, later);

  const all = shown(b).map(x => x.v).join("\n");
  const missing = page.listed.filter(k => !all.includes("\u00a7" + spec.listed.indexOf(k) + "\u00a7"));
  say("listed " + page.name, missing.join(" | "));
}

// The whole list: a text is a lookup key of a page as built, or its fixed words stand in a page script or a builder.
const mod = { exports: {} };
new Function("window", "module", runtime)(undefined, mod);
const keys = new Set();
const unjs = s => s.replace(/\\u([0-9a-fA-F]{4})/g, (m, h) => String.fromCharCode(parseInt(h, 16))).replace(/\\'/g, "'");
let corpus = "";
for (const file of spec.pages.map(p => p.a).concat(spec.states)) {
  const html = fs.readFileSync(file, "utf8");
  corpus += dec(unjs(html));
  for (const k of mod.exports.collect(parse(html))) keys.add(k);
}
for (const f of fs.readdirSync(sources))
  if (/\.(hpp|cpp)$/.test(f) && !f.startsWith("ui_i18n"))
    corpus += dec(unjs(fs.readFileSync(sources + "/" + f, "utf8").replace(/\\xc2\\xb7/g, "\u00b7")));
const escaped = s => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
let onPage = 0, whole = 0, pieces = 0;
const unknown = [];
for (const text of spec.texts) {
  const pattern = new RegExp("^" + text.split(/\{t?\d+\}/).map(escaped).join("[^<]{1,300}?") + "$");
  if ([...keys].some(k => pattern.test(k))) { onPage++; continue; }
  const fixed = text.split(/\{t?\d+\}|<\/?\d+\/?>/).map(s => dec(s).trim()).filter(s => s.length >= 2);
  if (fixed.every(s => corpus.includes(s))) whole++;
  else if (fixed.every(s => (s.match(/[A-Za-z]{3,}/g) || []).every(word => corpus.includes(word)))) pieces++;
  else unknown.push(text);
}
console.log("list: " + onPage + " keys of built pages, " + whole + " in a script or builder, " + pieces + " put together by code");
say("texts list", unknown.join(" | ") || (onPage * 2 < spec.texts.length ? "only " + onPage + " found on built pages" : ""));
)JS";

static int run_fix_02_runtime_tests() {
#if defined(__linux__)
    namespace data = horeyeus::ui_i18n_data;
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix 02: no node here, the page runtime is not run\n";
        return 0;
    }
    const int64_t now = std::time(nullptr);
    const std::vector<Fix02Page> plain = fix_02_pages(kFix02Plain, now), hostile = fix_02_pages(kFix02Hostile, now);
    std::vector<std::string> listed = {"At least {1} blocked", "Blocking for {1}"};
    const auto write = [](const std::string& name, const std::string& text) {
        const fs::path path = test_tmp_path("fix02-" + name);
        std::ofstream(path, std::ios::binary) << text;
        return path.string();
    };
    std::string pages;
    for (size_t i = 0; i < plain.size() && i < hostile.size(); ++i) {
        for (const std::string& key : plain[i].listed)
            if (std::find(listed.begin(), listed.end(), key) == listed.end()) listed.push_back(key);
        pages += std::string(i ? "," : "") + "{\"name\":" + fix_02_json(plain[i].name) +
                 ",\"a\":" + fix_02_json(write("a-" + plain[i].name + ".html", plain[i].html)) +
                 ",\"b\":" + fix_02_json(write("b-" + plain[i].name + ".html", hostile[i].html)) +
                 ",\"listed\":" + fix_02_json_list(plain[i].listed) + "}";
    }
    std::vector<std::string> states;
    for (const std::string& html : fix_02_states(now)) states.push_back(write("state-" + std::to_string(states.size()) + ".html", html));
    const std::string driver = write("driver.js", kFix02Driver), runtime = write("runtime.js", data::join(data::kRuntimeJs)),
                      dict = write("dict.js", data::join(data::dict_parts("de"))),
                      more = write("more.js", data::join(horeyeus::ui_i18n::more_parts("de"))),
                      spec = write("spec.json", "{\"plain\":" + fix_02_json_list(kFix02Plain) + ",\"hostile\":" + fix_02_json_list(kFix02Hostile) +
                                                    ",\"listed\":" + fix_02_json_list(listed) +
                                                    ",\"texts\":" + fix_02_json_list(std::vector<std::string>(std::begin(kFix02Texts), std::end(kFix02Texts))) +
                                                    ",\"states\":" + fix_02_json_list(states) + ",\"pages\":[" + pages + "]}");
    const fs::path out = test_tmp_path("fix02-out.txt");
    const std::string sources = (fs::path(__FILE__).parent_path().parent_path() / "src").string();
    const std::string run = "node '" + driver + "' '" + runtime + "' '" + dict + "' '" + more + "' '" + spec + "' '" + sources + "' >'" +
                            out.string() + "' 2>&1";
    const int status = std::system(run.c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said = "\n" + std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    CHECK(status == 0, "fix 02: the runtime script runs:" + said);

    // One line per page and question; a question holds when every page says "ok".
    const auto holds = [&](const std::string& question, size_t wanted, std::string& wrong) {
        size_t yes = 0;
        std::istringstream lines(said);
        for (std::string line; std::getline(lines, line);) {
            if (line.rfind("ok " + question + " ", 0) == 0) ++yes;
            else if (line.rfind("no " + question + " ", 0) == 0) wrong += "\n" + line;
        }
        return wrong.empty() && yes == wanted;
    };
    std::string marked, unchanged, found;
    CHECK(holds("marked", plain.size(), marked), "fix 02: an element with only a name from outside says translate=\"no\"" + marked);
    const bool as_built = holds("unchanged", plain.size(), unchanged), after_changes = holds("later", plain.size(), unchanged);
    CHECK(as_built && after_changes, "fix 02: page translation never touches user content, also when the page changes" + unchanged);
    const bool beside = holds("listed", plain.size(), found), whole_list = holds("texts", 1, found);
    CHECK(beside && whole_list, "fix 02: PEROW's own texts beside it are still found, and every text of the list belongs to a page" + found);
    if (const size_t at = said.find("\nlist: "); at != std::string::npos) std::cout << "fix 02 " << said.substr(at + 1, said.find('\n', at + 1) - at);
#endif
    return 0;
}

static int run_fix_02_tests() {
    using namespace horeyeus;
    UserConfig cfg;
    cfg.bridge_token = "tok";

    // ---- where a page script writes a name, it marks the element ----
    const std::string downloads = build_downloads_page_html({}, cfg), ai = build_ai_page_html(cfg, true), notes = build_notes_page_html(cfg);
    BookmarkManager bookmarks;
    const std::string home = build_home_page_html(bookmarks, cfg);
    CHECK(downloads.find("own.setAttribute('translate','no')") != std::string::npos &&
              ai.find("if(m.r==='user'||m.r==='ai')e.setAttribute('translate','no')") != std::string::npos &&
              notes.find("if (x.name) opt.setAttribute('translate', 'no')") != std::string::npos &&
              notes.find("a.setAttribute('translate', 'no')") != std::string::npos &&
              notes.find("e.title ? ' translate=\"no\"' : ''") != std::string::npos &&
              home.find("tx.setAttribute('translate','no')") != std::string::npos,
          "fix 02: downloads, the AI chat, notes and suggestions mark what a script writes");

    AccountSession none, member;
    member.username = "member";
    member.token = "t";
    const std::string forum = build_forum_page_html(cfg, member), market = build_market_page_html(cfg);
    CHECK(forum.find("own(el('h3',null,t.title))") != std::string::npos && forum.find("own(el('div','desc',t.body))") != std::string::npos &&
              forum.find("own(el('div',null,r.body))") != std::string::npos && market.find("own(el('div','desc',x.description||''))") != std::string::npos &&
              market.find("function own(e)") != std::string::npos,
          "fix 02: forum and market texts of other people are marked");

    // ---- a title that names an address stays ----
    const std::string source = source_view_html("https://src.example/", "x", &cfg);
    CHECK(source.find("<title translate=\"no\">") != std::string::npos &&
              ui_i18n_data::join(ui_i18n_data::kRuntimeJs).find("optedOut(head)") != std::string::npos,
          "fix 02: the title of a page about an address is not looked up");

    // ---- summaries: one element per text ----
    UserConfig on = cfg;
    on.isolate_tabs = true;
    PrivacyManager privacy;
    ExtensionsManager extensions;
    const std::string settings = build_settings_page_html(on, extensions, "privacy", &privacy, none, true);
    const std::string site = site_settings_html("[{\"host\":\"a.example\",\"zoom\":150,\"camera\":\"allow\"}]", &cfg);
    storage_page::Amount amount;
    amount.entries = 2;
    amount.bytes = 10;
    const std::string storage = storage_page::detail::row_html(storage_page::kinds()[0], amount);
    const std::string marked = highlights::page_html(cfg, {{"1", "https://hl.example/p", "t", "x", "", "", "", "blue", 1000, true}}, "", true);
    CHECK(settings.find("id=\"chk-sum\"><span>") != std::string::npos && settings.find("</span><span> </span><span>") != std::string::npos &&
              site.find("class=\"muted site-sum\"><span>Zoom 150%</span><span>, </span><span>") != std::string::npos &&
              storage.find("<span class=\"row-title\"><span>History</span> <span") != std::string::npos &&
              marked.find(" ago</span> <span class=\"badge\">Not found on the page any more</span>") != std::string::npos,
          "fix 02: the summaries of the check-up, the site cards, storage and highlights are separate texts");
    return run_fix_02_runtime_tests();
}
