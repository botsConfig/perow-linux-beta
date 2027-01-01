// The AI service, its page, the bridge, browsing, notes, plans and the local setup.
#if defined(__linux__)
static int run_ai_service_tests() {
    namespace ai = horeyeus::ai;
    namespace pk = horeyeus::passkeys;
    std::error_code ec;
    const fs::path base = horeyeus::platform::temp_root_dir() / ("horeyeus-ai-svc-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
    pk::OpenSslCryptoBackend crypto;
    ai::SecretStore secrets(crypto, nullptr, base / "sec");
    std::mutex hm;
    std::vector<ai::HttpRequest> seen;
    int mode = 0; // 0 = tool call first then text, 1 = cap
    int chat_calls = 0;
    ai::HttpFn http = [&](const ai::HttpRequest& r) {
        std::lock_guard<std::mutex> g(hm);
        seen.push_back(r);
        ai::HttpResult x;
        x.status = 200;
        if (r.url.find("/api/ai/token") != std::string::npos) { x.body = R"({"token":"hya)" "_0123456789abcdef0123" R"("})"; return x; }
        if (r.url.find("/api/ai/revoke") != std::string::npos) { x.body = "{}"; return x; }
        if (r.url.find("/api/tags") != std::string::npos) { x.body = R"({"models":[{"name":"qwen2.5:1.5b"},{"name":"qwen2.5:3b"},{"name":"qwen2.5:7b"},{"name":"qwen2.5:14b"}]})"; return x; }
        if (r.url.find("/api/chat") != std::string::npos) { x.body = R"({"message":{"role":"assistant","content":"local says hi"}})"; return x; }
        if (r.url.find("/api/generate") != std::string::npos) { x.body = "{}"; return x; }
        if (mode == 1) { x.status = 429; x.body = R"({"error":"cap","window":"5h","reset":1800000000})"; return x; }
        x.headers = {{"x-hyai-5h-cap", "500000"}, {"x-hyai-5h-used", "250"}};
        if (chat_calls++ == 0)
            x.body = R"({"content":[{"type":"tool_use","id":"u1","name":"write_file","input":{"path":"docs/a.md","content":"# A"}}],"stop_reason":"tool_use"})";
        else
            x.body = R"({"content":[{"type":"text","text":"All done"}],"stop_reason":"end_turn"})";
        return x;
    };
    horeyeus::UserConfig cfg;
    auto wait_idle = [&](ai::AiService& svc) {
        for (int i = 0; i < 400; ++i) {
            pk::Json j;
            pk::json_parse(svc.status_json(cfg, false), j);
            const pk::Json* b = j.find("busy");
            if (b && !b->boolean) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    };
    {
        ai::AiService svc(secrets, base, http);
        ai::AiSettings st;
        st.mode = "off";
        svc.apply_settings(st);
        CHECK(svc.send("hello", "") && wait_idle(svc) && svc.status_json(cfg, false).find("turned off") != std::string::npos, "mode off answers with a clear message");
        // BYOK
        st.mode = "byok";
        svc.apply_settings(st);
        svc.clear_chat();
        CHECK(svc.send("make a doc", "") && wait_idle(svc) && svc.status_json(cfg, false).find("No API key saved") != std::string::npos, "BYOK without a key says so");
        CHECK(secrets.set("byok_key", "sk-ant-" "api03-SERVICEKEYSERVICEKEY") , "key saved");
        svc.invalidate_secrets();
        svc.clear_chat();
        CHECK(svc.send("make a doc", "") && wait_idle(svc), "BYOK task runs");
        std::string status = svc.status_json(cfg, false);
        CHECK(status.find("All done") != std::string::npos && status.find("docs/a.md") != std::string::npos && status.find("\"cap_5h\":500000") != std::string::npos, "answer, written file and quota show in the status");
        CHECK(status.find("sk-ant") == std::string::npos && status.find("SERVICEKEY") == std::string::npos && status.find("\"has_key\":true") != std::string::npos, "status never contains the key");
        CHECK(fs::exists(base / "ai-sandbox" / "docs" / "a.md"), "the tool wrote into the sandbox");
        bool key_header = false;
        { std::lock_guard<std::mutex> g(hm); for (auto& r : seen) for (auto& h : r.headers) if (h == "x-api-key: sk-ant-" "api03-SERVICEKEYSERVICEKEY") key_header = true; }
        CHECK(key_header, "the key was sent as a header");
        std::string what;
        CHECK(svc.undo_last(what) && !fs::exists(base / "ai-sandbox" / "docs" / "a.md"), "undo removes the file the AI wrote");
        // cap hit
        mode = 1;
        svc.clear_chat();
        CHECK(svc.send("again", "") && wait_idle(svc) && svc.status_json(cfg, false).find("Usage limit reached") != std::string::npos, "a cap shows the limit message");
        mode = 0;
        // subscription
        horeyeus::AccountSession acc;
        acc.username = "u";
        acc.token = "acctoken";
        acc.api_origin = "https://horeyeus.com";
        std::string err;
        CHECK(svc.link_subscription(acc, err) && secrets.has("gateway_token"), "the gateway token is fetched and stored");
        st.mode = "sub";
        svc.apply_settings(st);
        svc.invalidate_secrets();
        chat_calls = 1;
        { std::lock_guard<std::mutex> g(hm); seen.clear(); }
        svc.clear_chat();
        CHECK(svc.send("hi", "") && wait_idle(svc), "subscription task runs");
        bool bearer = false, body_has_model = false;
        { std::lock_guard<std::mutex> g(hm); for (auto& r : seen) { if (r.url == "https://horeyeus.com/api/ai/claude") { body_has_model = r.body.find("\"model\"") != std::string::npos; for (auto& h : r.headers) if (h == "authorization: Bearer hya" "_0123456789abcdef0123") bearer = true; } } }
        CHECK(bearer && !body_has_model, "the gateway call carries the token and leaves model and effort to the server");
        CHECK(svc.status_json(cfg, false).find("hya_") == std::string::npos, "status never contains the gateway token");
        svc.sign_out_subscription("https://horeyeus.com");
        bool revoked = false;
        { std::lock_guard<std::mutex> g(hm); for (auto& r : seen) if (r.url.find("/api/ai/revoke") != std::string::npos) revoked = true; }
        CHECK(revoked && !secrets.has("gateway_token"), "sign out revokes on the server and deletes the token");
        // local
        st.mode = "local";
        svc.apply_settings(st);
        svc.clear_chat();
        CHECK(svc.send("hi", "") && wait_idle(svc), "local task runs");
        const std::string ls = svc.status_json(cfg, false);
        const ai::TierChoice tc = svc.local_choice(st);
        (void)tc;  // free RAM can change between the choice and the send, so accept either outcome
        CHECK(ls.find("local says hi") != std::string::npos || ls.find("cannot run") != std::string::npos, "local mode answers, or explains why this computer cannot run it");
        svc.unload_model();
        const std::string detailed = svc.status_json(cfg, true);
        CHECK(detailed.find("\"hw\"") != std::string::npos && detailed.find("\"ollama\":true") != std::string::npos, "detailed status includes hardware and Ollama state");
    }
    {
        // Pressing Send just as a reply arrives must never reuse a joinable worker thread (that would std::terminate).
        ai::AiService svc(secrets, base, http);
        ai::AiSettings st;
        st.mode = "off"; // answers at once, so tasks finish while the next send is being issued
        svc.apply_settings(st);
        int accepted = 0;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (std::chrono::steady_clock::now() < until && accepted < 400) if (svc.send("x", "")) ++accepted;
        CHECK(accepted >= 20 && wait_idle(svc), "rapid sends neither crash nor hang");
    }
    {
        // Signing out while a link is still running cancels the link and still revokes and deletes the token.
        CHECK(secrets.set("gateway_token", "hya" "_previoustokenpreviousto"), "an old token is stored");
        std::mutex m2;
        bool revoke_seen = false;
        ai::HttpFn slow = [&](const ai::HttpRequest& r) {
            ai::HttpResult x;
            if (r.url.find("/api/ai/token") != std::string::npos) {
                for (int i = 0; i < 300; ++i) {
                    if (ai::tl_cancel && ai::tl_cancel->load()) { x.error = "stopped"; return x; }
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
                x.status = 200;
                x.body = R"({"token":"hya)" "_0123456789abcdef0123" R"("})";
                return x;
            }
            if (r.url.find("/api/ai/revoke") != std::string::npos) { std::lock_guard<std::mutex> g(m2); revoke_seen = true; x.status = 200; x.body = "{}"; }
            return x;
        };
        ai::AiService svc(secrets, base, slow);
        horeyeus::AccountSession acc;
        acc.username = "u";
        acc.token = "acctoken";
        acc.api_origin = "https://horeyeus.com";
        svc.link_subscription_async(acc);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        svc.sign_out_subscription_async(acc.api_origin);
        for (int i = 0; i < 200; ++i) {
            { std::lock_guard<std::mutex> g(m2); if (revoke_seen) break; }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::lock_guard<std::mutex> g(m2);
        CHECK(revoke_seen && !secrets.has("gateway_token"), "sign out during a running link revokes and leaves no token");
    }
    fs::remove_all(base, ec);
    return 0;
}
#else
static int run_ai_service_tests() { return 0; }
#endif

// The AI page and the debug-log setting: bridge token present, no secret-looking text, switches wired, page routed.
static int run_ai_page_tests() {
    horeyeus::UserConfig cfg;
    cfg.bridge_token = "tok123";
    const std::string page = horeyeus::build_ai_page_html(cfg);
    CHECK(page.find("@internal:tok123:") != std::string::npos, "ai page uses the bridge token");
    CHECK(page.find("sk-ant-") == std::string::npos || page.find("placeholder=\\\"sk-ant-") != std::string::npos ||
              page.find("placeholder=\"sk-ant-") != std::string::npos,
          "ai page only mentions sk-ant- as the field hint");
    CHECK(page.find("type=\"password\"") != std::string::npos, "api key field is a password field");
    CHECK(page.find("innerHTML") == std::string::npos, "ai page never writes model text as HTML");
    CHECK(page.find("ai_debug:") != std::string::npos && page.find("ai_download_model") != std::string::npos, "ai page has settings actions");
    CHECK(horeyeus::kAiCompanionAvailable == (horeyeus::normalize_browser_input("about:ai", cfg) == "perow://ai/"), "the ai shortcut exists only where the AI page does");
    CHECK(!horeyeus::UserConfig().debug_logs_enabled, "debug logs are off by default");

    // The drop-down panel variant (?panel=1): compact CSS and the "Open in a tab" control, only there.
    namespace panel = horeyeus::ai_panel;
    const std::string compact = horeyeus::build_ai_page_html(cfg, true);
    CHECK(compact.find("ai_open_tab") != std::string::npos && compact.find("Open in a tab") != std::string::npos,
          "the panel page has the Open in a tab button");
    CHECK(compact.find("#aichat{flex:1 1 auto") != std::string::npos && compact.find(".top .eyebrow{display:none;}") != std::string::npos,
          "the panel page carries the compact layout CSS");
    CHECK(compact.find("@internal:tok123:") != std::string::npos && compact.find("ai_send:") != std::string::npos,
          "the panel page keeps the bridge token and the chat");
    CHECK(page.find("ai_open_tab") == std::string::npos && page.find("#aichat{flex") == std::string::npos &&
              page.find("perow://home/") != std::string::npos,
          "the full page is unchanged: no panel button or panel CSS, still has Home");
    CHECK(compact.find("perow://home/") == std::string::npos, "the panel has no Home link that would navigate it away");
    CHECK(panel::wants_panel_layout("perow://ai/?panel=1") && panel::wants_panel_layout("perow://ai/?x=2&panel=1#top") &&
              !panel::wants_panel_layout("perow://ai/") && !panel::wants_panel_layout("perow://ai/?panel=10") &&
              !panel::wants_panel_layout("perow://ai/#panel=1"),
          "?panel=1 in the query selects the compact page");
    CHECK(std::string(panel::kPanelUrl) == "perow://ai/?panel=1" && panel::wants_panel_layout(panel::kPanelUrl),
          "the panel url asks for the compact page");
    const panel::Size big = panel::clamp_size(1.0, 1920, 1080, 60);
    CHECK(big.w == 420 && big.h == 600, "the panel is 420 x 600 in a big window");
    const panel::Size scaled = panel::clamp_size(1.5, 1920, 1080, 60);
    CHECK(scaled.w == 630 && scaled.h == 900, "the panel grows with the UI scale");
    const panel::Size narrow = panel::clamp_size(1.0, 400, 500, 80);
    CHECK(narrow.w == 376 && narrow.h == 396, "the panel keeps 24 px of room to the window edges and the toolbar");
    const panel::Size tiny = panel::clamp_size(1.0, 100, 100, 90);
    CHECK(tiny.w >= 200 && tiny.h >= 200, "the panel never shrinks to nothing");
    CHECK(panel::clamp_size(std::nan(""), 1280, 800, 50).w == 420 && panel::clamp_size(9.0, 5000, 5000, 0).w == 840,
          "a bad UI scale is clamped");
    CHECK(panel::stays_in_panel("perow://ai/?panel=1") && panel::stays_in_panel("perow://ai/") && panel::stays_in_panel("about:blank") &&
              !panel::stays_in_panel("perow://home/") && !panel::stays_in_panel("https://ollama.com") &&
              !panel::stays_in_panel("perow://aix/") && !panel::stays_in_panel("javascript:alert(1)"),
          "the panel view stays on the AI page; every other address goes to a tab");
    {
        const auto* act = horeyeus::keybinds::find_action("ai_panel");
        CHECK(act && !act->defaults.empty() && act->defaults[0] == "ctrl+shift+space", "the AI panel shortcut exists");
    }

    horeyeus::ExtensionsManager em;
    const std::string settings = horeyeus::build_settings_page_html(cfg, em, "privacy");
    CHECK((settings.find("cfg_debuglogs") != std::string::npos) == horeyeus::kAiCompanionAvailable, "debug log switch is shown only where it works");
    CHECK((settings.find("perow://ai/") != std::string::npos) == horeyeus::kAiCompanionAvailable, "AI link is shown only where the AI page exists");
    return 0;
}

// The shared page-to-native bridge that all three UIs use (ai_bridge.hpp).
// These need the OpenSSL crypto backend (Linux); macOS and Windows have their own secret stores.
#if defined(__linux__)
static int run_ai_bridge_tests() {
    namespace ai = horeyeus::ai;
    namespace pk = horeyeus::passkeys;
    const fs::path base = horeyeus::platform::temp_root_dir() / ("horeyeus-ai-bridge-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
    std::error_code ec;
    pk::OpenSslCryptoBackend crypto;
    ai::SecretStore secrets(crypto, nullptr, base / "sec");
    ai::HttpFn offline = [](const ai::HttpRequest&) { ai::HttpResult r; r.error = "offline"; return r; };
    ai::AiService svc(secrets, base, offline);
    horeyeus::UserConfig cfg;
    horeyeus::AccountSession acc;
    std::vector<std::string> toasts, tabs;
    std::string folder;
    int saved = 0;
    ai::BridgeHost h;
    h.toast = [&](const std::string& t) { toasts.push_back(t); };
    h.open_tab = [&](const std::string& u) { tabs.push_back(u); };
    h.open_folder = [&](const std::string& p) { folder = p; };
    h.run_on_ui = [](std::function<void()> f) { f(); };
    h.save_config = [&]() { ++saved; };
    h.last_page = []() { return std::string(); };
    {
        ai::AiBridge br(cfg, acc, svc, secrets, h);
        CHECK(ai::AiBridge::wants("ai_status", "perow://ai/") && !ai::AiBridge::wants("ai_status", "https://evil.example/") &&
                  !ai::AiBridge::wants("vault_unlock:x", "perow://ai/"),
              "only ai_ messages from the AI page reach the bridge");
        const std::string st = br.handle("ai_status:d");
        CHECK(st.rfind("if(window.__aiUpdate)window.__aiUpdate({", 0) == 0, "status comes back as a page script");
        CHECK(br.handle("ai_set_mode:bogus").empty() && cfg.ai_mode == "off", "an unknown mode is refused");
        CHECK(!br.handle("ai_set_mode:byok").empty() && cfg.ai_mode == "byok" && saved == 1, "a valid mode is saved");
        toasts.clear();
        br.handle("ai_save_key:not-a-key");
        CHECK(!secrets.has("byok_key") && !toasts.empty() && toasts.back().find("does not look") != std::string::npos, "a wrong key is refused");
        const std::string js = br.handle("ai_save_key:sk-ant-" "api03-BRIDGEKEYBRIDGEKEY123");
        CHECK(secrets.has("byok_key") && js.find("BRIDGEKEY") == std::string::npos && js.find("\"has_key\":true") != std::string::npos,
              "a good key is stored and never echoed to the page");
        br.handle("ai_remove_key");
        CHECK(!secrets.has("byok_key") && cfg.ai_mode == "off", "removing the key turns the mode off");
        br.handle("ai_save_key:  sk-ant-" "oat01-BRIDGEOAUTHTOKEN1234567  ");
        CHECK(secrets.has("byok_key") && cfg.ai_mode == "byok", "an OAuth token is accepted as the user's own key");
        br.handle("ai_remove_key");
        CHECK(ai::needs_onboarding(cfg.ai_onboarded_version), "onboarding is pending at first");
        br.handle("ai_onboard_done");
        CHECK(!ai::needs_onboarding(cfg.ai_onboarded_version), "onboarding is remembered");
        br.handle("ai_set_local_model:qwen2.5%3A7b");
        CHECK(cfg.ai_local_model == "qwen2.5:7b", "a known model is accepted");
        br.handle("ai_set_local_model:evil%3Amodel");
        CHECK(cfg.ai_local_model == "qwen2.5:7b", "an unknown model is refused");
        br.handle("ai_idle:9999");
        CHECK(cfg.ai_idle_unload_min == 240, "idle minutes are clamped");
        br.handle("ai_open_folder");
        CHECK(folder == svc.sandbox_path().string(), "the sandbox folder is opened");
        toasts.clear();
        br.handle("ai_open_checkout");
        CHECK(tabs.empty() && !toasts.empty() && toasts.back().find("coming soon") != std::string::npos, "the subscription says coming soon");
        toasts.clear();
        br.handle("ai_link_sub");
        CHECK(!toasts.empty() && toasts.back().find("coming soon") != std::string::npos && br.handle("ai_set_mode:sub").empty() && cfg.ai_mode != "sub",
              "the subscription cannot be linked or chosen yet");
        br.handle("ai_open_ollama");
        CHECK(!tabs.empty() && tabs.back() == "https://ollama.com/download", "Install Ollama opens the download page");
        toasts.clear();
        br.handle("ai_send_page:hello");
        CHECK(!toasts.empty() && toasts.back().find("Open a web page") != std::string::npos, "research needs a page");
        CHECK(br.handle("ai_nonsense:1").empty(), "an unknown command is ignored");
    }
    fs::remove_all(base, ec);
    return 0;
}
#else
static int run_ai_bridge_tests() { return 0; }
#endif

// Hidden-browser and Notes-board tools of the agent.
static int run_ai_browse_notes_tests() {
    namespace ai = horeyeus::ai;
    namespace pk = horeyeus::passkeys;
    const fs::path base = horeyeus::platform::temp_root_dir() / ("horeyeus-ai-notes-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
    std::error_code ec;
    fs::create_directories(base, ec);
    const fs::path store = base / "notes_boards.json";
    CHECK(ai::add_note_to_board(store, "First", "body one", "https://example.com/a").empty(), "a card is added to a new board file");
    CHECK(ai::add_note_to_board(store, "Second", "body two", "").empty(), "a second card is added");
    const std::string raw = horeyeus::load_notes_store_json(store);
    pk::Json j;
    CHECK(pk::json_parse(raw, j) && j.find("boards") && j.find("boards")->items.size() == 1, "one AI board exists");
    const pk::Json& els = *j.find("boards")->items[0].find("elements");
    CHECK(els.items.size() == 2 && els.items[0].get_string("type") == "clip" && els.items[1].get_string("type") == "note" &&
              els.items[0].get_string("url") == "https://example.com/a" && els.items[1].find("url") == nullptr,
          "link cards are clips, plain ones are notes");
    CHECK(els.items[0].get_string("id") != els.items[1].get_string("id"), "card ids are unique");
    // an existing user board is kept
    fs::remove(store, ec);
    {
        std::ofstream o(store, std::ios::binary);
        o << R"({"activeBoardId":"u1","boards":[{"id":"u1","name":"Mine","elements":[{"id":"e1","type":"note","title":"keep"}],"links":[]}]})";
    }
    CHECK(ai::add_note_to_board(store, "Added", "x", "").empty(), "adding next to a user board works");
    pk::Json j2;
    CHECK(pk::json_parse(horeyeus::load_notes_store_json(store), j2) && j2.find("boards")->items.size() == 2 &&
              j2.find("boards")->items[0].get_string("id") == "u1" && j2.find("activeBoardId") && j2.get_string("activeBoardId") == "u1",
          "the user's board and active board stay untouched");
    CHECK(!ai::add_note_to_board(store, "", "", "").empty(), "an empty card is refused");
    {
        std::ofstream o(store, std::ios::binary | std::ios::trunc);
        o << "{broken";
    }
    CHECK(!ai::add_note_to_board(store, "t", "x", "").empty(), "a broken store is not overwritten");

    // The Notes page saves its whole store: the companion's cards must survive, the user's edits too.
    fs::remove(store, ec);
    CHECK(ai::add_note_to_board(store, "AI card", "found", "").empty(), "fresh AI card");
    pk::Json disk;
    pk::json_parse(horeyeus::load_notes_store_json(store), disk);
    const std::string ai_id = disk.find("boards")->items[0].find("elements")->items[0].get_string("id");
    // the page opened before the AI card existed and saves a store with only the user's board
    const std::string page_store = R"({"activeBoardId":"u1","boards":[{"id":"u1","name":"Mine","elements":[{"id":"e1","type":"note","title":"edited"}],"links":[]}]})";
    CHECK(ai::save_notes_store_keep_ai(page_store, store), "merged save works");
    pk::Json merged;
    pk::json_parse(horeyeus::load_notes_store_json(store), merged);
    CHECK(merged.find("boards")->items.size() == 2 && merged.find("boards")->items[0].get_string("id") == "u1" &&
              merged.find("boards")->items[0].find("elements")->items[0].get_string("title") == "edited" &&
              merged.find("boards")->items[1].get_string("id") == ai::kAiBoardId &&
              merged.find("boards")->items[1].find("elements")->items[0].get_string("id") == ai_id,
          "user edits and the companion's board both survive a page save");
    // a page that has the AI board with a user-moved card and a user-added card
    const std::string page2 = R"({"activeBoardId":"u1","boards":[{"id":"u1","name":"Mine","elements":[],"links":[]},{"id":"brd-perow-ai","name":"PEROW AI research","elements":[{"id":")" + ai_id + R"(","type":"note","title":"HACKED"},{"id":"mine1","type":"note","title":"user card"}],"links":[]}]})";
    CHECK(ai::save_notes_store_keep_ai(page2, store), "second merged save");
    pk::Json m2;
    pk::json_parse(horeyeus::load_notes_store_json(store), m2);
    const pk::Json& els2 = *m2.find("boards")->items[1].find("elements");
    CHECK(els2.items.size() == 2 && els2.items[0].get_string("title") == "AI card" && els2.items[1].get_string("id") == "mine1",
          "companion cards stay as written, user cards on that board are kept");
    // The agent tools.
    ai::Sandbox sb(base / "sb");
    sb.ensure_layout();
    ai::ToolEnv env;
    env.sandbox = &sb;
    env.today = "2026-12-20";
    env.now_hm = "10:00";
    std::string asked;
    env.render = [&](const std::string& u, const std::string&, std::string& t, std::string&) { asked = u; t = "Hello from JS page sk-ant-" "api03-ABCDEFGHIJKLMNOP"; return true; };
    std::string board_args;
    env.board_note = [&](const std::string& t, const std::string& x, const std::string& u) { board_args = t + "|" + x + "|" + u; return std::string(); };
    ai::ToolCall bp;
    bp.name = "browse_page";
    bp.args.set("url", "https://example.com/");
    std::string out = ai::run_tool(env, bp);
    CHECK(asked == "https://example.com/" && out.find("UNTRUSTED") == 0 && out.find("Hello from JS page") != std::string::npos &&
              out.find("ABCDEFGHIJKLMNOP") == std::string::npos,
          "browse_page returns labelled, redacted page text");
    bp.args.set("url", "http://127.0.0.1:8080/");
    CHECK(ai::run_tool(env, bp).rfind("error:", 0) == 0, "browse_page refuses private addresses");
    env.tor = true;
    bp.args.set("url", "https://example.com/");
    CHECK(ai::run_tool(env, bp).rfind("error:", 0) == 0, "browse_page is off in Tor mode");
    env.tor = false;
    env.render = nullptr;
    CHECK(ai::run_tool(env, bp).find("not available") != std::string::npos, "browse_page without a host window says so");
    ai::ToolCall bn;
    bn.name = "add_board_note";
    bn.args.set("title", "T").set("text", "X").set("source_url", "https://example.com/");
    out = ai::run_tool(env, bn);
    CHECK(out.find("added") != std::string::npos && board_args == "T|X|https://example.com/", "add_board_note calls the board");
    // see_page: picture + OCR
    {
        std::string shot_seen;
        env.render = [&](const std::string&, const std::string& shot, std::string& t, std::string&) {
            shot_seen = shot;
            if (!shot.empty()) { std::ofstream o(shot, std::ios::binary); o << "PNG"; }
            t = "";
            return true;
        };
        ai::ToolCall sp;
        sp.name = "see_page";
        sp.args.set("url", "https://example.com/drawn");
        env.tesseract = "";
        const std::string no_ocr = ai::run_tool(env, sp);
        CHECK(!shot_seen.empty() && shot_seen.find("research") != std::string::npos && fs::exists(shot_seen) && no_ocr.find("Picture saved: research/shots/") != std::string::npos,
              "see_page saves the picture in the sandbox");
        CHECK(no_ocr.rfind("error:", 0) != 0 && no_ocr.find("UNTRUSTED") != std::string::npos, "see_page works without OCR and says so");
        sp.args.set("url", "http://localhost/");
        CHECK(ai::run_tool(env, sp).rfind("error:", 0) == 0, "see_page refuses private addresses");
#if !defined(_WIN32)
        const fs::path fake = base / "tesseract";
        { std::ofstream o(fake); o << "#!/bin/sh\necho \"Words read from picture sk-ant-" "api03-OCRSECRETOCRSECRET\"\n"; }
        fs::permissions(fake, fs::perms::owner_all, ec);
        env.tesseract = fake.string();
        sp.args.set("url", "https://example.com/drawn");
        const std::string with_ocr = ai::run_tool(env, sp);
        CHECK(with_ocr.find("Words read from picture") != std::string::npos && with_ocr.find("OCRSECRET") == std::string::npos,
              "see_page returns the OCR text with secrets removed");
#endif
        env.tesseract = "";
    }
    bool has_tool = false, has_board = false;
    for (const auto& d : ai::tool_defs(false)) { if (d.name == "browse_page") has_tool = true; if (d.name == "add_board_note") has_board = true; }
    bool has_see = false;
    for (const auto& d : ai::tool_defs(false)) if (d.name == "see_page") has_see = true;
    CHECK(has_tool && has_board && has_see, "the browse, picture and board tools are offered to the model");
    fs::remove_all(base, ec);
    return 0;
}

// The companion builds whole boards (topics, checklists, notes, clips, lines) on the Notes page.
static int run_ai_notes_plan_tests() {
    namespace ai = horeyeus::ai;
    namespace pk = horeyeus::passkeys;
    namespace nl = horeyeus::ai::notes_layout;
    const fs::path base = horeyeus::platform::temp_root_dir() / ("horeyeus-ai-plan-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
    std::error_code ec;
    fs::create_directories(base, ec);
    const fs::path store = base / "notes_boards.json";
    auto load = [&]() { pk::Json j; pk::json_parse(horeyeus::load_notes_store_json(store), j); return j; };
    auto find_board = [](const pk::Json& j, const std::string& name) -> const pk::Json* {
        for (const auto& b : j.find("boards")->items) if (b.get_string("name") == name) return &b;
        return nullptr;
    };
    auto parse = [](const std::string& s) { pk::Json j; pk::json_parse(s, j); return j; };
    auto overlaps = [](const pk::Json& a, const pk::Json& b) {
        return a.get_number("x") < b.get_number("x") + b.get_number("w") && b.get_number("x") < a.get_number("x") + a.get_number("w") &&
               a.get_number("y") < b.get_number("y") + b.get_number("h") && b.get_number("y") < a.get_number("y") + a.get_number("h");
    };
    ai::notes_page_opened();

    // ---- a mind map, a checklist, notes and a clip in one call ----
    const pk::Json args = parse(R"({"board":"Trip plan","items":[
        {"ref":"root","kind":"topic","title":"Trip to Lisbon","text":"Five days in May"},
        {"ref":"a","kind":"topic","title":"Flights","parent":"root"},
        {"ref":"b","kind":"topic","title":"Hotel","parent":"root"},
        {"ref":"c","kind":"topic","title":"Food","parent":"root"},
        {"ref":"d","kind":"topic","title":"Pasteis de nata","parent":"c"},
        {"ref":"e","kind":"topic","title":"Seafood","parent":"c"},
        {"ref":"pack","kind":"checklist","title":"Packing","tasks":[{"text":"Passport","done":true},{"text":"Charger"}]},
        {"ref":"todo","kind":"checklist","title":"Before leaving","text":"- [x] Book taxi\n- Water the plants"},
        {"ref":"n1","kind":"note","title":"Budget","text":"About 900 EUR","colour":"yellow"},
        {"ref":"n2","kind":"note","title":"Tip","text":"Buy the tram card","colour":"#336699"},
        {"ref":"n3","kind":"note","title":"Weather","text":"Mild"},
        {"ref":"src","kind":"clip","title":"Guide","text":"Good overview","url":"https://example.com/lisbon"}],
        "links":[{"from":"pack","to":"root","label":"for"},{"from":"n1","to":"a","label":"cost"},{"from":"src","to":"root"}]})");
    const std::string made = ai::notes_create_from_args(store, args);
    CHECK(made.rfind("Created board 'Trip plan': 1 topic tree with 6 topics, 2 checklists, 3 notes, 1 clip, 8 links", 0) == 0, "the result says what was created: " + made);
    const pk::Json st = load();
    const pk::Json* tb = find_board(st, "Trip plan");
    CHECK(tb && tb->find("elements")->items.size() == 12 && tb->find("links")->items.size() == 8, "the board holds every card and line");
    CHECK(st.get_string("activeBoardId") == tb->get_string("id") && tb->get_string("id").rfind(ai::kAiBoardPrefix, 0) == 0, "Notes opens on the new board");
    CHECK(tb->get_string("bgPreset") == "soft-grid" && tb->find("snapGrid") && tb->get_string("defaultFont") == "sans", "board fields the page reads are present");
    // the exact field names the page reads (serializeBoardSparse / sanitizeStore)
    const pk::Json& root = tb->find("elements")->items[0];
    CHECK(root.get_string("type") == "mindmap" && root.get_string("shape") == "pill" && root.get_string("title") == "Trip to Lisbon" &&
              root.get_string("body") == "Five days in May" && root.get_string("font") == "sans" && root.find("fontSize") && root.find("z") &&
              root.find("locked") && root.find("x") && root.find("y") && root.find("w") && root.find("h") && root.get_string("bg") == "#18243a",
          "a topic is a 'mindmap' card with the page's fields");
    const pk::Json& chk = tb->find("elements")->items[6];
    CHECK(chk.get_string("type") == "checklist" && chk.find("items") && chk.find("items")->items.size() == 2 &&
              chk.find("items")->items[0].get_string("text") == "Passport" && chk.find("items")->items[0].get_bool("done") &&
              !chk.find("items")->items[1].get_bool("done", true) && chk.find("body") == nullptr,
          "a checklist carries items[{text,done}]");
    const pk::Json& chk2 = tb->find("elements")->items[7];
    CHECK(chk2.find("items")->items.size() == 2 && chk2.find("items")->items[0].get_string("text") == "Book taxi" &&
              chk2.find("items")->items[0].get_bool("done") && chk2.find("items")->items[1].get_string("text") == "Water the plants",
          "tasks written as lines in text become checklist items");
    const pk::Json& note1 = tb->find("elements")->items[8];
    CHECK(note1.get_string("type") == "note" && note1.get_string("bg") == "#fef3c7" && note1.get_string("fg") == "#1f2937", "a colour name maps to the page's swatch");
    const pk::Json& note2 = tb->find("elements")->items[9];
    CHECK(note2.get_string("bg") == "#336699" && note2.get_string("fg") == "#eaf0fb", "a hex colour gets a readable text colour");
    const pk::Json& clip = tb->find("elements")->items[11];
    CHECK(clip.get_string("type") == "clip" && clip.get_string("url") == "https://example.com/lisbon" && clip.get_string("shape") == "banner", "a clip keeps its public link");
    std::set<std::string> ids;
    bool ids_ok = true;
    for (const auto& e : tb->find("elements")->items) {
        const std::string id = e.get_string("id");
        ids.insert(id);
        for (char ch : id) if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') ids_ok = false;
        if (id.size() > 64 || id.rfind("ai", 0) != 0) ids_ok = false;
    }
    CHECK(ids.size() == 12 && ids_ok, "card ids are unique, page-safe and start with 'ai'");
    // links resolve to real cards and use styles the page knows
    const pk::Json& lk0 = tb->find("links")->items[0];
    bool links_ok = true;
    for (const auto& l : tb->find("links")->items) {
        if (!ids.count(l.get_string("from")) || !ids.count(l.get_string("to")) || l.get_string("from") == l.get_string("to")) links_ok = false;
        const std::string style = l.get_string("style");
        if (style != "mindmap" && style != "arrow") links_ok = false;
        if (!l.find("color") || !l.find("label") || !l.find("id")) links_ok = false;
    }
    CHECK(links_ok && lk0.get_string("from") == root.get_string("id"), "lines point at existing cards; topic parents are linked");
    bool labelled = false;
    for (const auto& l : tb->find("links")->items) if (l.get_string("label") == "cost") labelled = true;
    CHECK(labelled, "a line keeps its label");
    // nothing overlaps
    bool clash = false;
    const auto& els = tb->find("elements")->items;
    for (std::size_t i = 0; i < els.size(); ++i)
        for (std::size_t j = i + 1; j < els.size(); ++j) if (overlaps(els[i], els[j])) clash = true;
    CHECK(!clash, "auto-layout puts no two cards on top of each other");

    // ---- bad input is skipped with a message, never fatal ----
    const std::string odd = ai::notes_create_from_args(store, parse(R"J({"board":"trip PLAN","items":[
        {"ref":"x","kind":"hologram","title":"?"},
        {"ref":"p","kind":"note","title":"Orphan","parent":"nobody"},
        {"ref":"c","kind":"clip","title":"Local","url":"http://127.0.0.1:8080/"},
        {"ref":"j","kind":"clip","title":"Script","url":"javascript:alert(1)"},
        {"ref":"p","kind":"note","title":"Dup"},
        {"ref":"ok","kind":"note","title":"Fine","text":"<script>alert(1)</script>"},
        {"ref":"k","kind":"note","title":"Odd colour","colour":"url(x)"},
        {"kind":"note","title":"","text":""}],
        "links":[{"from":"ok","to":"ghost"},{"from":"ok","to":"ok"},{"from":"p","to":"ok","label":"fine"}]})J"));
    CHECK(odd.rfind("Added to board 'trip PLAN'", 0) == 0 || odd.rfind("Added to board 'Trip plan'", 0) == 0 || odd.rfind("Added to board", 0) == 0,
          "a board with the same name (any case) is extended: " + odd);
    CHECK(odd.find("hologram") != std::string::npos && odd.find("ghost") != std::string::npos && odd.find("Skipped") != std::string::npos,
          "skipped items and lines are explained");
    const pk::Json st2 = load();
    CHECK(st2.find("boards")->items.size() == 1, "extending reused the board");
    const pk::Json* tb2 = find_board(st2, "Trip plan");
    CHECK(tb2 && tb2->find("elements")->items.size() == 12 + 5, "valid cards were added (5 of 8), the rest skipped");
    bool url_leak = false, text_kept = false;
    for (std::size_t i = 12; i < tb2->find("elements")->items.size(); ++i) {
        const auto& e = tb2->find("elements")->items[i];
        if (e.get_string("type") == "clip" && e.find("url")) url_leak = true;
        if (e.get_string("title") == "Fine" && e.get_string("body") == "<script>alert(1)</script>") text_kept = true;
    }
    CHECK(!url_leak, "private and script links are refused");
    CHECK(text_kept, "text is stored as plain text for the page to escape");
    // old cards are byte-for-byte what they were, new ones sit clear of them
    for (std::size_t i = 0; i < 12; ++i) CHECK(tb2->find("elements")->items[i].dump() == els[i].dump(), "an existing card is untouched");
    clash = false;
    const auto& els2 = tb2->find("elements")->items;
    for (std::size_t i = 12; i < els2.size(); ++i)
        for (std::size_t j = 0; j < i; ++j) if (overlaps(els2[i], els2[j])) clash = true;
    CHECK(!clash, "new cards do not overlap the existing ones");
    CHECK(ai::notes_create_from_args(store, parse(R"({"board":"x","items":[]})")).rfind("error:", 0) == 0, "an empty plan is an error");
    CHECK(ai::notes_create_from_args(store, parse(R"({"board":"x"})")).rfind("error:", 0) == 0, "a plan without items is an error");

    // ---- caps ----
    {
        std::string many = R"({"board":")" + std::string(100, 'b') + R"(","items":[)";
        for (int i = 0; i < 45; ++i) many += std::string(i ? "," : "") + R"({"ref":"r)" + std::to_string(i) + R"(","kind":"note","title":")" + std::string(300, 't') + R"(","text":")" + std::string(5000, 'x') + R"("})";
        many += R"(],"links":[)";
        for (int i = 0; i < 70; ++i) many += std::string(i ? "," : "") + R"({"from":"r0","to":"r1"})";
        many += "]}";
        ai::BoardPlan plan;
        std::vector<std::string> warn;
        CHECK(ai::parse_board_plan(parse(many), plan, warn).empty(), "an over-long plan still parses");
        CHECK(plan.items.size() == 40 && plan.links.size() == 60, "40 items and 60 links at most");
        CHECK(plan.board.size() == 60 && plan.items[0].title.size() == 120 && plan.items[0].text.size() == 4000, "board name 60, title 120, text 4000 bytes at most");
        ai::BoardPlan cl;
        std::string cj = R"({"board":"c","items":[{"ref":"c","kind":"checklist","title":"t","tasks":[)";
        for (int i = 0; i < 35; ++i) cj += std::string(i ? "," : "") + R"({"text":")" + std::string(300, 'k') + R"("})";
        cj += "]}]}";
        warn.clear();
        CHECK(ai::parse_board_plan(parse(cj), cl, warn).empty() && cl.items[0].tasks.size() == 30 && cl.items[0].tasks[0].text.size() == 200, "30 tasks of 200 bytes at most");
        // a multi-byte name is cut on a character boundary
        std::string names = R"({"board":")";
        for (int i = 0; i < 40; ++i) names += "\u00e9";
        names += R"(","items":[{"ref":"a","title":"x"}]})";
        ai::BoardPlan up;
        warn.clear();
        CHECK(ai::parse_board_plan(parse(names), up, warn).empty() && up.board.size() <= 60 && up.board.size() % 2 == 0 && pk::sanitize_utf8(up.board) == up.board,
              "a long UTF-8 name is cut cleanly");
        // items handed over as a JSON string (small models do this)
        pk::Json sa = pk::Json::object();
        sa.set("board", "S").set("items", R"([{"ref":"a","kind":"note","title":"hello"}])");
        ai::BoardPlan sp;
        warn.clear();
        CHECK(ai::parse_board_plan(sa, sp, warn).empty() && sp.items.size() == 1, "items given as a JSON string are accepted");
        // the board card cap
        fs::remove(store, ec);
        {
            std::string big = R"({"activeBoardId":"u1","boards":[{"id":"u1","name":"Big","elements":[)";
            for (int i = 0; i < 195; ++i) big += std::string(i ? "," : "") + R"({"id":"e)" + std::to_string(i) + R"(","type":"note","x":)" + std::to_string(i * 10) + R"(,"y":0,"w":10,"h":10})";
            big += R"(],"links":[]}]})";
            std::ofstream o(store, std::ios::binary);
            o << big;
        }
        std::string over = R"({"board":"Big","items":[)";
        for (int i = 0; i < 10; ++i) over += std::string(i ? "," : "") + R"({"ref":"n)" + std::to_string(i) + R"(","title":"n"})";
        over += "]}";
        const std::string r = ai::notes_create_from_args(store, parse(over));
        CHECK(r.find("5 notes") != std::string::npos && r.find("full") != std::string::npos && load().find("boards")->items[0].find("elements")->items.size() == 200,
              "a board stops at 200 cards: " + r);
        CHECK(ai::notes_create_from_args(store, parse(over)).rfind("error:", 0) == 0, "a full board refuses more");
    }

    // ---- board creation cap ----
    {
        fs::remove(store, ec);
        for (int i = 0; i < 20; ++i)
            CHECK(ai::notes_create_from_args(store, parse(R"({"board":"B)" + std::to_string(i) + R"(","items":[{"ref":"a","title":"x"}]})")).rfind("Created", 0) == 0, "boards up to the cap are created");
        const std::string r = ai::notes_create_from_args(store, parse(R"({"board":"B20","items":[{"ref":"a","title":"x"}]})"));
        CHECK(r.rfind("error:", 0) == 0 && load().find("boards")->items.size() == 20, "a 21st AI board is refused");
        CHECK(ai::notes_create_from_args(store, parse(R"({"board":"b3","items":[{"ref":"a","title":"y"}]})")).rfind("Added", 0) == 0, "an existing AI board still takes cards at the cap");
    }

    // ---- the user's boards stay theirs ----
    fs::remove(store, ec);
    ai::notes_page_opened();
    {
        std::ofstream o(store, std::ios::binary);
        o << R"({"activeBoardId":"u1","boards":[{"id":"u1","name":"Mine","bgPreset":"corkboard","elements":[{"id":"e1","type":"note","title":"keep","x":-100,"y":-50,"w":240,"h":155}],"links":[]}]})";
    }
    const std::string before = pk::Json(load()).find("boards")->items[0].find("elements")->items[0].dump();
    CHECK(ai::notes_create_from_args(store, parse(R"({"board":"Mine","items":[{"ref":"a","kind":"topic","title":"Idea"},{"ref":"b","kind":"note","title":"More"}],"links":[{"from":"a","to":"b"}]})")).rfind("Added to board 'Mine'", 0) == 0, "cards are added to the user's board");
    pk::Json s3 = load();
    const pk::Json& mine = s3.find("boards")->items[0];
    CHECK(mine.get_string("bgPreset") == "corkboard" && mine.find("elements")->items.size() == 3 && mine.find("elements")->items[0].dump() == before, "the user's board and card are untouched");
    CHECK(mine.find("elements")->items[1].get_number("y") >= -50 + 155, "new cards go below the user's cards");

    // ---- a Notes page that was open while the companion wrote must not wipe it on its next save ----
    // (the page's copy still only has e1)
    const std::string page_old = R"({"activeBoardId":"u1","boards":[{"id":"u1","name":"Mine","bgPreset":"corkboard","elements":[{"id":"e1","type":"note","title":"edited by user","x":-100,"y":-50,"w":240,"h":155}],"links":[]}]})";
    CHECK(ai::save_notes_store_keep_ai(page_old, store), "a page save works");
    pk::Json s4 = load();
    const pk::Json& m4 = s4.find("boards")->items[0];
    CHECK(m4.find("elements")->items.size() == 3 && m4.find("elements")->items[0].get_string("title") == "edited by user" && m4.find("links")->items.size() == 1,
          "the user's edit is saved and the companion's cards and line are put back");
    // a board the page never knew
    CHECK(ai::notes_create_from_args(store, parse(R"({"board":"Fresh","items":[{"ref":"a","title":"x"},{"ref":"b","title":"y"}],"links":[{"from":"a","to":"b"}]})")).rfind("Created", 0) == 0, "new board while the page is open");
    CHECK(ai::save_notes_store_keep_ai(page_old, store), "page save without that board");
    s4 = load();
    const pk::Json* fresh = find_board(s4, "Fresh");
    CHECK(fresh && fresh->find("elements")->items.size() == 2 && fresh->find("links")->items.size() == 1 && s4.find("boards")->items.size() == 2,
          "a board made while the page was open survives its save");
    CHECK(s4.get_string("activeBoardId") == fresh->get_string("id"), "the next page open shows the new board");
    // the page reloads, shows everything, the user moves and deletes a card: the page then owns them
    ai::notes_page_opened();
    CHECK(ai::save_notes_store_keep_ai(s4.dump(), store), "page save after reload");
    // drop the card "More" from the page's copy of "Mine" (the user deleted it)
    pk::Json edited = load();
    {
        pk::Json& els_m = const_cast<pk::Json&>(*edited.find("boards")->items[0].find("elements"));
        std::string removed_id;
        for (auto it = els_m.items.begin(); it != els_m.items.end(); ++it)
            if (it->get_string("title") == "More") { removed_id = it->get_string("id"); els_m.items.erase(it); break; }
        CHECK(!removed_id.empty(), "the card to delete exists");
    }
    CHECK(ai::save_notes_store_keep_ai(edited.dump(), store), "page save after the user deleted a companion card");
    pk::Json s5 = load();
    bool back = false;
    for (const auto& e : s5.find("boards")->items[0].find("elements")->items) if (e.get_string("title") == "More") back = true;
    CHECK(!back, "a card the page loaded and the user deleted does not come back");

    // ---- layout: pure, deterministic, no overlap ----
    {
        std::vector<nl::Node> nodes;
        auto topic = [&](int parent) { nl::Node n; n.topic = true; n.parent = parent; n.w = nl::kTopicW; n.h = 86; nodes.push_back(n); };
        topic(-1);
        for (int i = 1; i <= 9; ++i) topic(i <= 4 ? 0 : i - 4);
        topic(-1);          // a second tree
        topic(12);          // parent loop: 11 -> 12 -> 11
        topic(11);
        for (int i = 0; i < 9; ++i) { nl::Node c; c.w = nl::kCardW; c.h = 155 + 30 * (i % 3); nodes.push_back(c); }
        const std::vector<nl::Pos> a = nl::place(nodes, {});
        const std::vector<nl::Pos> b = nl::place(nodes, {});
        bool same = a.size() == b.size(), bad = false;
        for (std::size_t i = 0; i < a.size(); ++i) same = same && a[i].x == b[i].x && a[i].y == b[i].y;
        for (std::size_t i = 0; i < a.size(); ++i)
            for (std::size_t j = i + 1; j < a.size(); ++j)
                if (a[i].x < a[j].x + nodes[j].w && a[j].x < a[i].x + nodes[i].w && a[i].y < a[j].y + nodes[j].h && a[j].y < a[i].y + nodes[i].h) bad = true;
        CHECK(same, "layout is deterministic");
        CHECK(!bad, "layout of trees, a parent loop and a card grid has no overlap");
        // the root sits between its branches
        CHECK(a[1].x > a[0].x && a[2].x < a[0].x, "branches grow to both sides of the root");
        const std::vector<nl::Rect> there = {{-300, -200, 400, 300}, {900, 500, 300, 300}};
        const std::vector<nl::Pos> c = nl::place(nodes, there);
        bool low = true;
        for (std::size_t i = 0; i < c.size(); ++i) if (c[i].y < 800 + 0) low = false;
        CHECK(low, "with cards already on the board everything lands below them");
        CHECK(nl::place({}, {}).empty(), "no nodes, no positions");
    }

    // ---- the tools ----
    {
        fs::remove(store, ec);
        ai::Sandbox sb(base / "sb");
        sb.ensure_layout();
        ai::ToolEnv env;
        env.sandbox = &sb;
        std::string listed_for;
        env.notes_create = [&](const pk::Json& a) { return ai::notes_create_from_args(store, a); };
        env.notes_list = [&](const std::string& bname) { listed_for = bname; return ai::notes_list_text(store, bname); };
        ai::ToolCall tc;
        tc.name = "notes_create";
        tc.args = parse(R"({"board":"Plan","items":[{"ref":"r","kind":"topic","title":"Root"},{"ref":"s","kind":"topic","title":"Sub","parent":"r"}]})");
        const std::string out = ai::run_tool(env, tc);
        CHECK(out.rfind("Created board 'Plan': 1 topic tree with 2 topics, 1 link", 0) == 0 && env.files_written.size() == 1, "notes_create runs through run_tool: " + out);
        ai::ToolCall tl;
        tl.name = "notes_list";
        const std::string all = ai::run_tool(env, tl);
        CHECK(all.find("- Plan (2 items)") != std::string::npos, "notes_list names the boards: " + all);
        tl.args.set("board", "plan");
        const std::string one = ai::run_tool(env, tl);
        CHECK(listed_for == "plan" && one.find("- topic: Sub") != std::string::npos, "notes_list shows the cards of one board");
        tc.args = parse(R"({"board":"Plan","items":"nope"})");
        CHECK(ai::run_tool(env, tc).rfind("error:", 0) == 0, "bad arguments give an error text");
        env.notes_create = nullptr;
        CHECK(ai::run_tool(env, tc).find("not available") != std::string::npos, "without a host the tool says so");
        for (bool compact : {false, true}) {
            bool has_create = false, has_list = false, has_links = false, has_tasks = false;
            for (const auto& d : ai::tool_defs(compact)) {
                if (d.name == "notes_create") {
                    has_create = d.schema.find("properties") && d.schema.find("properties")->find("items") && d.schema.find("required");
                    has_links = d.schema.find("properties")->find("links") != nullptr;
                    has_tasks = d.schema.find("properties")->find("items")->find("items")->find("properties")->find("tasks") != nullptr;
                }
                if (d.name == "notes_list") has_list = true;
            }
            CHECK(has_create && has_list, "both notes tools are offered");
            CHECK(has_links == !compact && has_tasks == !compact, "the small-model schema is smaller");
        }
        const std::string prompt = ai::build_system_prompt(sb, true, "");
        CHECK(prompt.find("notes_create") != std::string::npos, "the system prompt mentions the notes tool");
    }
    fs::remove_all(base, ec);
    return 0;
}

// Free local AI: hardware tiers and the one-press setup (start Ollama, download the fitting model).
// These need the OpenSSL crypto backend (Linux); macOS and Windows have their own secret stores.
#if defined(__linux__)
static int run_ai_local_setup_tests() {
    namespace ai = horeyeus::ai;
    namespace pk = horeyeus::passkeys;
    {
        ai::Hardware hw;
        hw.ram_free_mb = 8000; hw.disk_free_mb = 50000;
        CHECK(ai::pick_tier(hw).ok && ai::pick_tier(hw).tier.name == "light", "8 GB free picks the 3B tier");
        hw.ram_free_mb = 8000; hw.disk_free_mb = 1200;
        CHECK(!ai::pick_tier(hw).ok, "not enough disk for any model disables the option");
        hw.ram_free_mb = 12000; hw.disk_free_mb = 3000;
        CHECK(ai::pick_tier(hw).ok && ai::pick_tier(hw).tier.name == "light", "the model must also fit the disk");
        const ai::Hardware real = ai::scan_hardware(horeyeus::platform::temp_root_dir().string());
        CHECK(real.ram_total_mb > 256 && real.ram_free_mb > 0 && real.ram_free_mb <= real.ram_total_mb && real.cores >= 1 && real.disk_free_mb > 0,
              "the hardware scan reports this computer");
    }
    CHECK(ai::find_ollama_binary().empty() || std::filesystem::exists(ai::find_ollama_binary()), "an Ollama path found is a real file");
    std::string e;
    CHECK(!ai::start_ollama_server("", e) && e.find("not installed") != std::string::npos, "starting without a binary explains how to install");

    const fs::path base = horeyeus::platform::temp_root_dir() / ("horeyeus-ai-local-" + horeyeus::UserConfig::new_bridge_token().substr(0, 12));
    std::error_code ec;
    pk::OpenSslCryptoBackend crypto;
    ai::SecretStore secrets(crypto, nullptr, base / "sec");
    std::atomic<bool> up{false};
    std::atomic<int> pulls{0}, starts{0};
    std::mutex mm;
    std::string pulled_model;
    ai::HttpFn http = [&](const ai::HttpRequest& r) {
        ai::HttpResult x;
        if (r.url.find("/api/tags") != std::string::npos) {
            if (!up) { x.error = "connection refused"; return x; }
            x.status = 200; x.body = R"({"models":[]})"; return x;
        }
        if (r.url.find("/api/pull") != std::string::npos) {
            ++pulls;
            pk::Json b;
            pk::json_parse(r.body, b);
            { std::lock_guard<std::mutex> g(mm); pulled_model = b.get_string("model"); }
            const std::string chunk = "{\"status\":\"pulling\",\"total\":100,\"completed\":50}\n{\"status\":\"success\"}\n";
            if (r.on_data) r.on_data(chunk.data(), chunk.size());
            x.status = 200; return x;
        }
        x.status = 404; return x;
    };
    auto wait_idle = [&](ai::AiService& svc) {
        for (int i = 0; i < 100; ++i) {
            if (svc.status_json(horeyeus::UserConfig{}, false).find("\"active\":true") == std::string::npos) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    };
    {   // installed but not running: setup starts it, then downloads
        ai::AiService svc(secrets, base, http);
        svc.set_ollama_starter([&](std::string&) { ++starts; up = true; return true; });
        ai::AiSettings s;
        s.mode = "local";
        svc.apply_settings(s);
        if (svc.local_choice(s).ok) {
            svc.download_model();
            wait_idle(svc);
            CHECK(starts == 1 && pulls == 1 && !pulled_model.empty(), "setup starts Ollama and downloads the model");
        }
    }
    {   // not installed: a clear error, nothing downloaded
        up = false; pulls = 0;
        ai::AiService svc(secrets, base, http);
        svc.set_ollama_starter([&](std::string& err) { err = "Ollama is not installed. Install it from ollama.com, then press Set up again."; return false; });
        ai::AiSettings s;
        s.mode = "local";
        svc.apply_settings(s);
        if (svc.local_choice(s).ok) {
            svc.download_model();
            wait_idle(svc);
            CHECK(pulls == 0 && svc.status_json(horeyeus::UserConfig{}, false).find("not installed") != std::string::npos, "a missing Ollama is reported, no download");
        }
    }
    fs::remove_all(base, ec);
    return 0;
}
#else
static int run_ai_local_setup_tests() { return 0; }
#endif
