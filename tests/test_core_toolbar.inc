// Page messages, bookmark icon cache, shared port code, quick find palette and rebindable shortcuts.
// Page-message names that a built-in page really posts but that are NOT on the whitelist in src/page_messages.hpp. They are
// listed here (instead of being added to the whitelist, which this test file does not own) so the scan stays green while the
// gap is visible; each entry names the page that posts it. Remove an entry as soon as the name is whitelisted: the test below
// also fails when an entry here is no longer a gap, so this list cannot go stale.
static const std::pair<const char*, const char*> kPageMessageKnownGaps[] = {
    // Auto-fullscreen script injected into ordinary web pages, not a built-in page (src/js_payloads.hpp:213/240); it is
    // accepted before the trusted-page check in browser_ui.cpp (media_fs:enter / media_fs:exit). Deliberately NOT on the
    // whitelist, which lists what built-in pages may post. Reviewed: enter is ignored unless auto_fullscreen_videos is on
    // (default off), and only for the visible, unsplit, non-horeyeus tab; exit only ends a fullscreen this script started.
    {"media_fs:", "auto-fullscreen content script (js_payloads.hpp:213, :240)"},
};
static bool horeyeus_test_known_gap(const std::string& name) {
    for (const auto& g : kPageMessageKnownGaps) if (name == g.first) return true;
    return false;
}

static int run_core_toolbar_tests() {
    const fs::path& tmp_root = g_tmp_root;
    std::error_code ec;
        // ==================== PAGE MESSAGES ====================
    {
        // Every button must post a name that is on the shared list, and every port must handle its names.
        namespace pmsg = horeyeus::page_messages;
        const fs::path dir = test_tmp_path("horeyeus_test_page_messages");
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        horeyeus::UserConfig cfg;
        horeyeus::BookmarkManager bm;
        bm.init((dir / "bookmarks.txt").string());
        bm.add_or_update_page("https://example.com/", "Example");
        horeyeus::ExtensionsManager em;
        em.init((dir / "extensions").string());
        horeyeus::HoreyeusExtension ext;
        ext.id = "one"; ext.name = "One"; ext.enabled = true; ext.dock_icon = "star"; ext.dock_actions = {{"go", "Go"}};
        em.install_or_update(ext);
        horeyeus::PrivacyManager pm;
        pm.init_directories((dir / "privacy").string());
        pm.save_site_data("saved.example", "{}");
        horeyeus::AccountSession in;
        in.username = "user"; in.token = "tok";
        const horeyeus::AccountSession anon;
        const std::vector<horeyeus::DownloadItemInfo> dls = {{1, "a.zip", "https://example.org/a.zip", "a.zip", "downloading", 0.5, 10}};
        const std::vector<horeyeus::VaultEntry> vault = {horeyeus::VaultEntry{}};
        const std::vector<horeyeus::passkeys::PasskeyEntry> keys = {horeyeus::passkeys::PasskeyEntry{}};
        std::vector<std::string> pages = {
            horeyeus::build_home_page_html(bm, cfg, &pm, in, &em.all()), horeyeus::build_bookmarks_page_html(bm, cfg),
            horeyeus::build_downloads_page_html(dls, cfg), horeyeus::build_history_page_html({"https://example.com/"}, cfg),
            horeyeus::build_account_page_html(in, cfg), horeyeus::build_account_page_html(anon, cfg),
            horeyeus::build_settings_page_html(cfg, em, "general", &pm, in, true), horeyeus::build_settings_page_html(cfg, em),
            horeyeus::build_reskins_page_html(cfg, false), horeyeus::build_reskins_page_html(cfg, true),
            horeyeus::build_notes_page_html(cfg), horeyeus::build_tor_blocked_page_html(cfg),
            horeyeus::build_passkeys_page_html(keys, cfg, ""),
            horeyeus::build_passwords_page_html(false, false, {}, cfg, ""), horeyeus::build_passwords_page_html(true, false, {}, cfg, ""),
            horeyeus::build_passwords_page_html(true, true, vault, cfg, ""),
            horeyeus::build_import_page_html({}, cfg, true, true),
            horeyeus::build_market_page_html(cfg), horeyeus::build_forum_page_html(cfg, in), horeyeus::build_ai_page_html(cfg)};
        size_t seen = 0;
        for (const auto& pg : pages)
            for (const auto& name : pmsg::posted_by(pg)) {
                ++seen;
                CHECK(pmsg::find(name) || horeyeus::ai::AiBridge::wants(name, "perow://ai/"),
                      "A built-in page posts '" + name + "', which no port handles");
            }
        CHECK(seen > 60, "The page message scan finds the buttons (" + std::to_string(seen) + ")");

        // ---- Second net: the pages above are only the ones this test happens to render. Render every other built-in page
        // builder as well (tools pages, reading list, onboarding, sessions, cookies, ...), then scan the SOURCE of every file
        // that holds page or content-script JavaScript, so a page nobody renders still cannot post an unlisted name.
        horeyeus::ReadingList reading_rl;
        reading_rl.init((dir / "reading").string());
        reading_rl.add("https://example.com/a", "A", 1000);
        horeyeus::PageInfoData pinfo;
        std::vector<std::string> more_pages = {
            horeyeus::build_reading_page_html(reading_rl, cfg, 1000),
            horeyeus::build_onboarding_page_html(cfg), horeyeus::build_onboarding_page_html(cfg, nullptr),
            horeyeus::build_unavailable_page_html(cfg, "Feature", "Why"),
            horeyeus::build_load_error_page_html(cfg, "https://a.example/", "Error"),
            horeyeus::build_http_fallback_page_html(cfg, "https://a.example/", "http://a.example/"),
            horeyeus::build_history_page_dated_html({}, cfg, 1000, 0),
            horeyeus::build_ai_page_html(cfg, true), horeyeus::build_notes_page_html(cfg),
            horeyeus::source_view_html("https://a.example/", "<p>x</p>"), horeyeus::recently_closed_html("[]", 1000),
            horeyeus::recently_closed_html("[{\"index\":1,\"url\":\"https://c.example/\",\"title\":\"C\",\"closed_at\":990}]", 1000),
            horeyeus::page_info_html(pinfo, &cfg), horeyeus::site_settings_html("{}", &cfg),
            horeyeus::site_settings_html("{\"a.example\":{\"reader\":\"1\"}}", &cfg), horeyeus::clear_data_html(&cfg),
            horeyeus::shortcuts_help_html("[]", &cfg), horeyeus::sessions_html({}, &cfg), horeyeus::sessions_html({"work"}, &cfg),
            horeyeus::cookies_html("[]", &cfg), horeyeus::privacy_report_html("{}", &cfg)};
        size_t seen_more = 0;
        std::set<std::string> unlisted;  // everything missing is reported together, not one name per run
        for (const auto& pg : more_pages)
            for (const auto& name : pmsg::posted_by(pg)) {
                ++seen_more;
                if (!horeyeus_test_known_gap(name) && !pmsg::find(name) && !horeyeus::ai::AiBridge::wants(name, "perow://ai/"))
                    unlisted.insert("rendered page posts '" + name + "'");
            }
        CHECK(seen_more > 25, "The extra page scan finds the buttons (" + std::to_string(seen_more) + ")");

        // Source scan. Wider than posted_by(): post("x"), post(`x`), post( 'x' ), window.post / bridge.post, postNative, a name
        // glued to the prefix (BRIDGE_PREFIX+'x:'+...), data-post / data-msg, and the concatenation 'x:'+JSON.stringify(...) /
        // 'x:'+encodeURIComponent(...) even when it is first stored in a variable. C++ source writes the quotes either plain
        // or escaped (\"), so both are accepted.
        const fs::path srcdir = fs::path(__FILE__).parent_path().parent_path() / "src";
        const char* const page_sources[] = {"builtin_pages.hpp", "builtin_extra_pages.hpp", "tools_pages.hpp", "notes_page.hpp",
                                            "content_scripts.hpp", "community_pages.hpp", "js_payloads.hpp", "page_actions.hpp",
                                            "ai_panel.hpp", "page_art.hpp", "page_finish.hpp", "home_layouts.hpp", "reskin_runtime.hpp"};
        size_t src_seen = 0, src_files = 0;
        for (const char* file : page_sources) {
            std::ifstream sf(srcdir / file);
            if (!sf) continue;  // built outside the checkout
            ++src_files;
            std::stringstream sbuf;
            sbuf << sf.rdbuf();
            const std::string code = sbuf.str();
            auto is_name_char = [](char c) { return (c >= 'a' && c <= 'z') || c == '_' || c == '-'; };
            auto take_name = [&](size_t p, bool must_follow_quote) -> std::string {
                while (p < code.size() && (code[p] == ' ' || code[p] == '\\')) ++p;
                if (p >= code.size()) return "";
                if (must_follow_quote) {
                    if (code[p] != '\'' && code[p] != '"' && code[p] != '`') return "";
                    ++p;
                }
                std::string n;
                while (p < code.size() && is_name_char(code[p])) n.push_back(code[p++]);
                if (n.size() > 1 && p < code.size() && code[p] == ':') n.push_back(':');
                return n.size() > 1 ? n : std::string();
            };
            std::vector<std::pair<std::string, std::string>> found;  // name, how it was found
            auto scan_after = [&](const std::string& mark, bool must_follow_quote) {
                for (size_t at = code.find(mark); at != std::string::npos; at = code.find(mark, at + 1)) {
                    const std::string n = take_name(at + mark.size(), must_follow_quote);
                    if (!n.empty()) found.emplace_back(n, mark);
                }
            };
            scan_after("post(", true);          // post('x'), post("x"), window.post(...), horeyeusBridge.post(...), postNative(...)
            scan_after("postNative(", true);
            scan_after("BRIDGE_PREFIX+", true);  // postMessage(BRIDGE_PREFIX+'x:'+...)
            scan_after("data-post=", true);
            scan_after("data-msg=", true);
            // 'x:'+JSON.stringify( ... ) / 'x:'+encodeURIComponent( ... ) anywhere in the source.
            for (const char* tail : {"'+JSON.stringify(", "'+encodeURIComponent(", "\"+JSON.stringify(", "\"+encodeURIComponent("}) {
                const std::string t = tail;
                for (size_t at = code.find(t); at != std::string::npos; at = code.find(t, at + 1)) {
                    size_t b = at;
                    while (b > 0 && (is_name_char(code[b - 1]) || code[b - 1] == ':')) --b;
                    std::string n = code.substr(b, at - b);
                    if (n.size() > 1 && n.find(':') == n.size() - 1 && b > 0 && (code[b - 1] == '\'' || code[b - 1] == '"')) found.emplace_back(n, "concat");
                }
            }
            for (const auto& [name, how] : found) {
                ++src_seen;
                if (!horeyeus_test_known_gap(name) && !pmsg::find(name) && !horeyeus::ai::AiBridge::wants(name, "perow://ai/"))
                    unlisted.insert(std::string(file) + " posts '" + name + "' (found by " + how + ")");
            }
        }
        {
            std::string all_unlisted;
            for (const auto& u : unlisted) all_unlisted += "\n  " + u;
            CHECK(unlisted.empty(), "A built-in page or content script posts a name that is not on the page_messages whitelist (add it to "
                                    "page_messages.hpp or, if it truly is handled elsewhere, to kPageMessageKnownGaps):" + all_unlisted);
        }
        // A known gap must really be a gap: once a name is whitelisted, delete it from the list.
        for (const auto& g : kPageMessageKnownGaps)
            CHECK(!pmsg::find(g.first), std::string("kPageMessageKnownGaps lists '") + g.first + "' (" + g.second +
                                            ") but it is on the whitelist now: remove it from the known gaps");
        CHECK(src_files == 0 || src_seen > 100, "The page source scan finds the posts (" + std::to_string(src_seen) + ")");
        CHECK(pmsg::data_command("clear_cookies") == "rc" && pmsg::data_command("cfg_theme:x").empty(),
              "Delete-browsing-data buttons map to browser commands");
        const fs::path src = fs::path(__FILE__).parent_path().parent_path() / "src";
        const std::pair<const char*, unsigned> ports[] = {{"browser_ui.cpp", pmsg::kLinux}, {"browser_ui_macos.mm", pmsg::kMac},
                                                          {"browser_ui_windows.cpp", pmsg::kWindows}};
        for (const auto& [file, bit] : ports) {
            std::ifstream in_file(src / file);
            if (!in_file) continue;  // built outside the checkout
            std::stringstream text;
            text << in_file.rdbuf();
            std::string code = text.str();
            if (code.find("port::apply_setting(") != std::string::npos) {  // messages handled by the shared code
                std::ifstream shared(src / "port_common.hpp");
                code.append(std::istreambuf_iterator<char>(shared), std::istreambuf_iterator<char>());
            }
            // Branches that hand their messages over to a header of the feature.
            for (const auto& [call, header] : {std::pair<const char*, const char*>{"wp_message(", "win_pages.inc"},  // Windows pages
                                               {"mp::message(", "mac_pages.inc"},  // macOS pages
                                               {"app_window::page_message(", "app_window.hpp"},
                                               {"gtk_user_scripts::parse_message(", "gtk_user_scripts.hpp"},
                                               {"profiles_gtk::handle(", "profiles_gtk.hpp"},
                                               {"home_day::handle(", "home_day.hpp"},
                                               {"side_panel_gtk::place_button(", "gtk_side_panel.hpp"},
                                               {"gtk_sync::action(", "gtk_sync.hpp"},     // "Your devices"
                                               {"gtk_sync::action(", "sync_driver.hpp"},
                                               {"sp_toggle(", "win_side_panel.hpp"},
                                               {"mac_panels_message(", "mac_panels.hpp"}}) {  // macOS side panel, downloads
                if (code.find(call) == std::string::npos) continue;
                std::ifstream part(src / header);
                code.append(std::istreambuf_iterator<char>(part), std::istreambuf_iterator<char>());
            }
            for (const auto& m : pmsg::all()) {
                if (!(m.ports & bit)) continue;
                const bool by_command = !pmsg::data_command(m.name).empty() && code.find("page_messages::data_command(") != std::string::npos;
                const bool vault_msg = std::string(m.name).rfind("vault_", 0) == 0 && code.find("\"vault_\"") != std::string::npos;
                CHECK(by_command || vault_msg || code.find("\"" + std::string(m.name) + "\"") != std::string::npos,
                      std::string(file) + " does not handle the page message '" + m.name + "'");
            }
        }
        fs::remove_all(dir, ec);
    }

    // ==================== BOOKMARK ICON CACHE ====================
    {
        namespace fc = horeyeus::favicon_cache;
        const fs::path dir = test_tmp_path("horeyeus_test_favicon_cache");
        fs::remove_all(dir, ec);
        fs::create_directories(fc::dir_of(dir), ec);
        CHECK(fc::host_of("https://www.Example.com/a?b#c") == "example.com", "host_of lower-cases and strips www.");
        CHECK(fc::host_of("http://user:pw@Sub.Example.org:8080/x") == "sub.example.org", "host_of drops credentials and port");
        CHECK(fc::host_of("ftp://example.com/").empty() && fc::host_of("perow://home/").empty() && fc::host_of("https://[::1]/").empty(),
              "host_of only accepts http(s) host names");
        CHECK(fc::valid_host("a-b.c9") && !fc::valid_host("") && !fc::valid_host("A.com") && !fc::valid_host("a/b") && !fc::valid_host("..%2f") &&
                  !fc::valid_host(std::string(254, 'a')) && fc::valid_host(std::string(253, 'a')),
              "valid_host allows [a-z0-9.-] up to 253 characters");
        CHECK(fc::hash_name("example.com").size() == 16 && fc::hash_name("example.com") != fc::hash_name("example.org"), "hash_name is 16 hex digits");
        CHECK(fc::hash_name("") == "cbf29ce484222325", "hash_name is FNV-1a 64 (offset basis for the empty text)");
        CHECK(fc::path_for(dir, "../x").empty(), "path_for refuses a host that is not a plain name");
        CHECK(fc::path_for(dir, "example.com") == fc::dir_of(dir) / (fc::hash_name("example.com") + ".png"), "path_for builds <root>/bookmark-icons/<hash>.png");
        auto put = [&](const std::string& host, size_t bytes) {
            std::ofstream out(fc::temp_path_for(dir, host), std::ios::binary);
            out << std::string(bytes, 'x');
        };
        CHECK(!fc::has(dir, "example.com"), "no icon before one is stored");
        put("example.com", 100);
        CHECK(fc::commit(dir, "example.com") && fc::has(dir, "example.com"), "commit moves a small file into place");
        CHECK(!fs::exists(fc::temp_path_for(dir, "example.com")), "commit leaves no temp file");
        CHECK(fc::fresh(dir, "example.com") && !fc::fresh(dir, "example.com", 0), "fresh checks the age of the stored icon");
        std::string bytes;
        CHECK(fc::read(dir, "example.com", bytes) && bytes.size() == 100, "read returns the stored bytes");
        put("big.example", fc::kMaxIconBytes + 1);
        CHECK(!fc::commit(dir, "big.example") && !fc::has(dir, "big.example") && !fs::exists(fc::temp_path_for(dir, "big.example")),
              "a file over 256 KB is rejected and removed");
        put("empty.example", 0);
        CHECK(!fc::commit(dir, "empty.example"), "an empty file is rejected");
        put("keep.example", 10);
        fc::commit(dir, "keep.example");
        put("drop.example", 10);
        fc::commit(dir, "drop.example");
        { std::ofstream stray(fc::dir_of(dir) / "notes.txt"); stray << "mine"; }
        const size_t gone = fc::prune(dir, {"keep.example", "example.com"});
        CHECK(gone == 1 && fc::has(dir, "keep.example") && fc::has(dir, "example.com") && !fc::has(dir, "drop.example"), "prune removes icons of hosts that are not kept");
        CHECK(fs::exists(fc::dir_of(dir) / "notes.txt"), "prune never touches files that are not icons");
        CHECK(fc::remove(dir, "example.com") && !fc::has(dir, "example.com"), "remove deletes one icon");
        // The pages ask only for icons that exist, and only for bookmarks.
        horeyeus::UserConfig cfg;
        horeyeus::BookmarkManager bm;
        bm.init((dir / "bm").string());
        bm.add_or_update_page("https://keep.example/page", "Keep");
        bm.add_or_update_page("https://plain.example/", "Plain");
        const std::set<std::string> icons = {"keep.example"};
        const std::string bpage = horeyeus::build_bookmarks_page_html(bm, cfg, &icons);
        CHECK(bpage.find("perow://favicon/?host=keep.example") != std::string::npos, "bookmarks page shows the cached icon");
        CHECK(bpage.find("host=plain.example") == std::string::npos, "bookmarks page does not ask for an icon that is not cached");
        CHECK(horeyeus::build_bookmarks_page_html(bm, cfg).find("perow://favicon/") == std::string::npos, "no icon host set, no icon requests");
        const std::string hpage = horeyeus::build_home_page_html(bm, cfg, nullptr, horeyeus::AccountSession(), nullptr, nullptr, &icons);
        CHECK(hpage.find("perow://favicon/?host=keep.example") != std::string::npos && hpage.find("host=plain.example") == std::string::npos,
              "start page tiles show cached bookmark icons only");
        // ----- background icon fetch: which hosts, HTML link parsing, URL resolving, failure file -----
        CHECK(fc::fetch_host("https://www.Example.com/a", false, "") == "example.com" && fc::fetch_host("http://sub.example.co.uk/", false, "std") == "sub.example.co.uk",
              "fetch_host accepts public http(s) bookmarks");
        CHECK(fc::fetch_host("https://example.com/", true, "").empty(), "no fetch in whole-browser Tor mode");
        CHECK(fc::fetch_host("https://example.com/", false, "tor").empty() && fc::fetch_host("https://example.com/", false, "iso").empty(),
              "no fetch for hosts with a tor or iso site rule");
        for (const char* bad : {"perow://home/", "file:///etc/passwd", "goudp://abc", "go://x.y", "ftp://example.com/", "https://localhost/", "https://intranet/",
                                "https://127.0.0.1/", "https://10.0.0.5/x", "https://192.168.1.1/", "https://[::1]/", "https://0x7f.1/", "https://printer.local/",
                                "https://nas.lan/", "https://wiki.corp/", "https://a.internal/", "https://-bad.example.com/", "https://a..b.com/", ""})
            CHECK(fc::fetch_host(bad, false, "").empty(), std::string("fetch_host refuses ") + bad);
        const std::string base = "https://example.com/dir/page.html?x=1#f";
        CHECK(fc::resolve_url(base, "/favicon.ico") == "https://example.com/favicon.ico", "resolve: absolute path");
        CHECK(fc::resolve_url(base, "icon.png") == "https://example.com/dir/icon.png", "resolve: relative file");
        CHECK(fc::resolve_url(base, "../img/a.png?v=2#x") == "https://example.com/img/a.png?v=2", "resolve: parent segment, query kept, fragment dropped");
        CHECK(fc::resolve_url(base, "./a/./b/../c.png") == "https://example.com/dir/a/c.png", "resolve: dot segments");
        CHECK(fc::resolve_url(base, "../../../x.png") == "https://example.com/x.png", "resolve: too many .. stay at the root");
        CHECK(fc::resolve_url(base, "//cdn.Example.net/i.png") == "https://cdn.example.net/i.png", "resolve: protocol-relative becomes https");
        CHECK(fc::resolve_url(base, "HTTPS://Other.com/i.png") == "https://other.com/i.png", "resolve: absolute https, host lower-cased");
        CHECK(fc::resolve_url(base, "?v=3") == "https://example.com/dir/page.html?v=3", "resolve: query only");
        CHECK(fc::resolve_url("https://example.com", "x.png") == "https://example.com/x.png", "resolve: base without a path");
        for (const char* bad : {"http://example.com/i.png", "data:image/png;base64,AAAA", "javascript:alert(1)", "mailto:a@b.c", "#frag", "", "   ",
                                "https://user@example.com/i.png", "https://example.com:8443/i.png", "https://exa mple.com/i.png", "https://example.com/a'b.png",
                                "//127.0.0.1:99999/x"})
            CHECK(fc::resolve_url(base, bad).empty(), std::string("resolve refuses ") + bad);
        CHECK(fc::resolve_url("http://example.com/", "x.png").empty(), "resolve needs an https base");
        {
            const std::string html =
                "<!DOCTYPE html><html><head><title>t</title>"
                "<link rel=\"stylesheet\" href=\"/s.css\">"
                "<LINK REL='Shortcut Icon' HREF='/fav-16.png' SIZES='16x16'>"
                "<link rel=icon href=/fav-32.png sizes=32x32 type=image/png>"
                "<link rel=\"apple-touch-icon\" sizes=\"180x180\" href=\"/apple-180.png\">"
                "<link rel=\"icon\" sizes=\"512x512\" href=\"/big-512.png\">"
                "<link rel=\"icon\" type=\"image/svg+xml\" href=\"/logo.svg\">"
                "<link rel=\"mask-icon\" href=\"/mask.svg\">"
                "<link rel=\"icon\" href=\"data:image/png;base64,AAAA\">"
                "<link rel=\"icon\" href=\"http://example.com/plain-http.png\">"
                "<!-- <link rel=\"icon\" href=\"/commented.png\"> -->"
                "</head><body><link rel=\"icon\" href=\"/in-body.png\"></body></html>";
            const auto c = fc::icon_candidates(html, "https://example.com/");
            CHECK(c.size() == 4 && c[0] == "https://example.com/apple-180.png" && c[1] == "https://example.com/fav-32.png" &&
                      c[2] == "https://example.com/fav-16.png" && c[3] == "https://example.com/big-512.png",
                  "icon_candidates: largest size up to 192 first, oversize last, svg/data/http/comment/body ignored");
            const auto q = fc::icon_candidates("<link href=\"a b.png\" rel=icon><link rel=\"icon\" href=\"x&amp;y.ico?a=1&amp;b=2\"><link rel=icon>", "https://e.com/p/");
            CHECK(q.size() == 1 && q[0] == "https://e.com/p/x&y.ico?a=1&b=2", "icon_candidates: entities decoded, bad or empty hrefs skipped");
            const auto order = fc::icon_candidates("<link rel=icon href=a.ico><link rel=icon href=b.png>", "https://e.com/");
            CHECK(order.size() == 2 && order[0] == "https://e.com/a.ico", "icon_candidates: unsized icons keep page order");
            CHECK(fc::icon_candidates("<link rel=icon href='/unterminated.png", "https://e.com/").empty() && fc::icon_candidates("", "https://e.com/").empty(),
                  "icon_candidates: broken or empty HTML gives nothing");
            const auto many = fc::icon_candidates("<link rel=icon href=1.png sizes='16x16 48x48'><link rel=icon href=2.png sizes=any><link rel=icon href=3.png sizes='64x64'>", "https://e.com/");
            CHECK(many.size() == 3 && many[0] == "https://e.com/3.png" && many[1] == "https://e.com/1.png",
                  "icon_candidates: a sizes list counts as its largest entry, sizes=any as unsized");
        }
        {
            auto png = [](int w, int h) {
                std::string b("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16);
                for (int v : {w, h}) for (int s = 24; s >= 0; s -= 8) b += static_cast<char>((v >> s) & 0xFF);
                return b + std::string(20, '\0');
            };
            int w = 0, h = 0;
            CHECK(fc::image_dims(png(32, 48), w, h) && w == 32 && h == 48, "image_dims reads a PNG header");
            CHECK(!fc::image_dims(png(30000, 30000), w, h) && !fc::image_dims(png(0, 5), w, h), "image_dims refuses huge or empty images");
            std::string ico("\0\0\1\0\2\0", 6);
            ico += std::string("\x10\x10\0\0\1\0\x20\0\x10\0\0\0\0\0\0\0", 16);
            ico += std::string("\0\0\0\0\1\0\x20\0\x10\0\0\0\0\0\0\0", 16);  // 0 means 256
            CHECK(fc::image_dims(ico, w, h) && w == 256 && h == 256, "image_dims takes the largest ICO entry");
            std::string jpg("\xFF\xD8\xFF\xE0\0\x04\0\0\xFF\xC0\0\x0B\x08\0\x40\0\x80\3", 18);
            jpg += std::string(10, '\0');
            CHECK(fc::image_dims(jpg, w, h) && w == 128 && h == 64, "image_dims reads a JPEG start-of-frame");
            CHECK(fc::image_dims(std::string("GIF89a\x10\0\x20\0\0\0\0\0\0\0", 16), w, h) && w == 16 && h == 32, "image_dims reads a GIF header");
            CHECK(!fc::image_dims("<svg xmlns='http://www.w3.org/2000/svg'/>", w, h) && !fc::image_dims("", w, h) && !fc::image_dims("\x89PNG", w, h),
                  "image_dims refuses SVG, empty and truncated data");
        }
        {
            const fs::path fdir = test_tmp_path("horeyeus_test_favicon_failures");
            fs::remove_all(fdir, ec);
            const long long t0 = 1700000000;
            CHECK(fc::read_failures(fdir).empty() && !fc::recently_failed(fc::read_failures(fdir), "a.example", t0), "no failure file, no failures");
            CHECK(fc::note_failure(fdir, "a.example", t0) && fc::note_failure(fdir, "b.example", t0 + 100) && !fc::note_failure(fdir, "Bad Host", t0),
                  "note_failure writes failed.tsv and refuses invalid hosts");
            fc::Failures f = fc::read_failures(fdir);
            CHECK(f.size() == 2 && f["a.example"] == t0 && f["b.example"] == t0 + 100, "failed.tsv round-trips host and time");
            CHECK(fc::recently_failed(f, "a.example", t0 + 86400 * 7 - 1) && !fc::recently_failed(f, "a.example", t0 + 86400 * 7) &&
                      !fc::recently_failed(f, "c.example", t0) && !fc::recently_failed(f, "a.example", t0 - 5),
                  "a failure lasts 7 days; unknown hosts and clock jumps do not count");
            fc::note_failure(fdir, "c.example", t0 + 86400 * 8);  // a and b are older than a week by now: dropped
            f = fc::read_failures(fdir);
            CHECK(f.size() == 1 && f.count("c.example"), "note_failure drops expired entries");
            fc::clear_failure(fdir, "c.example");
            CHECK(fc::read_failures(fdir).empty(), "clear_failure removes one host");
            { std::ofstream bad(fc::failures_path(fdir), std::ios::trunc); bad << "no-tab-here\nok.example\t123\nBAD HOST\t5\nx.example\tabc\n\n"; }
            f = fc::read_failures(fdir);
            CHECK(f.size() == 1 && f["ok.example"] == 123, "malformed failed.tsv lines are skipped");
            // prune never deletes failed.tsv (nor its temp file), only real icon files
            { std::ofstream icon(fc::path_for(fdir, "x.example")); icon << "png"; }
            const size_t pruned = fc::prune(fdir, {});
            CHECK(pruned == 1 && fs::exists(fc::failures_path(fdir)) && !fc::has(fdir, "x.example"), "prune keeps failed.tsv");
            fs::remove_all(fdir, ec);
        }
        fs::remove_all(dir, ec);
    }

    // ==================== SHARED PORT CODE ====================
    {
        namespace port = horeyeus::port;
        const fs::path dir = test_tmp_path("horeyeus_test_port_common");
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        horeyeus::UserConfig cfg;
        horeyeus::keybinds::Keymap keys;
        horeyeus::site_modes::Rules rules;
        const std::string root = dir.string();
        CHECK(port::apply_setting("kb_del:new_tab|ctrl+t", cfg, keys, rules, root).handled && keys.combos("new_tab").empty(),
              "kb_del removes a shortcut");
        CHECK(port::apply_setting("kb_reset_all", cfg, keys, rules, root).handled && keys.action_for("ctrl+t") == "new_tab",
              "kb_reset_all restores the defaults");
        CHECK(port::apply_setting("site_mode_set:example.com=iso", cfg, keys, rules, root).handled &&
                  rules.mode_for("www.example.com") == "iso", "site_mode_set stores a rule");
        horeyeus::site_modes::Rules reread;
        reread.load(root);
        CHECK(reread.mode_for("example.com") == "iso", "Site rules set from the page are saved");
        port::apply_setting("site_ask:0", cfg, keys, rules, root);
        CHECK(!rules.ask && !port::apply_setting("cfg_engine:ddg", cfg, keys, rules, root).handled, "Unknown messages are left to the port");
        CHECK(port::save_recorded_shortcut("reload", "ctrl+t", keys, root).find("removed from \"New tab\"") != std::string::npos &&
                  keys.action_for("ctrl+t") == "reload", "A recorded shortcut moves to the new action");
        CHECK(port::save_recorded_shortcut("reload", "k", keys, root).rfind("Not saved", 0) == 0, "A bare letter is refused as a shortcut");
        CHECK(port::is_altgr(true, true) && !port::is_altgr(true, false) && !port::is_altgr(false, true),
              "AltGr (Ctrl with the right Alt key) types a character and is no shortcut");
        {
            // Two browser processes share one WebView2 data folder: their isolated tabs must never share a profile name.
            const std::string a = port::new_private_profile_prefix(), b = port::new_private_profile_prefix();
            CHECK(a != b && a.rfind("iso", 0) == 0 && a.size() >= 35 && a.size() <= 50 &&
                      std::all_of(a.begin(), a.end(), [](unsigned char ch) { return std::isalnum(ch) || ch == '-'; }),
                  "Isolated tabs use profile names no other browser process has");
        }
        CHECK(port::tor_after_site_mode(true, "iso") && port::tor_after_site_mode(true, "tor") && port::tor_after_site_mode(false, "tor") &&
                  !port::tor_after_site_mode(false, "iso"), "A Tor tab stays on Tor when an isolated site mode is applied");
        {
            // Download folders with non-ASCII letters: UTF-8 text in, the same folder and UTF-8 text out.
            const std::string name = "Sta\xC5\xBE" "en\xC3\xA9 Ji\xC5\x99\xC3\xAD";
            const fs::path folder = dir / horeyeus::UserConfig::path_from_utf8(name);
            fs::create_directories(folder, ec);
            const std::string text = horeyeus::UserConfig::path_to_utf8(folder);
            horeyeus::UserConfig dc;
            dc.download_dir = text;
            CHECK(text.find(name) != std::string::npos && horeyeus::UserConfig::valid_download_dir(text) &&
                      fs::equivalent(dc.download_folder(dir), folder, ec), "A download folder with non-ASCII letters is accepted");
            const fs::path file = port::unique_download_path(folder, "p\xC5\x99\xC3\xADloha.pdf");
            // sanitize_filename keeps ASCII letters only; the folder keeps its own name.
            CHECK(horeyeus::UserConfig::path_to_utf8(file.filename()) == "ploha.pdf" && file.parent_path() == folder &&
                      horeyeus::UserConfig::path_to_utf8(file).find(name) != std::string::npos,
                  "A download lands in the folder with non-ASCII letters");
        }
        // asked, isolate-new-tabs setting, linked pop-up, its opener is isolated
        CHECK(!port::opens_isolated(false, true, true, false) && port::opens_isolated(false, false, true, true),
              "A linked pop-up is isolated exactly when its opener is");
        CHECK(port::opens_isolated(false, true, false, false) && port::opens_isolated(true, false, false, false) &&
                  !port::opens_isolated(false, false, false, false), "Other tabs follow the request and the isolate-new-tabs setting");
        {
            // Split screen: a page's message is answered in the half that sent it, never in the active tab.
            const fs::path src = fs::path(__FILE__).parent_path().parent_path() / "src";
            auto part = [&](const char* file, const char* from, const char* to) {
                std::ifstream in_file(src / file);
                const std::string code((std::istreambuf_iterator<char>(in_file)), std::istreambuf_iterator<char>());
                const size_t a = code.find(from), b = a == std::string::npos ? a : code.find(to, a);
                return b == std::string::npos ? std::string() : code.substr(a, b - a);
            };
            const std::string win = part("browser_ui_windows.cpp", "void handle_message(WinTab* tab", "// ==================== ADDRESS BAR AND ENGINE ERROR");
            const std::string mac = part("browser_ui_macos.mm", "// ==================== CONTROLLER: PAGE-TO-BROWSER MESSAGES", "// ==================== CONTROLLER: SHORTCUTS");
            if (fs::exists(src / "browser_ui_windows.cpp")) {
                CHECK(!win.empty() && !std::regex_search(win, std::regex("[^_a-z]navigate\\(")), "Windows answers page messages in the sending tab");
                CHECK(!mac.empty() && mac.find("impl->navigate(") == std::string::npos, "macOS answers page messages in the sending view");
                const std::string strip = part("browser_ui_macos.mm", "- (void)rebuildTabStrip {", "\n}\n");
                CHECK(strip.find("strip_inline_w") != std::string::npos, "macOS widens the inline tab strip when tabs open or close");
            }
        }

        const port::ApiCall call = port::parse_api_call("perow://market/__api/extensions?t=tok&q=a%20b&bad-key=1&post=1&body=%7B%7D", "tok");
        CHECK(call.ok && call.endpoint == "extensions" && call.query == "q=a%20b" && call.body == "{}", "API calls are parsed and re-encoded");
        CHECK(!port::parse_api_call("perow://market/__api/extensions?t=no", "tok").ok &&
                  !port::parse_api_call("perow://market/__api/admin?t=tok", "tok").ok &&
                  !port::parse_api_call("perow://market/__api/forum?t=", "").ok, "API calls need the token and a known endpoint");

        horeyeus::HoreyeusExtension on, off;
        on.id = "one"; on.name = "One"; on.enabled = true; on.dock_actions = {{"go", "Go now"}};
        off.id = "two"; off.name = "Two"; off.enabled = false;
        const std::vector<horeyeus::HoreyeusExtension> exts = {on, off};
        CHECK(port::find_ext_action("one:go", exts).ext == &exts[0] && port::find_ext_action("one:go", exts).label == "Go now" &&
                  !port::find_ext_action("two:go", exts).ext && !port::find_ext_action("one:');x('", exts).ext,
              "Only valid actions of enabled extensions run");

        CHECK(port::parse_resource_hosts("resources:a.com,,b-c.net,<x>,evil host").size() == 2 &&
                  port::parse_resource_hosts("resources:" + std::string(5000, 'a')).empty(), "Reported hosts are checked");
        CHECK(port::host_in_history("a.com", {"https://a.com/x"}) && !port::host_in_history("b.com", {"https://a.com/x"}), "Visited hosts are found");
        std::vector<horeyeus::DownloadItemInfo> dls(2);
        dls[1].status = "completed";
        port::drop_finished_downloads(dls);
        CHECK(dls.size() == 1 && dls[0].status == "downloading", "Clearing finished downloads keeps the running ones");
        port::TabTrail trail;
        trail.visit("a"); trail.visit("b"); trail.visit("b"); trail.visit("c");
        CHECK(trail.move(1).empty() && trail.move(-1) == "b" && trail.move(-1) == "a" && trail.move(-1).empty(), "Back walks the visited pages");
        trail.visit("d");
        CHECK(trail.peek(1).empty() && trail.peek(-1) == "a", "A new page drops the forward list");
        CHECK(port::mac_key_is_reserved(true, false, false, "q") && port::mac_key_is_reserved(false, false, true, "left") &&
                  port::mac_key_is_reserved(false, true, false, "a") && !port::mac_key_is_reserved(true, false, false, "t") &&
                  !port::mac_key_is_reserved(false, true, false, "tab"), "macOS keeps its own shortcuts");
        std::ofstream(dir / "a.zip") << "x";
        CHECK(port::unique_download_path(dir, "a.zip").filename() == "a-1.zip" && port::unique_download_path(dir, "../../b.txt").parent_path() == dir,
              "Downloads never overwrite a file or leave the folder");
        CHECK(port::key_name_from_windows_vk('T') == "t" && port::key_name_from_windows_vk(0xDC) == "backslash" &&
                  port::key_name_from_windows_vk(0x7A) == "f11" && port::key_name_from_windows_vk(0x11).empty(), "Windows key codes");
        CHECK(port::key_name_from_mac(17, "T") == "t" && port::key_name_from_mac(43, ",") == "comma" && port::key_name_from_mac(48, "\t") == "tab" &&
                  port::key_name_from_mac(103, "").compare("f11") == 0, "macOS key codes");
        fs::remove_all(dir, ec);
    }

    // ==================== QUICK FIND PALETTE ====================
    {
        namespace pal = horeyeus::palette;
        auto q = pal::parse_query("> close tab");
        CHECK(q.filter == pal::Filter::Actions && q.text == "close tab", "'>' selects actions and trims the rest");
        CHECK(pal::parse_query("@git").filter == pal::Filter::Tabs && pal::parse_query("*").filter == pal::Filter::Bookmarks &&
                  pal::parse_query("#x").filter == pal::Filter::History && pal::parse_query("  plain ").filter == pal::Filter::All &&
                  pal::parse_query("plain").text == "plain" && pal::parse_query("@").text.empty(),
              "prefixes @ * # pick tabs, bookmarks, history; plain text and a bare prefix parse");

        // Ranking: prefix > word start > substring > fuzzy; case-insensitive.
        const std::vector<pal::Item> items = {
            {"Reopen closed tab", "", 0},   // 0: "tab" at a word start
            {"Table of contents", "", 0},   // 1: prefix
            {"Wastable", "", 0},            // 2: substring
            {"Toggle all bars", "", 0},     // 3: fuzzy (t..a..b)
            {"Unrelated", "", 0},           // 4: no match
        };
        const auto order = pal::rank(items, "TAB");
        CHECK(order == std::vector<size_t>({1, 0, 2, 3}), "rank(): prefix, word start, substring, fuzzy, no match dropped");
        CHECK(pal::rank(items, "tab", 2) == std::vector<size_t>({1, 0}), "rank() honours the cap");

        // Ties keep source order; an empty query keeps everything in source order.
        const std::vector<pal::Item> same = {{"alpha one", "", 0}, {"alpha two", "", 0}, {"alpha three", "", 0}};
        CHECK(pal::rank(same, "alpha") == std::vector<size_t>({0, 1, 2}), "rank(): equal scores keep source order");
        CHECK(pal::rank(items, "") == std::vector<size_t>({0, 1, 2, 3, 4}), "rank(): empty query lists everything in source order");
        std::vector<pal::Item> many;
        for (int i = 0; i < 100; ++i) many.push_back({"tab " + std::to_string(i), "", 0});
        CHECK(pal::rank(many, "").size() == pal::kMaxResults && pal::rank(many, "tab").size() == pal::kMaxResults,
              "rank(): results are capped at kMaxResults");

        // Several words must all match; the address counts, without scheme and www.
        const std::vector<pal::Item> pages = {
            {"News front page", "https://www.example.org/news", 0},
            {"Docs", "https://github.com/user/repo", 0},
            {"Github Desktop", "https://desktop.github.com/", 0},
        };
        CHECK(pal::rank(pages, "git") == std::vector<size_t>({2, 1}), "rank(): title prefix beats an address word start; 'https' is ignored");
        CHECK(pal::rank(pages, "https").empty(), "the scheme is not matchable");
        CHECK(pal::rank(pages, "repo user") == std::vector<size_t>({1}) && pal::rank(pages, "news zzz").empty(),
              "rank(): every word must match");
        CHECK(pal::rank(pages, "example") == std::vector<size_t>({0}) && pal::rank(pages, "www").empty(),
              "rank(): www. is not part of the address");

        // A floor keeps a row another ranker already picked, below real matches.
        const std::vector<pal::Item> floor = {{"zzz", "http://x.test/", 300}, {"abc", "", 0}, {"abcd", "", 0}};
        CHECK(pal::rank(floor, "abc") == std::vector<size_t>({1, 2, 0}) , "rank(): floor_score rows stay listed but rank low");
        CHECK(pal::score({"Reader mode", "", 0}, "rm") == pal::kScoreFuzzy && pal::score({"x", "", 0}, "q") == 0,
              "score(): fuzzy needs letters in order; no match scores 0");
    }

    // ==================== REBINDABLE SHORTCUTS ====================
        // Rebindable shortcuts (keybinds.hpp): canonical form, display, several per action, conflicts, taps.
        {
            namespace kb = horeyeus::keybinds;
            CHECK(kb::canonical("Shift+Ctrl+T") == "ctrl+shift+t" && kb::canonical("ctrl+,") == "ctrl+comma" &&
                      kb::canonical("Ctrl++") == "ctrl+plus" && kb::canonical("Right Shift") == "shift_r" &&
                      kb::canonical("ctrl+shift_r").empty() && kb::canonical("ctrl+").empty(),
                  "canonical() normalizes combos and refuses modifier-only combos with other modifiers");
            CHECK(kb::display("ctrl+shift+t") == "Ctrl+Shift+T" && kb::display("shift_r") == "Right Shift" &&
                      kb::display("ctrl+comma") == "Ctrl+,", "display() renders readable combos");
            CHECK(!kb::is_safe("t") && !kb::is_safe("shift+a") && !kb::is_safe("space") && kb::is_safe("f5") &&
                      kb::is_safe("ctrl+k") && kb::is_safe("shift_r"), "is_safe() refuses combos that break typing");
            kb::Keymap km;
            CHECK(km.match(true, false, false, false, "t") == "new_tab" && km.match(true, false, true, false, "T") == "reopen_tab" &&
                      km.match(true, false, true, false, "ISO_Left_Tab") == "prev_tab" && km.match(true, false, true, false, "plus") == "zoom_in",
                  "Default shortcuts match, incl. Shift fallback for Ctrl++");
            CHECK(km.action_for("shift_r") == "tab_switcher", "Right Shift tap opens the tab switcher by default");
            CHECK(km.add("new_tab", "Ctrl+K") && km.add("new_tab", "ctrl+n") && km.combos("new_tab").size() == 3,
                  "An action can have several shortcuts");
            CHECK(km.add("find", "ctrl+t") && km.match(true, false, false, false, "t") == "find" &&
                      km.combos("new_tab").size() == 2, "A reused combo moves to the new action");
            CHECK(!km.add("find", "x") && !km.add("nope", "ctrl+y"), "Unsafe combos and unknown actions are refused");
            CHECK(km.remove("new_tab", "Ctrl+K") && km.combos("new_tab").size() == 1, "Shortcuts can be removed");
            kb::Keymap km2; km2.parse(km.serialize());
            CHECK(km2.combos("new_tab") == km.combos("new_tab") && km2.match(true, false, false, false, "t") == "find",
                  "Keymap round-trips through keybinds.ini");
            CHECK(kb::find_action("pin_tab") && kb::Keymap().combos("pin_tab").size() == 1 && kb::Keymap().combos("pin_tab")[0] == "ctrl+shift+p" &&
                      kb::Keymap().match(true, false, true, false, "p") == "pin_tab",
                  "Pin or unpin tab is bound to Ctrl+Shift+P");
            km2.reset_all();
            CHECK(km2.match(true, false, false, false, "t") == "new_tab", "reset_all restores defaults");
        }

        // ==================== SITE MODES ====================
        // Site modes (site_modes.hpp): parent-domain rules, no TLD match, ini round-trip, base domain.
        {
            namespace sm = horeyeus::site_modes;
            sm::Rules r;
            CHECK(r.ask && r.should_ask("example.com"), "New sites ask by default");
            CHECK(r.set("Example.COM", "tor") && r.mode_for("www.example.com") == "tor" && r.mode_for("a.b.example.com") == "tor",
                  "A rule for example.com covers its subdomains");
            r.set("mail.example.com", "iso");
            CHECK(r.mode_for("mail.example.com") == "iso" && r.mode_for("x.mail.example.com") == "iso",
                  "The closest rule wins");
            CHECK(r.mode_for("other.com").empty() && r.mode_for("com").empty(), "Unrelated hosts and bare TLDs never match");
            CHECK(!r.should_ask("example.com"), "Sites with a rule are not asked about");
            CHECK(!r.set("example.com", "weird") && !r.set("bad host!", "iso"), "Invalid modes and hosts are refused");
            r.ask = false;
            sm::Rules r2; r2.parse(r.serialize());
            CHECK(!r2.ask && r2.mode_for("example.com") == "tor" && r2.mode_for("mail.example.com") == "iso",
                  "Site modes round-trip through site_modes.ini");
            CHECK(sm::host_of_url("https://user@Sub.Example.com:8443/x?y") == "sub.example.com" &&
                      sm::host_of_url("perow://settings/").empty() && sm::host_of_url("ftp://x.com").empty(),
                  "host_of_url keeps only http(s) hosts");
            CHECK(sm::base_domain("a.b.example.com") == "example.com" && sm::base_domain("shop.x.co.uk") == "x.co.uk" &&
                      sm::base_domain("example.com") == "example.com" && sm::base_domain("192.168.1.5") == "192.168.1.5",
                  "base_domain finds the registrable domain");
            const fs::path sd = tmp_root / "horeyeus-site-modes-test";
            fs::remove_all(sd, ec);
            r.save(sd.string());
            sm::Rules r3; r3.load(sd.string());
            CHECK(r3.mode_for("example.com") == "tor", "site_modes.ini save/load");
            fs::remove_all(sd, ec);
        }

        // ==================== CORNER STYLES ====================
        // Themes -> Corners (corner_style.hpp): theme default changes nothing; square/round/angled apply.
        {
            namespace corners = horeyeus::corners;
            horeyeus::UserConfig cc;
            CHECK(cc.corner_style == "round", "corner_style must default to round");
            cc.import_config_text("corner_style=angle-l\n");
            CHECK(cc.corner_style == "angle-l", "corner_style=angle-l should load from config text");
            cc.import_config_text("corner_style=wobbly\n");
            CHECK(cc.corner_style == "round", "Unknown corner_style falls back to round");
            cc.import_config_text("corner_style=theme\n");
            CHECK(cc.corner_style == "round", "Legacy corner_style=theme loads as round");
            CHECK(corners::style_from_uri("perow://settings/?tab=themes&corners=round#corners") == "round",
                  "corners= parsed from settings URI");
            CHECK(corners::style_from_uri("perow://settings/?xcorners=round").empty(), "xcorners= must not match");
            CHECK(corners::style_from_uri("perow://settings/?corners=blob").empty(), "Unknown corner style ignored");
            const std::string pg = "<html><head><style>.a{}</style></head><body></body></html>";
            CHECK(corners::apply_to_page(pg, "") == pg, "An empty corner style leaves built-in pages unchanged");
            const std::string sq = corners::apply_to_page(pg, "square");
            CHECK(sq.find("horeyeus-corners") != std::string::npos && sq.find("horeyeus-corners") < sq.find("</head>") &&
                      sq.find("border-radius:0!important") != std::string::npos,
                  "Square injects a radius reset before </head>");
            CHECK(corners::page_css("round").empty() && corners::apply_to_page(pg, "round") == pg, "Round keeps the shapes of the pages");
            CHECK(corners::page_css("angle-s").find("--hx-cut:4px") != std::string::npos &&
                      corners::page_css("angle-l").find("--hx-cut:9px") != std::string::npos &&
                      corners::page_css("angle-l").find("clip-path:polygon(") != std::string::npos,
                  "Angled styles cut corners with small/large clip-path polygons");
            CHECK(corners::gtk_css("", 1.0).empty(), "An empty corner style adds no GTK frame CSS");
            CHECK(corners::gtk_css("square", 1.0).find("border-radius: 0px") != std::string::npos &&
                      corners::gtk_css("round", 1.0).find("border-radius: 8px") != std::string::npos,
                  "GTK frame CSS follows the chosen corner style");
            horeyeus::UserConfig sc2; sc2.corner_style = "round";
            const std::string settings_html = horeyeus::build_settings_page_html(sc2, horeyeus::ExtensionsManager(), "themes");
            CHECK(settings_html.find("corners=angle-s") != std::string::npos &&
                      settings_html.find("corners=square") != std::string::npos,
                  "Themes tab lists the corner options");
            // Every old tab id still opens the right section of the rebuilt settings page.
            horeyeus::UserConfig tabcfg;
            const horeyeus::ExtensionsManager tabext;
            const std::vector<std::pair<std::string, std::string>> tab_map = {
                {"general", "general"},   {"themes", "appearance"},    {"reskins", "appearance"}, {"corners", "appearance"},
                {"appearance", "appearance"}, {"privacy", "privacy"},  {"site-modes", "privacy"}, {"browsing", "browsing"},
                {"account", "account"},   {"extensions", "extensions"}, {"shortcuts", "shortcuts"}, {"advanced", "advanced"},
                {"no-such-tab", "general"}};  // "beta" depends on the developer flag
            for (const auto& [old_id, section] : tab_map) {
                const std::string page = horeyeus::build_settings_page_html(tabcfg, tabext, old_id);
                CHECK(page.find("id=\"sec-" + section + "\" class=\"sec active\"") != std::string::npos,
                      "Old settings tab id '" + old_id + "' must open section '" + section + "'");
                size_t actives = 0;
                for (size_t at = page.find("class=\"sec active\""); at != std::string::npos; at = page.find("class=\"sec active\"", at + 1)) ++actives;
                CHECK(actives == 1, "Exactly one settings section is active for tab '" + old_id + "'");
            }
            const std::string side = horeyeus::build_settings_page_html(tabcfg, tabext, "general");
            CHECK(side.find("id=\"s-q\"") != std::string::npos && side.find("data-keywords=") != std::string::npos &&
                      side.find("Privacy and security") != std::string::npos && side.find("Tabs and browsing") != std::string::npos &&
                      side.find("Account and sync") != std::string::npos,
                  "Settings sidebar offers search and the eight sections");
            CHECK(side.find("id=\"hy-saved\"") != std::string::npos, "Settings page has the Saved confirmation toast");
            {
                horeyeus::UserConfig wb;
                CHECK(wb.linux_window_buttons, "Linux window buttons are on by default");
                CHECK(wb.tab_min_size == "tiny" && wb.tab_close_button == "hover", "Tab size and close button defaults");
                CHECK(wb.tab_drag_mode == "animated", "Dragging tabs rearranges them live, with animation, by default");
                for (const char* mode : {"off", "instant", "animated"}) {
                    horeyeus::UserConfig from, to;
                    CHECK(from.set_tab_drag_mode(mode), "Tab drag setting accepts its three choices");
                    to.tab_drag_mode = "other";
                    to.import_config_text(from.export_config_text());
                    CHECK(to.tab_drag_mode == mode, "Tab drag setting survives export and import");
                    const std::string drag_ini = (test_tmp_path("perow-test-tabdrag.ini")).string();
                    from.save(drag_ini);
                    horeyeus::UserConfig loaded;
                    loaded.tab_drag_mode = "other";
                    loaded.load(drag_ini);
                    std::remove(drag_ini.c_str());
                    CHECK(loaded.tab_drag_mode == mode, "Tab drag setting survives save and load");
                }
                CHECK(!wb.set_tab_drag_mode("sideways") && wb.tab_drag_mode == "animated", "Invalid tab drag setting is ignored");
                horeyeus::UserConfig tc;
                tc.import_config_text("tab_min_size=small\ntab_close_button=always\n");
                horeyeus::UserConfig tc2;
                tc2.import_config_text(tc.export_config_text());
                CHECK(tc2.tab_min_size == "small" && tc2.tab_close_button == "always", "Tab options survive export and import");
                const std::string tab_ini = (test_tmp_path("perow-test-tabs.ini")).string();
                tc.save(tab_ini);
                horeyeus::UserConfig tc3;
                tc3.load(tab_ini);
                std::remove(tab_ini.c_str());
                CHECK(tc3.tab_min_size == "small" && tc3.tab_close_button == "always", "Tab options survive save and load");
                tc2.import_config_text("tab_min_size=huge\ntab_close_button=\n");
                CHECK(tc2.tab_min_size == "small" && tc2.tab_close_button == "always", "Invalid tab options are ignored");
#if defined(__linux__) && !defined(__APPLE__)
                CHECK(horeyeus::build_settings_page_html(wb, horeyeus::ExtensionsManager()).find("cfg_winbtn") != std::string::npos,
                      "Linux settings offer the window-buttons switch");
#endif
#if !defined(_WIN32)
                const std::string tab_page = horeyeus::build_settings_page_html(tc, horeyeus::ExtensionsManager());
                CHECK(tab_page.find("data-post=\"cfg_tab_min\"") != std::string::npos &&
                          tab_page.find("data-post=\"cfg_tab_close\"") != std::string::npos &&
                          tab_page.find("data-post=\"cfg_tab_drag\"") != std::string::npos,
                      "Linux and macOS settings offer the tab size, close button and tab drag choices");
#endif
            }
            {
                horeyeus::UserConfig sa;
                CHECK(sa.suggestion_animation_enabled, "suggestion_animation_enabled defaults to on");
                CHECK(horeyeus::build_settings_page_html(sa, horeyeus::ExtensionsManager()).find("cfg_suganim") != std::string::npos,
                      "Settings offer the Animate suggestions switch on every platform");
            }

            // First-run onboarding: shown only while beta.prompted is false (callers pass !prompted).
            horeyeus::UserConfig fresh;
            CHECK(!fresh.beta.prompted, "A fresh config has not been prompted yet");
            const std::string onboarding = horeyeus::build_reskins_page_html(fresh, !fresh.beta.prompted);
            CHECK(onboarding.find("data-step=\"welcome\"") != std::string::npos && onboarding.find("data-step=\"done\"") != std::string::npos &&
                      onboarding.find("data-step=\"5\"") == std::string::npos && onboarding.find("class=\"dots\"") != std::string::npos &&
                      onboarding.find("Welcome to PEROW") != std::string::npos && onboarding.find("name=\"engine\"") != std::string::npos &&
                      onboarding.find("name=\"mode\"") != std::string::npos && onboarding.find("Start browsing") != std::string::npos &&
                      onboarding.find("data-skip") != std::string::npos,
                  "Fresh config renders the 8-step skippable setup walkthrough");
            CHECK(onboarding.find("reskins_done") != std::string::npos && onboarding.find("reskins_install:") != std::string::npos &&
                      onboarding.find("reskin_switch:") != std::string::npos && onboarding.find("cfg_theme:") != std::string::npos &&
                      onboarding.find("cfg_engine:") != std::string::npos && onboarding.find("text-transform:uppercase") == std::string::npos,
                  "Onboarding finishes through the same bridge calls as the old chooser");
            horeyeus::UserConfig seen;
            seen.beta.prompted = true;
            const std::string reskins_page = horeyeus::build_reskins_page_html(seen, !seen.beta.prompted);
            CHECK(reskins_page.find("data-step=\"1\"") == std::string::npos && reskins_page.find("Welcome to PEROW") == std::string::npos &&
                      reskins_page.find("id=\"rk\"") != std::string::npos,
                  "An already-prompted config shows the Reskins page, never the onboarding");
        }

        // ==================== BUILT-IN PAGE LANGUAGES ====================
        // Built-in page languages (ui_i18n.hpp): English default, seed hand-off, URL switch, injection.
        {
            namespace ui_i18n = horeyeus::ui_i18n;
            horeyeus::UserConfig lc;
            CHECK(lc.ui_language == "en", "ui_language must default to English (US)");
            lc.import_config_text("ui_language=fr\n");
            CHECK(lc.ui_language == "fr", "ui_language=fr should load from config text");
            lc.import_config_text("ui_language=xx\n");
            CHECK(lc.ui_language == "en", "Unknown ui_language must fall back to English");
            CHECK(ui_i18n::lang_from_uri("perow://settings/?lang=de") == "de", "lang= parsed from settings URI");
            CHECK(ui_i18n::lang_from_uri("perow://settings/?tab=themes&lang=zh") == "zh", "lang= parsed after other params");
            CHECK(ui_i18n::lang_from_uri("perow://settings/?slang=fr").empty(), "slang= must not match lang=");
            CHECK(ui_i18n::lang_from_uri("perow://settings/?lang=xx").empty(), "Unsupported lang ignored");
            const std::string page = "<!doctype html><html><head><title>T</title></head><body>Hi</body></html>";
            CHECK(ui_i18n::localize(page, "en", false) == page, "English pages must be served unchanged");
            const std::string fr = ui_i18n::localize(page, "fr", false);
            CHECK(fr.find("__HOREYEUS_FORCE_LANG__=\"fr\"") != std::string::npos && fr.find("__HOREYEUS_I18N__") != std::string::npos,
                  "French pages get the forced language and dictionary");
            const std::string en_settings = ui_i18n::localize(page, "en", true);
            CHECK(en_settings.find("__HOREYEUS_LANG_URL__") != std::string::npos && en_settings.find("__HOREYEUS_I18N__=") == std::string::npos,
                  "English settings page gets the language picker but no dictionary");
            const fs::path lang_dir = tmp_root / "horeyeus-language-seed-test";
            fs::remove_all(lang_dir, ec);
            fs::create_directories(lang_dir, ec);
            { std::ofstream lf(lang_dir / "language.seed", std::ios::binary); lf << "RU\n"; }
            horeyeus::UserConfig sc;
            CHECK(ui_i18n::consume_language_seed(sc, lang_dir.string()) && sc.ui_language == "ru",
                  "language.seed should set ui_language");
            CHECK(!fs::exists(lang_dir / "language.seed"), "language.seed must be deleted after consumption");
            fs::remove_all(lang_dir, ec);
        }

        // ==================== RESKIN RUNTIME ====================
        // Reskin seed consumption, vote validation, and JSON payload builder (reskin_runtime.hpp).
        {
            namespace reskin = horeyeus::reskin;
            const fs::path seed_dir = tmp_root / "horeyeus-reskin-seed-test";
            fs::remove_all(seed_dir, ec);
            fs::create_directories(seed_dir, ec);
            {
                std::ofstream sf(reskin::seed_path(seed_dir.string()), std::ios::binary);
                sf << "installed=classic,atrium,lagoon\nactive=lagoon\nvote=1\n";
            }
            horeyeus::UserConfig scfg;
            CHECK(reskin::consume_seed_file(scfg, seed_dir.string()),
                  "consume_seed_file should read and consume reskins.seed");
            CHECK(!fs::exists(reskin::seed_path(seed_dir.string())),
                  "reskins.seed must be deleted after consumption");
            CHECK(scfg.beta.is_installed("atrium") && scfg.beta.is_installed("lagoon") &&
                      scfg.beta.preset == "lagoon" && scfg.beta.prompted && scfg.beta.vote_consent &&
                      scfg.has_custom_theme && scfg.custom_theme_label == "Sandbar Lagoon",
                  "Seed file should install picks, activate target preset/theme, and mark prompted");
            fs::remove_all(seed_dir, ec);

            CHECK(!reskin::parse_vote_payload("lagoon:classic,lagoon").ok,
                  "Vote without trailing :1 consent must fail");
            CHECK(!reskin::parse_vote_payload("bogus:classic:1").ok,
                  "Vote with unknown favourite id must fail");
            const reskin::VoteRequest vr = reskin::parse_vote_payload("lagoon:classic,walnut:1");
            CHECK(vr.ok && vr.favourite == "lagoon" && vr.picks.size() == 3 && vr.picks[0] == "lagoon",
                  "Valid vote payload should succeed and include favourite in picks");

            CHECK(reskin::build_vote_json("short", "lagoon", {"lagoon"}, "2.0.0").empty(),
                  "Invalid vote_id must return empty JSON");
            const std::string vj = reskin::build_vote_json(
                "0123456789abcdef0123456789abcdef", "lagoon", {"lagoon", "walnut"}, "2.0.0");
            CHECK(vj.find("\"vote_id\":\"0123456789abcdef0123456789abcdef\"") != std::string::npos &&
                      vj.find("\"favourite\":\"lagoon\"") != std::string::npos &&
                      vj.find("\"picks\":[\"lagoon\",\"walnut\"]") != std::string::npos &&
                      vj.find("\"version\":\"2.0.0\"") != std::string::npos,
                  "Vote JSON builder should produce valid JSON payload");
        }

    // run_core_config_tests leaves HOREYEUS_DEV set and the sections above run with it: main()'s value goes back now.
#if defined(_WIN32)
    _putenv_s("HOREYEUS_DEV", g_saved_horeyeus_dev.c_str());
#else
    if (g_saved_horeyeus_dev.empty()) unsetenv("HOREYEUS_DEV");
    else setenv("HOREYEUS_DEV", g_saved_horeyeus_dev.c_str(), 1);
#endif
    return 0;
}
