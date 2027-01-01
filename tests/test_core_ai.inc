// The AI core, its network code and the debug log.
static int run_ai_tests() {
    namespace ai = horeyeus::ai;
    std::error_code ec;
    // Config defaults and round trip
    {
        horeyeus::UserConfig c;
        CHECK(c.ai_mode == "off" && !c.debug_logs_enabled && c.ai_idle_unload_min == 10 && c.ai_onboarded_version.empty(),
              "AI config defaults: mode off, debug logs off, idle unload 10 min, not onboarded");
        CHECK(!c.hardware_acceleration && !c.vim_mode_enabled && !c.strip_tracking_params && !c.auto_fullscreen_videos,
              "protected defaults stay off");
    }
    // Redaction
    {
        const std::string key = "sk-ant-" "api03-AbCdEfGhIjKlMnOp_123456";
        CHECK(ai::redact("my key is " + key + " ok").find("sk-ant") == std::string::npos, "sk-ant key is redacted");
        CHECK(ai::redact("my key is " + key + " ok") == "my key is [redacted] ok", "text around a key is kept");
        CHECK(ai::redact("Authorization: Bearer " "abcdef1234567890") == "Authorization: Bearer [redacted]", "Bearer value is redacted");
        CHECK(ai::redact("x-api-key: " "abcdef1234567890xyz").find("abcdef") == std::string::npos, "x-api-key value is redacted");
        CHECK(ai::redact("token hya" "_9f8e7d6c5b4a3210ffee here").find("hya" "_9f8e") == std::string::npos, "gateway token is redacted");
        CHECK(ai::redact("The bearer of bad news and a task-list") == "The bearer of bad news and a task-list", "ordinary words are not redacted");
        CHECK(ai::redact("") == "", "empty string stays empty");
    }
    // Onboarding flag
    {
        CHECK(ai::needs_onboarding(""), "first run asks the AI mode question");
        CHECK(!ai::needs_onboarding(ai::onboarding_done_value()), "answered current revision does not ask again");
        CHECK(ai::needs_onboarding("0"), "older revision asks again");
        CHECK(ai::needs_onboarding("junk"), "unreadable flag asks again");
    }
    // Tier choice
    {
        ai::Hardware hw;
        hw.disk_free_mb = 100000;
        hw.ram_free_mb = 3000;
        CHECK(!ai::pick_tier(hw).ok && ai::pick_tier(hw).reason.find("GB free RAM") != std::string::npos, "3 GB free RAM disables the free option with a reason");
        hw.ram_free_mb = 5000;
        CHECK(ai::pick_tier(hw).ok && ai::pick_tier(hw).tier.name == "tiny", "5 GB free picks tiny");
        hw.ram_free_mb = 14000;
        CHECK(ai::pick_tier(hw).tier.name == "small", "14 GB free picks small");
        hw.ram_free_mb = 30000;
        CHECK(ai::pick_tier(hw).tier.name == "medium", "30 GB free picks medium");
        hw.disk_free_mb = 800;
        CHECK(!ai::pick_tier(hw).ok && ai::pick_tier(hw).reason.find("disk") != std::string::npos, "no disk space disables the free option");
    }
    // Sandbox
    {
        const fs::path root = horeyeus::platform::temp_root_dir() / ("horeyeus-ai-test-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
        const fs::path outside = root.parent_path() / (root.filename().string() + "-outside");
        fs::create_directories(outside, ec);
        ai::Sandbox sb(root / "ai-sandbox");
        CHECK(sb.ensure_layout() && fs::exists(root / "ai-sandbox" / "claude.md") && fs::exists(root / "ai-sandbox" / "notes"), "layout and claude.md are created");
        {
            std::ofstream(root / "ai-sandbox" / "claude.md", std::ios::trunc) << "mine";
            sb.ensure_layout();
            CHECK(sb.read_file("claude.md").data == "mine", "an edited claude.md is kept");
        }
        for (const char* bad : {"../x", "notes/../../x", "/etc/passwd", "\\\\host\\share", "C:\\Windows\\a", "~/x", ".ai/journal.tsv", "notes/.ai/x"})
            CHECK(!sb.resolve(std::string(bad, std::char_traits<char>::length(bad))), std::string("path refused: ") + bad);
        CHECK(!sb.resolve(std::string("a\0b", 3)), "path with a NUL byte is refused");
        CHECK(sb.resolve("notes/a.md").has_value(), "a normal path resolves");
        CHECK(sb.write_file("notes/a.md", "hello").ok && sb.read_file("notes/a.md").data == "hello", "write then read");
        const std::string wrote_secret = "key sk-ant-" "api03-ZZZZZZZZZZZZZZZZ end";
        CHECK(sb.write_file("notes/s.md", wrote_secret).ok && sb.read_file("notes/s.md").data.find("sk-ant") == std::string::npos, "secrets are redacted before a file is written");
        CHECK(!sb.write_file("big.md", std::string(ai::kMaxFileBytes + 1, 'a')).ok, "oversize write is refused");
        CHECK(sb.list_dir("notes").data.find("a.md") != std::string::npos && sb.list_dir("").data.find(".ai") == std::string::npos, "list works and hides .ai");
        // symlink out of the sandbox
        fs::create_directory_symlink(outside, root / "ai-sandbox" / "docs" / "link", ec);
        if (!ec) {
            CHECK(!sb.write_file("docs/link/evil.md", "x").ok && !fs::exists(outside / "evil.md"), "symlink out of the sandbox is refused");
            CHECK(!sb.resolve("docs/link").has_value(), "symlink target outside is not resolved");
        }
        // move, mkdir, undo
        CHECK(sb.move_file("notes/a.md", "docs/a.md").ok && !fs::exists(root / "ai-sandbox" / "notes" / "a.md"), "move works");
        CHECK(!sb.move_file("docs/a.md", "../escape.md").ok, "move out is refused");
        CHECK(sb.undo_last().ok && fs::exists(root / "ai-sandbox" / "notes" / "a.md"), "undo restores a move");
        CHECK(sb.write_file("notes/a.md", "second").ok && sb.undo_last().ok && sb.read_file("notes/a.md").data == "hello", "undo restores the previous file content");
        CHECK(sb.write_file("notes/new.md", "n").ok && sb.undo_last().ok && !fs::exists(root / "ai-sandbox" / "notes" / "new.md"), "undo removes a new file");
        CHECK(sb.make_dir("docs/sub").ok && sb.undo_last().ok && !fs::exists(root / "ai-sandbox" / "docs" / "sub"), "undo removes a new folder");
        // no secret reached any file under the sandbox
        bool leaked = false;
        for (auto& e : fs::recursive_directory_iterator(root / "ai-sandbox", ec)) {
            if (!e.is_regular_file()) continue;
            std::ifstream in(e.path(), std::ios::binary);
            std::stringstream b;
            b << in.rdbuf();
            if (b.str().find("sk-ant-api03") != std::string::npos) leaked = true;
        }
        CHECK(!leaked, "no sandbox file contains a secret");
        CHECK(sb.clear() && fs::exists(root / "ai-sandbox" / "claude.md") && !fs::exists(root / "ai-sandbox" / "notes" / "a.md"), "clear keeps only the default layout");
        fs::remove_all(root, ec);
        fs::remove_all(outside, ec);
    }
    return 0;
}

namespace {
struct FakeKeyring final : horeyeus::passkeys::OsSecretStore {
    std::map<std::string, horeyeus::passkeys::Bytes> m;
    std::string provider() const override { return "fake"; }
    bool available() override { return true; }
    bool store(const std::string& id, const horeyeus::passkeys::Bytes& s) override { m[id] = s; return true; }
    bool load(const std::string& id, horeyeus::passkeys::Bytes& s) override {
        auto it = m.find(id);
        if (it == m.end()) return false;
        s = it->second;
        return true;
    }
};
}  // namespace

static int run_ai_net_tests() {
    namespace ai = horeyeus::ai;
    std::error_code ec;
    const fs::path base = horeyeus::platform::temp_root_dir() / ("horeyeus-ai-net-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
    fs::create_directories(base, ec);
    // ---- request and reply shapes
    {
        ai::ToolDef t{"read_file", "d", ai::schema_obj({{"path", "p"}})};
        ai::Turn u;
        u.text = "hi";
        const std::string byok = ai::build_anthropic_body("sys", {u}, {t}, false);
        CHECK(byok.find("\"model\":\"claude-sonnet-5-5\"") != std::string::npos && byok.find("\"effort\":\"medium\"") != std::string::npos &&
                  byok.find("output_config") != std::string::npos,
              "BYOK request pins Sonnet 5.5 at medium effort");
        const std::string gw = ai::build_anthropic_body("sys", {u}, {t}, true);
        CHECK(gw.find("\"model\"") == std::string::npos && gw.find("output_config") == std::string::npos,
              "gateway request leaves model and effort to the server");
        ai::Turn a;
        a.role = ai::Turn::Role::Assistant;
        a.calls = {{"id1", "read_file", ai::Json::object()}, {"id2", "list_dir", ai::Json::object()}};
        ai::Turn r1, r2;
        r1.role = r2.role = ai::Turn::Role::ToolResult;
        r1.call_id = "id1"; r2.call_id = "id2";
        const std::string multi = ai::build_anthropic_body("s", {u, a, r1, r2}, {}, true);
        std::size_t users = 0;
        for (std::size_t p = 0; (p = multi.find("\"role\":\"user\"", p)) != std::string::npos; ++p) ++users;
        CHECK(users == 2, "tool results of one assistant turn share one user message");
    }
    {
        ai::HttpResult ok;
        ok.status = 200;
        ok.body = R"({"content":[{"type":"text","text":"hello"},{"type":"tool_use","id":"t1","name":"read_file","input":{"path":"a.md"}}],"stop_reason":"tool_use"})";
        ok.headers = {{"x-hyai-5h-cap", "500000"}, {"x-hyai-5h-used", "1000"}, {"x-hyai-week-cap", "1500000"}};
        const ai::Reply r = ai::parse_anthropic_reply(ok);
        CHECK(r.ok && r.text == "hello" && r.calls.size() == 1 && r.calls[0].args.get_string("path") == "a.md", "text and tool_use are parsed");
        CHECK(r.quota.known && r.quota.cap_5h == 500000 && r.quota.used_5h == 1000, "quota headers are parsed");
        ai::HttpResult cap;
        cap.status = 429;
        cap.body = R"({"error":"cap","window":"week","reset":1800000000})";
        const ai::Reply c = ai::parse_anthropic_reply(cap);
        CHECK(!c.ok && c.cap_hit && c.cap_window == "week" && c.cap_reset == 1800000000, "a cap answer is recognised");
        ai::HttpResult bad;
        bad.status = 401;
        bad.body = "invalid x-api-key sk-ant-" "api03-LEAKEDLEAKEDLEAKED";
        CHECK(ai::parse_anthropic_reply(bad).error.find("sk-ant") == std::string::npos, "an auth error never echoes the response body");
        ai::HttpResult broke;
        broke.status = 400;
        broke.body = R"({"type":"error","error":{"type":"invalid_request_error","message":"Your credit balance is too low to access the Anthropic API."}})";
        CHECK(ai::parse_anthropic_reply(broke).error.find("no API credit") != std::string::npos, "an empty Anthropic balance is explained");
        CHECK(ai::parse_anthropic_reply(broke, true).error == "AI service error 400.", "a subscriber is never told to buy Anthropic credit");
        broke.body = R"({"type":"error","error":{"type":"invalid_request_error","message":"max_tokens: too large"}})";
        CHECK(ai::parse_anthropic_reply(broke).error == "AI service error 400: max_tokens: too large", "a refused request shows Anthropic's reason");
        broke.body = "{\"error\":{\"message\":\"bad sk-ant-" "api03-LEAKED\"}}";
        CHECK(ai::parse_anthropic_reply(broke).error == "AI service error 400.", "a reason that holds a key is dropped");
        std::string seen_header;
        ai::HttpFn spy = [&](const ai::HttpRequest& q) { for (auto& h : q.headers) if (h.rfind("x-api-key:", 0) == 0 || h.rfind("authorization:", 0) == 0) seen_header = h; ai::HttpResult x; x.status = 200; x.body = ok.body; return x; };
        ai::call_anthropic(spy, "KEY12345678", false, "", "{}");
        CHECK(seen_header == "x-api-key: KEY12345678", "BYOK key goes in the x-api-key header");
        ai::call_anthropic(spy, "hya" "_TOKEN12345678", true, "https://horeyeus.com", "{}");
        CHECK(seen_header == "authorization: Bearer hya" "_TOKEN12345678", "gateway token goes in the authorization header");
        ai::HttpResult limited; limited.status = 429; limited.body = "{\"error\":{\"type\":\"rate_limit_error\",\"message\":\"This request would exceed your account's rate limit.\"}}";
        CHECK(ai::parse_anthropic_reply(limited).error.find("exceed your account's rate limit") != std::string::npos, "a 429 from Anthropic shows Anthropic's reason");
        CHECK(ai::parse_anthropic_reply(limited, true).error == "Rate limited. Try again in a minute.", "a 429 from the gateway keeps the plain message");
        limited.body = "";
        CHECK(ai::parse_anthropic_reply(limited).error == "Rate limited. Try again in a minute.", "a 429 without a reason keeps the plain message");
        // An OAuth access token (sk-ant-oat...) is not an API key: the API takes it only as a Bearer token.
        std::vector<std::string> seen_all;
        ai::HttpFn spy_all = [&](const ai::HttpRequest& q) { seen_all = q.headers; ai::HttpResult x; x.status = 200; x.body = ok.body; return x; };
        const std::string oat = "sk-ant-" "oat01-OAUTHTOKENOAUTHTOKEN";
        ai::call_anthropic(spy_all, oat, false, "", "{}");
        auto has_header = [&](const std::string& h) { return std::find(seen_all.begin(), seen_all.end(), h) != seen_all.end(); };
        bool sent_x_api_key = false;
        for (auto& h : seen_all) if (h.rfind("x-api-key:", 0) == 0) sent_x_api_key = true;
        CHECK(ai::is_oauth_token(oat) && !ai::is_oauth_token("sk-ant-" "api03-KEYKEYKEYKEY") && !ai::is_oauth_token("hya" "_TOKEN12345678"), "only sk-ant-oat tokens count as OAuth tokens");
        CHECK(has_header("authorization: Bearer " + oat) && !sent_x_api_key, "BYOK OAuth token goes in the authorization header, not x-api-key");
        CHECK(has_header("anthropic-beta: oauth-2025-04-20"), "BYOK OAuth token request carries the oauth beta header");
        ai::call_anthropic(spy_all, "sk-ant-" "api03-KEYKEYKEYKEY", false, "", "{}");
        CHECK(has_header("x-api-key: sk-ant-" "api03-KEYKEYKEYKEY") && !has_header("anthropic-beta: oauth-2025-04-20"), "an API key still goes in x-api-key without the oauth header");
        ai::HttpResult rejected; rejected.status = 401; rejected.body = "{\"error\":{\"type\":\"authentication_error\",\"message\":\"OAuth token has expired\"}}";
        ai::HttpFn spy_401 = [&](const ai::HttpRequest&) { return rejected; };
        CHECK(ai::call_anthropic(spy_401, oat, false, "", "{}").error.find("OAuth token") != std::string::npos, "a rejected OAuth token says the token expired or was refused");
        CHECK(ai::call_anthropic(spy_401, "sk-ant-" "api03-KEYKEYKEYKEY", false, "", "{}").error == "Not signed in, or the key was rejected.", "a rejected API key keeps its message");
    }
    // ---- Ollama
    {
        ai::HttpResult n;
        n.status = 200;
        n.body = R"({"message":{"role":"assistant","content":"","tool_calls":[{"function":{"name":"list_dir","arguments":{"path":"notes"}}}]}})";
        const ai::Reply r = ai::parse_ollama_reply(n);
        CHECK(r.ok && r.calls.size() == 1 && r.calls[0].name == "list_dir" && r.calls[0].args.get_string("path") == "notes", "native Ollama tool call is parsed");
        ai::HttpResult t;
        t.status = 200;
        t.body = R"({"message":{"role":"assistant","content":"```tool\n{\"name\":\"read_file\",\"args\":{\"path\":\"a.md\"}}\n```"}})";
        const ai::Reply r2 = ai::parse_ollama_reply(t);
        CHECK(r2.ok && r2.calls.size() == 1 && r2.calls[0].name == "read_file" && r2.text.empty(), "text-format tool call is accepted for models without tool support");
        ai::HttpResult j3;
        j3.status = 200;
        j3.body = R"({"message":{"role":"assistant","content":"```json\n{\"name\": \"write_file\", \"arguments\": {\"path\": \"a.md\", \"content\": \"x\"}}\n```"}})";
        const ai::Reply r3 = ai::parse_ollama_reply(j3);
        CHECK(r3.calls.size() == 1 && r3.calls[0].args.get_string("path") == "a.md", "a json-fenced call with 'arguments' is accepted");
        ai::HttpResult j4;
        j4.status = 200;
        j4.body = R"({"message":{"role":"assistant","content":"Here is data:\n```json\n{\"name\": \"Bob\", \"age\": 3}\n```"}})";
        CHECK(ai::parse_ollama_reply(j4).calls.empty(), "ordinary JSON in an answer is not taken for a tool call");
        ai::HttpResult down;
        CHECK(ai::parse_ollama_reply(down).error.find("not running") != std::string::npos, "Ollama not running gives a clear error");
        ai::ToolDef td{"read_file", "d", ai::schema_obj({{"path", "p"}})};
        ai::Turn u;
        u.text = "hi";
        const std::string body = ai::build_ollama_body("qwen2.5:7b", "sys", {u}, {td}, 10);
        CHECK(body.find("\"keep_alive\":\"10m\"") != std::string::npos && body.find("\"stream\":false") != std::string::npos, "chat body sets keep_alive and no streaming");
        ai::HttpFn tags = [](const ai::HttpRequest&) { ai::HttpResult x; x.status = 200; x.body = R"({"models":[{"name":"qwen2.5:7b"},{"name":"llama3:latest"}]})"; return x; };
        const ai::OllamaStatus st = ai::ollama_status(tags);
        CHECK(st.running && ai::ollama_has_model(st, "qwen2.5:7b") && ai::ollama_has_model(st, "llama3") && !ai::ollama_has_model(st, "qwen2.5:14b"), "model list detection");
        ai::HttpFn none = [](const ai::HttpRequest&) { return ai::HttpResult{}; };
        CHECK(!ai::ollama_status(none).running, "no Ollama means not running");
        // streaming pull with progress and cancel
        ai::HttpFn pull = [](const ai::HttpRequest& q) {
            const std::string chunks = "{\"status\":\"pulling\",\"total\":100,\"completed\":25}\n{\"status\":\"pulling\",\"total\":100,\"completed\":100}\n{\"status\":\"success\"}\n";
            if (q.on_data) q.on_data(chunks.data(), 40), q.on_data(chunks.data() + 40, chunks.size() - 40);
            ai::HttpResult x;
            x.status = 200;
            return x;
        };
        std::vector<int> pct;
        std::string err;
        CHECK(ai::ollama_pull(pull, "m", [&](int p, const std::string&) { pct.push_back(p); return true; }, err) && pct.size() == 3 && pct[0] == 25 && pct[1] == 100,
              "pull reports progress across split chunks and ends on success");
        CHECK(!ai::ollama_pull(pull, "m", [](int, const std::string&) { return false; }, err), "pull can be cancelled");
        ai::HttpFn perr = [](const ai::HttpRequest& q) { const std::string c = "{\"error\":\"pull model manifest: file does not exist\"}\n"; if (q.on_data) q.on_data(c.data(), c.size()); ai::HttpResult x; x.status = 200; return x; };
        CHECK(!ai::ollama_pull(perr, "nope", [](int, const std::string&) { return true; }, err) && err.find("does not exist") != std::string::npos, "pull error text is passed on");
    }
    // ---- web safety
    {
        for (const char* bad : {"http://localhost/", "http://127.0.0.1/", "http://10.0.0.5/x", "http://192.168.1.1/", "http://172.20.0.1/", "http://169.254.169.254/latest",
                                "http://2130706433/", "http://0x7f.1/", "http://[::1]/", "http://user@example.com/", "http://example.com:8080/", "ftp://example.com/",
                                "http://intranet/", "http://printer.local/", "file:///etc/passwd", "perow://settings/", "http://100.64.0.1/"})
            CHECK(!ai::is_public_http_url(bad, false), std::string("address refused: ") + bad);
        CHECK(ai::is_public_http_url("https://example.com/a?b=1", false) && ai::is_public_http_url("http://93.184.216.34/", false), "public addresses pass");
        CHECK(ai::html_to_text("<html><script>evil()</script><p>Hi &amp; <b>there</b></p><style>x{}</style></html>", 100) == "Hi & there ", "html is reduced to text");
        const std::string ddg = "<a rel=\"nofollow\" class=\"result__a\" href=\"//duckduckgo.com/l/?uddg=https%3A%2F%2Fexample.org%2Fp&amp;rut=1\">Example <b>Org</b></a>"
                                "<a class=\"result__a\" href=\"//duckduckgo.com/l/?uddg=http%3A%2F%2F127.0.0.1%2Fx\">Local</a>";
        const std::string found = ai::parse_search_results(ddg, 5);
        CHECK(found.find("https://example.org/p") != std::string::npos && found.find("127.0.0.1") == std::string::npos, "search results parsed and private links dropped");
    }
    // ---- agent loop, tools and secrets
    {
        ai::Sandbox sb(base / "ai-sandbox");
        sb.ensure_layout();
        int fetches = 0;
        ai::ToolEnv env;
        env.tor = true; // skips DNS in tests
        env.today = "2026-12-20";
        env.now_hm = "10:00";
        env.http = [&](const ai::HttpRequest& q) {
            ++fetches;
            ai::HttpResult x;
            if (q.url == "https://example.com/r") { x.status = 302; x.headers["location"] = "http://127.0.0.1/admin"; return x; }
            x.status = 200;
            x.body = "<p>page text</p>";
            return x;
        };
        std::vector<ai::Turn> history;
        int calls = 0;
        std::string seen_user;
        ai::ChatFn chat = [&](const std::string&, const std::vector<ai::Turn>& h, const std::vector<ai::ToolDef>& tools) {
            ai::Reply r;
            r.ok = true;
            if (calls++ == 0) {
                for (const auto& t : h) if (t.role == ai::Turn::Role::User) seen_user = t.text;
                ai::ToolCall w;
                w.id = "c1"; w.name = "write_file";
                w.args.set("path", "research/x.md").set("content", "found sk-ant-" "api03-SECRETSECRETSECRET");
                ai::ToolCall f;
                f.id = "c2"; f.name = "fetch_url";
                f.args.set("url", "https://example.com/r");
                ai::ToolCall e;
                e.id = "c3"; e.name = "read_file";
                e.args.set("path", "../outside");
                ai::ToolCall n;
                n.id = "c4"; n.name = "save_note";
                n.args.set("title", "T").set("text", "body").set("source_url", "https://example.com");
                r.calls = {w, f, e, n};
                return r;
            }
            r.text = "done";
            (void)tools;
            return r;
        };
        const ai::RunResult rr = ai::run_task(chat, sb, env, history, "please use my key sk-ant-" "api03-USERPASTEDKEYKEY now", false, "", nullptr);
        CHECK(rr.ok && rr.text == "done" && rr.files_written.size() == 2, "the tool loop finishes with the files it wrote");
        CHECK(seen_user.find("sk-ant") == std::string::npos, "a key pasted into the chat never reaches the model");
        CHECK(sb.read_file("research/x.md").data.find("sk-ant") == std::string::npos, "model-written file is redacted");
        CHECK(sb.read_file("notes/2026-12-20.md").data.find("Source: https://example.com") != std::string::npos, "save_note writes the dated note with its source");
        bool tool_err_seen = false, ssrf_seen = false, hist_secret = false;
        for (const auto& t : history) {
            if (t.role == ai::Turn::Role::ToolResult && t.text.find("error: path not allowed") != std::string::npos) tool_err_seen = true;
            if (t.role == ai::Turn::Role::ToolResult && t.call_name == "fetch_url" && t.text.find("address not allowed") != std::string::npos) ssrf_seen = true;
            if (t.text.find("sk-ant") != std::string::npos) hist_secret = true;
        }
        CHECK(tool_err_seen, "a path escape through a tool call is refused");
        CHECK(ssrf_seen, "a redirect to a private address is refused");
        CHECK(!hist_secret, "chat history holds no secret");
        // page budget
        env.pages_left = 0;
        ai::ToolCall f;
        f.name = "fetch_url";
        f.args.set("url", "https://example.com/ok");
        CHECK(ai::run_tool(env, f).find("limit") != std::string::npos, "page budget stops fetches");
        // cancel
        std::atomic<bool> cancel{true};
        std::vector<ai::Turn> h2;
        CHECK(ai::run_task(chat, sb, env, h2, "x", false, "", &cancel).cancelled, "a task can be cancelled");
    }
#if defined(__linux__)
    {
        horeyeus::passkeys::OpenSslCryptoBackend crypto;
        const fs::path dir = base / "secrets";
        ai::SecretStore file_only(crypto, nullptr, dir);
        CHECK(!file_only.has("byok_key"), "no secret stored yet");
        const std::string key = "sk-ant-" "api03-FILEFALLBACKKEY0000";
        CHECK(file_only.set("byok_key", key) && file_only.has("byok_key"), "secret is stored in the file fallback");
        std::string got;
        CHECK(file_only.get("byok_key", got) && got == key, "secret reads back");
        std::ifstream in(file_only.data_path(), std::ios::binary);
        std::stringstream raw;
        raw << in.rdbuf();
        CHECK(raw.str().find("FILEFALLBACK") == std::string::npos, "the secret file holds no plaintext");
        CHECK(file_only.set("gateway_token", "hya" "_abcdef0123456789") && file_only.has("byok_key"), "a second secret does not replace the first");
        CHECK(file_only.remove("byok_key") && !file_only.has("byok_key") && file_only.has("gateway_token"), "remove deletes one secret only");
        CHECK(!file_only.set("Bad Name", "x") && !file_only.set("byok_key", ""), "bad names and empty values are refused");
        std::error_code pec;
        CHECK((fs::status(file_only.key_path(), pec).permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none, "the key file is private (0600)");
        // tampering is detected
        {
            std::fstream f(file_only.data_path(), std::ios::in | std::ios::out | std::ios::binary);
            f.seekg(25);
            const char old = static_cast<char>(f.get());  // random ciphertext: flip a bit, a fixed byte could equal it
            f.seekp(25);
            f.put(static_cast<char>(old ^ 0x01));
        }
        ai::SecretStore again(crypto, nullptr, dir);
        std::string t;
        CHECK(!again.get("gateway_token", t), "a tampered secret file is rejected");
        // keyring path
        FakeKeyring kr;
        ai::SecretStore with_kr(crypto, &kr, base / "secrets2");
        CHECK(with_kr.set("gateway_token", "hya" "_keyring0123456789") && !fs::exists(with_kr.data_path()) && with_kr.has("gateway_token"), "with a keyring nothing is written to a file");
        CHECK(with_kr.remove("gateway_token") && !with_kr.has("gateway_token"), "removing a keyring secret works");
    }
#endif
    fs::remove_all(base, ec);
    return 0;
}

#if defined(__linux__)
#include <sys/wait.h>
#include <unistd.h>
#endif

static int run_debug_log_tests() {
    namespace dl = horeyeus::debuglog;
    namespace ai = horeyeus::ai;
    std::error_code ec;
    const fs::path dir = horeyeus::platform::temp_root_dir() / ("horeyeus-dbg-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
    fs::create_directories(dir, ec);
    auto& log = dl::DebugLog::instance();
    long long fake_now = 1000;
    const std::string home = "/home/someone";
    // off by default: nothing is kept, no trigger
    log.configure(false, dir.string(), home, "9.9.9", "linux", [&] { return fake_now; });
    log.log("ai", "should vanish");
    CHECK(log.line_count() == 0 && !log.install_crash_trigger() && !log.may_upload(), "with the setting off nothing is logged and no trigger is installed");
    {
        horeyeus::UserConfig c;
        CHECK(!c.debug_logs_enabled, "debug logs default to off");
    }
    log.configure(true, dir.string(), home, "9.9.9", "linux", [&] { return fake_now; });
    log.log("ai", "failed with key sk-ant-" "api03-DEBUGKEYDEBUGKEY in /home/someone/.config/x");
    log.log("net", std::string(1000, 'x'));
    log.log("ui", "line1\nline2\x01");
    const std::string snap = log.snapshot("local");
    CHECK(snap.find("sk-ant") == std::string::npos && snap.find("/home/someone") == std::string::npos && snap.find("~/.config/x") != std::string::npos,
          "log lines are redacted and the home folder is masked");
    CHECK(snap.find("app 9.9.9 os linux ai_mode local") == 0, "snapshot starts with version, OS and AI mode");
    CHECK(snap.find(std::string(400, 'x')) == std::string::npos && snap.find("line1 line2") != std::string::npos, "long lines are cut and control characters removed");
    for (int i = 0; i < 600; ++i) log.log("spam", "n" + std::to_string(i));
    CHECK(log.line_count() == dl::kMaxLines && log.snapshot("off").find("n599") != std::string::npos && log.snapshot("off").find("n100\n") == std::string::npos, "ring buffer keeps the newest lines");
    // upload gating
    int posts = 0;
    std::string last_body, last_url;
    ai::HttpFn http = [&](const ai::HttpRequest& r) { ++posts; last_body = r.body; last_url = r.url; ai::HttpResult x; x.status = 200; return x; };
    CHECK(log.upload(http, "https://horeyeus.com", "error", "sub", false) && posts == 1 && last_url == "https://horeyeus.com/api/debuglog", "an error event uploads to /api/debuglog");
    CHECK(!log.upload(http, "https://horeyeus.com", "error", "sub", false) && posts == 1, "a second automatic upload inside 10 minutes is held back");
    CHECK(log.upload(http, "https://horeyeus.com", "manual", "sub", true) && posts == 2, "Send now skips the gap");
    fake_now += dl::kMinUploadGapSec + 1;
    CHECK(log.upload(http, "https://horeyeus.com", "error", "sub", false) && posts == 3, "automatic uploads resume after the gap");
    CHECK(last_body.size() <= dl::kMaxUploadBytes + 512 && last_body.find("sk-ant") == std::string::npos && last_body.find("\"reason\":\"error\"") != std::string::npos, "upload body is capped and secret-free");
    ai::HttpFn failing = [&](const ai::HttpRequest&) { ai::HttpResult x; x.status = 500; return x; };
    fake_now += dl::kMinUploadGapSec + 1;
    CHECK(!log.upload(failing, "https://horeyeus.com", "error", "sub", false) && log.may_upload(), "a failed upload does not start the rate gap");
    log.configure(false, dir.string(), home, "9.9.9", "linux");
    CHECK(!log.upload(http, "https://horeyeus.com", "manual", "off", true) && posts == 3, "turning the setting off stops uploads");
#if defined(__linux__)
    // crash trigger: a child process logs, installs the trigger and crashes
    {
        const pid_t pid = fork();
        if (pid == 0) {
            log.configure(true, dir.string(), home, "9.9.9", "linux");
            log.log("ai", "before crash");
            log.install_crash_trigger();
            ::raise(SIGSEGV);
            _exit(0);
        }
        int status = 0;
        waitpid(pid, &status, 0);
        CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV, "the child still dies from the original signal");
        CHECK(fs::exists(dir / "debug-crash.log"), "the crash trigger wrote a crash file");
        log.configure(true, dir.string(), home, "9.9.9", "linux");
        CHECK(log.collect_previous_crash() && !fs::exists(dir / "debug-crash.log") && log.snapshot("off").find("before crash") != std::string::npos,
              "the next start collects and removes the crash file");
    }
#endif
    log.configure(false, dir.string(), home, "9.9.9", "linux");
    fs::remove_all(dir, ec);
    return 0;
}
