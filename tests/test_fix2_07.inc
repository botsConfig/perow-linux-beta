// Tests of fix fix2_07: what the AI companion says can be translated. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/ai_bridge.hpp"
#include "../src/ui_i18n.hpp"

#include <regex>

#if defined(__linux__)
namespace fix2_07 {

namespace ai = horeyeus::ai;
namespace text = horeyeus::ai::text;
namespace pk = horeyeus::passkeys;
namespace ui_i18n = horeyeus::ui_i18n;

static std::vector<std::string> values_of(const std::string& s) {
    std::vector<std::string> out;
    for (size_t at = 0; at + 2 < s.size(); ++at)
        if (s[at] == '{' && s[at + 1] >= '1' && s[at + 1] <= '9' && s[at + 2] == '}') out.push_back(s.substr(at, 3));
    return out;
}

// True when s is a text of the list, with anything in the places of its values.
static bool listed(const std::string& s) {
    for (const auto& t : text::all()) {
        std::string re;
        for (const char* p = t.text; *p; ++p) {
            if (p[0] == '{' && p[1] >= '1' && p[1] <= '9' && p[2] == '}') { re += "[\\s\\S]+"; p += 2; continue; }
            if (std::string("\\^$.|?*+()[]{}").find(*p) != std::string::npos) re += '\\';
            re += *p;
        }
        if (std::regex_match(s, std::regex(re))) return true;
    }
    return false;
}

// "Ollama error {1}." with its values filled in, as a sample.
static std::string sample(const std::string& s) { return text::fill(s.c_str(), {"7.5", "12", "34"}); }

static int check_list() {
    std::string bad, twice;
    std::set<std::string> seen;
    for (const auto& t : text::all()) {
        const std::string s = t.text;
        const auto marks = values_of(s);
        const bool starts = !s.empty() && (std::isupper(static_cast<unsigned char>(s[0])) || std::isdigit(static_cast<unsigned char>(s[0])) || s[0] == '{');
        // A sentence ends with its mark, a value or a bracket; a label ("Ready") takes none.
        const bool ends = !s.empty() && ((t.where & text::kLabel) ? s.back() != '.' || s.ends_with("...") : std::string(".?!:)}").find(s.back()) != std::string::npos);
        bool form = s.find_first_of("<>&\n\"") == std::string::npos && s.find("}{") == std::string::npos;
        for (size_t i = 0; i < marks.size(); ++i) form = form && s.find("{" + std::to_string(i + 1) + "}") != std::string::npos;
        if (!starts || !ends || !form) bad += " [" + s + "]";
        if (!seen.insert(s).second) twice += " [" + s + "]";
    }
    CHECK(text::all().size() > 80 && bad.empty(), "fix2_07: every text is a whole sentence or a label in the texts form:" + bad);
    CHECK(twice.empty(), "fix2_07: no text is listed twice:" + twice);
    return 0;
}

struct Service {
    fs::path base = test_tmp_path("fix2_07-" + horeyeus::UserConfig::new_bridge_token().substr(0, 8));
    pk::OpenSslCryptoBackend crypto;
    ai::SecretStore secrets{crypto, nullptr, base / "sec"};
    std::function<ai::HttpResult(const ai::HttpRequest&)> answer = [](const ai::HttpRequest&) { return ai::HttpResult{}; };
    ai::AiService svc{secrets, base, [this](const ai::HttpRequest& r) { return answer(r); }};
    horeyeus::UserConfig cfg;

    pk::Json status() {
        pk::Json j;
        pk::json_parse(svc.status_json(cfg, false), j);
        return j;
    }
    bool wait() {
        for (int i = 0; i < 500; ++i) {
            const pk::Json j = status();
            const pk::Json* b = j.find("busy");
            const pk::Json* p = j.find("pull");
            if (b && !b->boolean && p && !p->find("active")->boolean) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    }
    std::string last_line() {
        const pk::Json j = status();
        const pk::Json* chat = j.find("chat");
        return chat && !chat->items.empty() ? chat->items.back().get_string("t") : std::string();
    }
    bool cap() { const pk::Json j = status(); const pk::Json* c = j.find("cap"); return c && c->boolean; }
    std::string send(const std::string& mode) {
        ai::AiSettings st;
        st.mode = mode;
        st.local_model = "qwen2.5:1.5b";  // chosen by hand: the free memory of this computer does not matter
        svc.apply_settings(st);
        svc.clear_chat();
        return svc.send("hi", "") && wait() ? last_line() : std::string("(no answer)");
    }
};

static ai::HttpResult http_answer(int status, const std::string& body = "", const std::string& error = "") {
    ai::HttpResult r;
    r.status = status;
    r.body = body;
    r.error = error;
    return r;
}

static int check_failing_sends() {
    Service s;
    std::string wrong;
    // Each failure has to say exactly the sentence of the list.
    const auto want = [&](const std::string& mode, const std::string& expect) {
        const std::string got = s.send(mode);
        if (got != expect || !listed(got)) wrong += "\n  " + mode + ": \"" + got + "\" instead of \"" + expect + "\"";
    };
    want("off", text::kAiOff);
    want("byok", text::kNoKey);
    want("sub", text::kSubInactive);

    s.secrets.set("byok_key", "sk-ant-" "api03-FIXTWOSEVENFIXTWOSEVEN");
    s.svc.invalidate_secrets();
    const auto with = [&](ai::HttpResult r) { s.answer = [r](const ai::HttpRequest&) { return r; }; };
    with(http_answer(0));
    want("byok", text::kNoNetwork);
    with(http_answer(0, "", "Couldn't resolve host name"));
    want("byok", "Could not reach the AI service: Couldn't resolve host name");
    with(http_answer(0, "", text::kNoCurl));
    want("byok", text::kNoCurl);
    with(http_answer(401));
    want("byok", text::kRejected);
    with(http_answer(429));
    want("byok", text::kRateLimited);
    with(http_answer(429, R"({"error":{"message":"Your account is limited."}})"));
    want("byok", "Anthropic refused the request (429): Your account is limited.");
    with(http_answer(500));
    want("byok", "AI service error 500.");
    with(http_answer(400, R"({"error":{"message":"max_tokens: too large"}})"));
    want("byok", "AI service error 400: max_tokens: too large");
    with(http_answer(400, R"({"error":{"message":"Your credit balance is too low."}})"));
    want("byok", text::kNoCredit);
    with(http_answer(200, "not json"));
    want("byok", text::kUnreadable);
    with(http_answer(200, R"({"content":[{"type":"tool_use","id":"t","name":"list_dir","input":{"path":""}}],"stop_reason":"tool_use"})"));
    want("byok", text::kTooManySteps);
    with(http_answer(429, R"({"error":"cap","window":"week","reset":1800000000})"));
    want("sub", text::kSubInactive);
    CHECK(!s.cap(), "fix2_07: cap is false after an ordinary failure");
    s.secrets.set("gateway_token", "hya" "_0123456789abcdef0123");
    s.svc.invalidate_secrets();
    want("sub", text::kUsageLimit);
    CHECK(s.cap() && s.status().get_string("error") == text::kUsageLimit, "fix2_07: a usage limit sets cap");
    s.svc.clear_chat();
    CHECK(!s.cap(), "fix2_07: clearing the chat takes cap back");
    s.send("sub");
    with(http_answer(503));
    want("sub", "AI service error 503.");
    CHECK(!s.cap(), "fix2_07: the next failure is no usage limit");

    const std::string has_model = R"({"models":[{"name":"qwen2.5:1.5b"}]})";
    with(http_answer(0));
    want("local", text::kOllamaNotRunningInstall);
    with(http_answer(200, R"({"models":[]})"));
    want("local", text::kModelMissing);
    const auto chat_answers = [&](ai::HttpResult r) {
        s.answer = [r, has_model](const ai::HttpRequest& q) { return q.url.find("/api/tags") != std::string::npos ? http_answer(200, has_model) : r; };
    };
    chat_answers(http_answer(0, "", "Timeout was reached"));
    want("local", text::kOllamaNotRunning);
    chat_answers(http_answer(404));
    want("local", text::kModelNotThere);
    chat_answers(http_answer(500));
    want("local", "Ollama error 500.");
    chat_answers(http_answer(200, "{}"));
    want("local", text::kUnreadable);
    CHECK(wrong.empty(), "fix2_07: a failing send in every mode says a text of the list:" + wrong);

    ai::Hardware small;
    small.ram_free_mb = 100;
    const std::string no_ram = ai::pick_tier(small).reason;
    small.ram_free_mb = 100000;
    small.disk_free_mb = 10;
    const std::string no_disk = ai::pick_tier(small).reason;
    for (const std::string& why : {no_ram, no_disk})
        CHECK(listed(text::cannot_run(why)) && listed(text::reason_sentence(why)) && text::reason_sentence(why)[0] == 'N',
              "fix2_07: why the free AI cannot run is a whole sentence: " + text::reason_sentence(why));
    const std::string hardware = s.svc.status_json(s.cfg, true);
    CHECK(hardware.find("\"reason\":\"needs") == std::string::npos, "fix2_07: the reason on the page is no fragment");

    std::atomic<bool> stop{true};
    ai::ToolEnv env;
    std::vector<ai::Turn> history;
    const ai::RunResult stopped = ai::run_task([](const std::string&, const std::vector<ai::Turn>&, const std::vector<ai::ToolDef>&) { return ai::Reply{}; },
                                               s.svc.sandbox(), env, history, "x", false, "", &stop);
    CHECK(stopped.error == text::kStopped, "fix2_07: a stopped task says Stopped.");
    return 0;
}

static int check_download_and_link() {
    CHECK(std::string(text::pull_status("pulling manifest")) == text::kStarting && std::string(text::pull_status("pulling 8daa9a0a1b2c")) == text::kDownloadingModel &&
              std::string(text::pull_status("verifying sha256 digest")) == text::kChecking && std::string(text::pull_status("writing manifest")) == text::kFinishing &&
              std::string(text::pull_status("removing any unused layers")) == text::kFinishing && std::string(text::pull_status("success")) == text::kFinishing &&
              std::string(text::pull_status("something new")) == text::kDownloadingModel,
          "fix2_07: the words of Ollama while pulling become our own");

    Service s;
    std::vector<std::string> shown;
    s.answer = [&](const ai::HttpRequest& q) {
        if (q.url.find("/api/tags") != std::string::npos) return http_answer(200, R"({"models":[]})");
        for (const char* line : {"{\"status\":\"pulling manifest\"}\n", "{\"status\":\"verifying sha256 digest\"}\n",
                                 "{\"error\":\"pull model manifest: file does not exist\"}\n"}) {
            q.on_data(line, std::strlen(line));
            const pk::Json j = s.status();
            shown.push_back(j.find("pull")->get_string("text"));
        }
        return http_answer(200);
    };
    ai::AiSettings st;
    st.mode = "local";
    st.local_model = "qwen2.5:1.5b";
    s.svc.apply_settings(st);
    s.svc.download_model();
    CHECK(s.wait() && shown.size() == 3 && shown[0] == text::kStarting && shown[1] == text::kChecking,
          "fix2_07: the download line shows our own words");
    CHECK(s.status().get_string("error") == "Ollama could not download the model: pull model manifest: file does not exist",
          "fix2_07: the words of Ollama are a value at the end: " + s.status().get_string("error"));

    const auto pull_error = [](ai::HttpResult r) {
        std::string err;
        ai::ollama_pull([r](const ai::HttpRequest&) { return r; }, "m", [](int, const std::string&) { return true; }, err);
        return err;
    };
    std::string none, start;
    ai::start_ollama_server("", none);
    CHECK(pull_error(http_answer(0)) == text::kOllamaNotRunning && pull_error(http_answer(200)) == text::kPullFailed &&
              pull_error(http_answer(0, "", "Timeout was reached")) == "Could not reach Ollama: Timeout was reached" &&
              pull_error(http_answer(0, "", text::kStopped)) == text::kStopped && none == text::kOllamaNotInstalled,
          "fix2_07: a failed download says a whole sentence");

    horeyeus::AccountSession acc;
    const auto link_error = [&](ai::HttpResult r) {
        std::string err;
        s.answer = [r](const ai::HttpRequest&) { return r; };
        s.svc.link_subscription(acc, err);
        return err;
    };
    CHECK(link_error(http_answer(200)) == text::kSignInFirst, "fix2_07: linking without an account");
    acc.username = "u";
    acc.token = "t";
    acc.api_origin = "https://horeyeus.com";
    CHECK(link_error(http_answer(402)) == text::kNoSubscription && link_error(http_answer(500)) == text::kNoSubscriptionService &&
              link_error(http_answer(200, R"({"token":"nothing"})")) == text::kNoToken,
          "fix2_07: a failed link says a whole sentence");
    return 0;
}

static int check_undo_and_export() {
    Service s;
    std::string what, wrong;
    CHECK(!s.svc.undo_last(what) && what == text::kNoChanges, "fix2_07: nothing to undo is a sentence: " + what);
    ai::Sandbox& box = s.svc.sandbox();
    box.write_file("docs/a.md", "one");
    box.write_file("docs/a.md", "two");
    box.make_dir("docs/new");
    box.move_file("docs/a.md", "notes/a.md");
    for (const char* expect : {"Undone: docs/a.md was moved back.", "Undone: the folder docs/new was removed.", "Undone: docs/a.md was restored.",
                               "Undone: docs/a.md was removed."})
        if (!s.svc.undo_last(what) || what != expect || s.last_line() != expect || !listed(what)) wrong += " [" + what + " / " + expect + "]";
    CHECK(wrong.empty(), "fix2_07: what was undone is a sentence:" + wrong);

    std::string exists, no_folder;
    s.svc.export_sandbox(s.base, exists);
    std::ofstream(s.base / "a-file") << "x";
    s.svc.export_sandbox(s.base / "a-file" / "out", no_folder);
    CHECK(exists == text::kExportExists && no_folder == text::kExportNoFolder, "fix2_07: export errors are sentences: " + exists + " / " + no_folder);
    return 0;
}

// The German dictionary with entries of this test on top, as if translated.
static ui_i18n::detail::Table german_with(const std::string& entries) {
    ui_i18n::detail::Table mine, out = ui_i18n::detail::table_of("de");
    ui_i18n::detail::add_pairs(mine, entries, 0, true);
    for (const auto& [k, v] : mine.exact) out.exact[k] = v;
    out.patterns.insert(out.patterns.begin(), mine.patterns.begin(), mine.patterns.end());
    return out;
}

static std::string js_quoted(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

// The key in the form of say(): a value is <n/>.
static std::string drawn_form(const std::string& s) { return std::regex_replace(s, std::regex("\\{([0-9])\\}"), "<$1/>"); }

static int check_toasts() {
    std::string entries, wrong;
    for (const auto& t : text::all())
        if (t.where & text::kDrawn) entries += js_quoted(drawn_form(t.text)) + ":" + js_quoted(std::string("#") + t.name + " " + drawn_form(t.text)) + ",";
    const ui_i18n::detail::Table table = german_with(entries);
    for (const auto& t : text::all()) {
        if (!(t.where & text::kDrawn)) continue;
        const std::string got = ui_i18n::detail::line_in(table, sample(t.text));
        if (got != std::string("#") + t.name + " " + sample(t.text)) wrong += " [" + std::string(t.text) + " -> " + got + "]";
    }
    CHECK(wrong.empty(), "fix2_07: say() finds every toast by its form:" + wrong);

    Service s;
    horeyeus::AccountSession acc;
    acc.api_origin = "https://horeyeus.com";
    std::vector<std::string> toasts;
    ai::BridgeHost h;
    h.toast = [&](const std::string& t) { toasts.push_back(t); };
    h.open_tab = [](const std::string&) {};
    h.open_folder = [](const std::string&) {};
    h.run_on_ui = [](std::function<void()> f) { f(); };
    h.last_page = [] { return std::string(); };
    ai::AiBridge br(s.cfg, acc, s.svc, s.secrets, h);
    for (const char* msg : {"ai_send_page:x", "ai_undo", "ai_set_mode:sub", "ai_save_key:no", "ai_save_key:sk-ant-" "api03-ABCDEFGHIJKLMNOP",
                            "ai_save_key:sk-ant-" "oat01-ABCDEFGHIJKLMNOP", "ai_remove_key", "ai_link_sub", "ai_debug_send", "ai_open_folder",
                            "ai_clear_sandbox"})
        br.handle(msg);
    br.set_debug_logs(true);
    br.set_debug_logs(false);
    wrong.clear();
    for (const std::string& t : toasts)
        if (!listed(t)) wrong += " [" + t + "]";
    CHECK(toasts.size() >= 13 && wrong.empty(), "fix2_07: every toast of the AI is a text of the list:" + wrong);

    // A value that is a text of ours is translated before it goes into the toast.
    auto& german = const_cast<ui_i18n::detail::Table&>(ui_i18n::detail::table_of("de"));
    const auto before = german.exact;
    german.exact[text::kNoChanges] = "#empty";
    const std::string lang = "de";
    const std::string* source = ui_i18n::ui_language_source();
    ui_i18n::ui_language_source() = &lang;
    toasts.clear();
    br.handle("ai_undo");
    ui_i18n::ui_language_source() = source;
    german.exact = before;
    CHECK(toasts.size() == 1 && toasts[0] == "Nothing to undo: #empty", "fix2_07: the reason in a toast is in the user's language: " + (toasts.empty() ? "" : toasts[0]));
    return 0;
}

// argv: the page scripts for German, the entries of this test, the lines to look up, the script of perow://ai/.
static const char* const kDriver = R"JS(
const fs = require("fs");
const [runtimeFile, entriesFile, linesFile, pageFile] = process.argv.slice(2);
const say = (name, wrong) => console.log(wrong ? "no " + name + ": " + wrong : "ok " + name);
const none = () => {};
const rw = { document: { readyState: "loading", addEventListener: none, createElement: () => ({}),
    documentElement: { classList: { add: none, remove: none }, appendChild: none } }, location: { search: "", href: "perow://ai/" }, setTimeout: none,
  localStorage: { getItem: () => null, setItem: none } };
new Function("window", "module", fs.readFileSync(runtimeFile, "utf8"))(rw, undefined);
Object.assign(rw.__HOREYEUS_I18N__.d, JSON.parse(fs.readFileSync(entriesFile, "utf8")));
let wrong = "";
for (const line of fs.readFileSync(linesFile, "utf8").split("\n").filter(Boolean)) {
  const [text, want] = line.split("\t"), got = rw.HoreyeusI18n.t(text);
  if (got !== want) wrong += " [" + text + " -> " + got + "]";
}
say("runtime", wrong);

// The page script on elements that only count what is written into them.
let writes = 0;
const element = () => ({ kids: [], hidden: false, style: {}, value: "", scrollTop: 0, clientHeight: 0, scrollHeight: 0, _text: "",
  set textContent(v) { writes++; this._text = String(v); this.kids = []; },
  get textContent() { return this._text + this.kids.map(k => k.textContent).join("|"); },
  appendChild(k) { this.kids.push(k); return k; }, setAttribute(n, v) { this[n] = v; }, addEventListener: none, focus: none });
const ids = {};
const $ = id => ids[id] || (ids[id] = element());
const document = { getElementById: $, createElement: element, querySelectorAll: () => [] };
const window = { addEventListener: none };
new Function("window", "document", "setInterval", fs.readFileSync(pageFile, "utf8"))(window, document, none);
const state = () => ({ mode: "sub", state: "error", cap: true, has_key: false, keyring: true, sandbox: "/s", idle_min: 10, busy: false,
  error: "anything", pull: { active: false, pct: 0, text: "" }, quota: { known: true, used_5h: 1, cap_5h: 2, reset_5h: 0, used_week: 1,
  cap_week: 2, reset_week: 0, used_month: 1, cap_month: 2 }, chat: [{ r: "file", t: "docs/{1}.md" }, { r: "error", t: "Stopped." }],
  hw: { ok: true, reason: "", model: "m", size_text: "1.0", need_text: "3.9", free_text: "5.0", total_text: "15.6", cores: 8,
    ollama: true, ollama_installed: true, downloaded: false } });
window.__aiUpdate(state());
const first = writes, line = $("chat").kids[0];
window.__aiUpdate(state());
say("unchanged", writes === first && $("chat").kids[0] === line ? "" : (writes - first) + " writes for the same state");
say("chat", line.textContent === "Wrote docs/{1}.md" && $("chat").kids[1].textContent === "Stopped." ? "" : $("chat").textContent);
say("hardware", $("hwinfo").textContent === "RAM free: 5.0 GB of 15.6 GB|8 cores|Ollama is running.|The model is not downloaded yet." ? "" : $("hwinfo").textContent);
say("cap", $("switchlocal").hidden === false ? "" : "no button at a usage limit");
const other = state();
other.cap = false; other.chat.push({ r: "info", t: "x" }); other.hw.ok = false; other.hw.reason = "Needs about 9 GB free disk space.";
window.__aiUpdate(other);
say("changed", $("chat").kids.length === 3 && $("switchlocal").hidden === true ? "" : "not filled anew");
say("why", $("local-why").textContent === "Free option unavailable.|Needs about 9 GB free disk space." ? "" : $("local-why").textContent);
)JS";

static int check_page() {
    horeyeus::UserConfig cfg;
    cfg.bridge_token = "tok";
    const std::string html = horeyeus::build_ai_page_html(cfg);
    CHECK(html.find(".indexOf(") == std::string::npos && html.find("S.cap") != std::string::npos,
          "fix2_07: the page decides by cap, not by English words");
    if (std::system("node --version >/dev/null 2>&1") != 0) {
        std::cout << "[skip] fix2_07: no node here, the page scripts are not run\n";
        return 0;
    }
    const auto write = [](const std::string& name, const std::string& content) {
        const fs::path path = test_tmp_path("fix2_07-" + name);
        std::ofstream(path, std::ios::binary) << content;
        return path.string();
    };
    // Every text of the page, with an entry made here, has to be found by the page runtime, with values in it too.
    std::string entries = "{", lines;
    for (const auto& t : text::all()) {
        if (!(t.where & text::kOnPage)) continue;
        entries += std::string(entries.size() > 1 ? "," : "") + js_quoted(t.text) + ":" + js_quoted(std::string("#") + t.name + " " + t.text);
        lines += sample(t.text) + "\t#" + t.name + " " + sample(t.text) + "\n";
    }
    const size_t from = html.find("<script>") + 8, to = html.find("</script>", from);
    const std::string run = "node '" + write("driver.js", kDriver) + "' '" + write("runtime.js", ui_i18n::page_script("de")) + "' '" +
                            write("entries.json", entries + "}") + "' '" + write("lines.txt", lines) + "' '" +
                            write("page.js", html.substr(from, to - from)) + "'";
    const fs::path out = test_tmp_path("fix2_07-out.txt");
    const int status = std::system((run + " >'" + out.string() + "' 2>&1").c_str());
    std::ifstream in(out, std::ios::binary);
    const std::string said = "\n" + std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    CHECK(status == 0, "fix2_07: the page scripts run:" + said.substr(0, 2000));
    for (const char* name : {"runtime", "unchanged", "chat", "hardware", "cap", "changed", "why"}) {
        const size_t at = said.find(std::string("\nno ") + name);
        CHECK(said.find(std::string("\nok ") + name + "\n") != std::string::npos,
              std::string("fix2_07: the page, ") + name + ":" + (at == std::string::npos ? said.substr(0, 600) : said.substr(at, 900)));
    }
    return 0;
}

}  // namespace fix2_07
#endif

static int run_fix2_07_tests() {
#if defined(__linux__)
    if (fix2_07::check_list() != 0) return 1;
    if (fix2_07::check_failing_sends() != 0) return 1;
    if (fix2_07::check_download_and_link() != 0) return 1;
    if (fix2_07::check_undo_and_export() != 0) return 1;
    if (fix2_07::check_toasts() != 0) return 1;
    if (fix2_07::check_page() != 0) return 1;
#endif
    return 0;
}
