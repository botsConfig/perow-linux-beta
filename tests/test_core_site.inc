// Site data, history, account, updater, legacy names and tab drag.
static int run_core_site_tests() {
    std::error_code ec;
    // ==================== SITE DATA, HISTORY, ACCOUNT, EXTRA PAGES, UPDATER ====================
    // HOR EYE US: Per-site data saving, History, Unified Account, Extra UI pages, and Auto-Updater
    {
        std::error_code ec;
        const fs::path tmp_hyu = test_tmp_path("horeyeus_test_horeyeus");
        fs::remove_all(tmp_hyu, ec);
        fs::create_directories(tmp_hyu, ec);

        // 1. Per-site saved data & history
        CHECK(horeyeus::PrivacyManager::extract_site_host("https://Sub.Example.org:8443/path?x=1") == "sub.example.org",
              "extract_site_host should normalize lower-case hostname");
        horeyeus::PrivacyManager pm2;
        pm2.init_directories((tmp_hyu / "privacy").string());
        CHECK(pm2.save_site_data("https://docs.example.org/page", "{\"theme\":\"gold\",\"n\":\"1\"}"),
              "save_site_data should persist chosen host and localStorage snapshot");
        CHECK(pm2.is_site_saved("docs.example.org") && pm2.saved_sites().size() == 1 &&
                  pm2.saved_sites()[0] == "docs.example.org",
              "Saved site should appear in saved_sites()");
        CHECK(pm2.load_site_storage_snapshot("docs.example.org").find("gold") != std::string::npos,
              "Loaded site snapshot should preserve saved JSON");
        CHECK(pm2.build_site_storage_restore_script("https://docs.example.org/other")
                      .find("localStorage.setItem") != std::string::npos,
              "Saved site restore script should re-hydrate localStorage");
        CHECK(pm2.remove_saved_site("docs.example.org") && !pm2.is_site_saved("docs.example.org"),
              "remove_saved_site should forget site");
        pm2.save_site_data("one.example");
        pm2.save_site_data("two.example");
        CHECK(pm2.clear_all_saved_sites() == 2 && pm2.saved_sites().empty(),
              "clear_all_saved_sites should remove all whitelisted hosts");
        CHECK(pm2.save_site_domain("example.net") && pm2.is_site_saved("https://a.b.example.net/x") &&
                  pm2.is_site_saved("example.net") && !pm2.is_site_saved("notexample.net") && !pm2.is_site_saved("example.org"),
              "Whole-domain saving covers the domain and its subdomains only");
        CHECK(pm2.remove_saved_domain("example.net") && !pm2.is_site_saved("a.example.net"),
              "remove_saved_domain forgets the whole-domain entry");
        pm2.record_history("https://horeyeus.com/");
        CHECK(pm2.history().size() == 1, "record_history should log standard session URLs");
        pm2.clear_history();
        CHECK(pm2.history().empty(), "clear_history should clear recorded session URLs");

        // 2. Unified Project Account persistence & export isolation
        const std::string acc_dir = (tmp_hyu / "account").string();
        horeyeus::AccountSession acc;
        acc.username = "horus_dev";
        acc.token = "tok_secret_99";
        acc.karma = 42;
        acc.api_origin = "https://horeyeus.com";
        CHECK(horeyeus::save_account_session(acc, acc_dir),
              "save_account_session should persist account.ini");
        horeyeus::AccountSession loaded_acc = horeyeus::load_account_session(acc_dir);
        CHECK(loaded_acc.is_signed_in() && loaded_acc.username == "horus_dev" &&
                  loaded_acc.token == "tok_secret_99" && loaded_acc.karma == 42,
              "load_account_session should round-trip username, token, and karma");
        horeyeus::UserConfig clean_cfg;
        CHECK(clean_cfg.export_config_text().find("tok_secret_99") == std::string::npos,
              "config.ini export must never contain account auth tokens");
        horeyeus::clear_account_session(acc_dir);
        CHECK(!horeyeus::load_account_session(acc_dir).is_signed_in(),
              "clear_account_session should remove persisted session");

        // 3. Built-in Extra Pages & PEROW mark
        const std::string mark_svg = horeyeus::build_horeyeus_mark_svg(64);
        CHECK(mark_svg.find("aria-label=\"PEROW eye mark\"") != std::string::npos &&
                  mark_svg.find("width=\"64\" height=\"64\"") != std::string::npos &&
                  mark_svg.find("<svg") != std::string::npos,
              "build_horeyeus_mark_svg should emit an accessible, correctly sized SVG mark");
        std::vector<horeyeus::DownloadItemInfo> dls = {
            {1, "perow.tar.gz", "https://example.org/dl", (tmp_hyu / "dl.tar.gz").string(), "completed", 1.0, 2048},
        };
        CHECK(horeyeus::build_downloads_page_html(dls, clean_cfg).find("perow.tar.gz") != std::string::npos,
              "Downloads page should render tracked download items");
        CHECK(horeyeus::build_history_page_html({"https://example.com"}, clean_cfg).find("https://example.com") !=
                  std::string::npos,
              "History page should render visited URLs");
        CHECK(horeyeus::build_account_page_html(acc, clean_cfg).find("@horus_dev") != std::string::npos &&
                  horeyeus::build_account_page_html(acc, clean_cfg).find("Karma: 42") != std::string::npos,
              "Account page should render active session username and karma");
        {
            // Redesign: every built-in page shares page_base_css (Inter, tokens) and never shouts in capitals.
            const std::string shared_marker = "--font:Inter";
            const std::string pages[] = {horeyeus::build_downloads_page_html(dls, clean_cfg),
                                         horeyeus::build_history_page_html({"https://example.com"}, clean_cfg),
                                         horeyeus::build_account_page_html(acc, clean_cfg),
                                         horeyeus::build_reskins_page_html(clean_cfg, false)};
            bool shared = true, no_caps = true;
            for (const auto& pg : pages) {
                shared = shared && pg.find(shared_marker) != std::string::npos;
                no_caps = no_caps && pg.find("text-transform:uppercase") == std::string::npos;
            }
            CHECK(shared, "Downloads, history, account and reskins pages use the shared stylesheet");
            CHECK(no_caps, "Built-in pages use sentence case, not text-transform:uppercase");
        }

        // 4. Auto-Updating Launcher (horeyeus::updater)
        CHECK(horeyeus::updater::sha256_string("") ==
                  "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
              "SHA-256 empty NIST vector must match");
        CHECK(horeyeus::updater::sha256_string("abc") ==
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
              "SHA-256 'abc' NIST vector must match");
        const fs::path hash_sample = tmp_hyu / "sample.bin";
        {
            std::ofstream hf(hash_sample, std::ios::binary | std::ios::trunc);
            hf << "abc";
        }
        CHECK(horeyeus::updater::sha256_file(hash_sample) ==
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
              "sha256_file must match SHA-256 of file contents");
        CHECK(horeyeus::updater::compare_semver("2.0.1", "2.0.0") > 0 &&
                  horeyeus::updater::compare_semver("2.0.0", "2.0.0") == 0 &&
                  horeyeus::updater::compare_semver("1.9.9", "2.0.0") < 0,
              "compare_semver must order semantic versions accurately");
        CHECK(horeyeus::updater::is_safe_update_url("https://horeyeus.com/api/releases") &&
                  horeyeus::updater::is_safe_update_url("http://127.0.0.1:8080/r") &&
                  !horeyeus::updater::is_safe_update_url("file:///etc/passwd") &&
                  !horeyeus::updater::is_safe_update_url("https://bad url;rm"),
              "is_safe_update_url must enforce https/loopback and block unsafe URLs");

        const std::string mock_manifest =
            R"({"editions":{"base":{"version":"2.4.0","downloads":{"linux":{"file":"horeyeus-base-1.0.0-linux-x86_64.tar.gz","url":"https://horeyeus.com/api/download?edition=base&os=linux","sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"}}}}})";
        horeyeus::updater::ReleaseManifest parsed =
            horeyeus::updater::parse_release_manifest(mock_manifest, "linux");
        CHECK(parsed.valid() && parsed.version == "2.4.0" && parsed.sha256.size() == 64 &&
                  parsed.file == "horeyeus-base-1.0.0-linux-x86_64.tar.gz",
              "parse_release_manifest must parse unified /api/releases JSON shape");

        const fs::path tampered_pkg = tmp_hyu / "tampered.tar.gz";
        {
            std::ofstream tf(tampered_pkg, std::ios::binary | std::ios::trunc);
            tf << "corrupted payload";
        }
        std::string upd_err;
        CHECK(!horeyeus::updater::apply_update_package(tampered_pkg, parsed, tmp_hyu / "bin",
                                                       (tmp_hyu / "upd_data").string(), upd_err) &&
                  !fs::exists(tampered_pkg),
              "apply_update_package must reject checksum mismatches and remove tampered packages");

        const fs::path bin_dir = tmp_hyu / "launcher_bin";
        const fs::path upd_data = tmp_hyu / "launcher_data";
#ifdef _WIN32
        const std::string expected_bin_name = "perow.exe";
#else
        const std::string expected_bin_name = "perow";
#endif
        CHECK(horeyeus::updater::resolve_browser_binary(bin_dir, upd_data.string()) == (bin_dir / expected_bin_name),
              "resolve_browser_binary should fall back to sibling binary before an update is staged");
        fs::create_directories(upd_data / "app", ec);
        {
            std::ofstream bf(upd_data / "app" / expected_bin_name, std::ios::binary | std::ios::trunc);
            bf << "stub";
        }
        CHECK(horeyeus::updater::write_installed_version(upd_data.string(), "999.0.0", parsed.sha256),
              "write_installed_version should record staged version metadata");
        CHECK(horeyeus::updater::resolve_browser_binary(bin_dir, upd_data.string()) ==
                  (upd_data / "app" / expected_bin_name),
              "resolve_browser_binary should launch staged app binary when newer version is recorded");

        {
            const std::string cur_ver = horeyeus::updater::kHorEyeUsVersion;
            const std::string old_sha(64, 'a');
            const std::string new_sha(64, 'b');
            horeyeus::updater::ReleaseManifest eq_man{cur_ver, "https://horeyeus.com/api/download?edition=base&os=linux", new_sha, "horeyeus-base-1.0.0-linux-x86_64.tar.gz"};
            horeyeus::updater::ReleaseManifest newer_man{"999.0.0", "https://horeyeus.com/api/download?edition=base&os=linux", new_sha, "horeyeus-base-1.0.0-linux-x86_64.tar.gz"};
            horeyeus::updater::ReleaseManifest older_man{"0.1.0", "https://horeyeus.com/api/download?edition=base&os=linux", new_sha, "horeyeus-base-1.0.0-linux-x86_64.tar.gz"};
            CHECK(horeyeus::updater::should_apply_update(newer_man, cur_ver, new_sha),
                  "should_apply_update must return true for newer semver");
            CHECK(!horeyeus::updater::should_apply_update(eq_man, cur_ver, ""),
                  "should_apply_update must not trigger on fresh install with equal version and empty installed_sha");
            CHECK(!horeyeus::updater::should_apply_update(eq_man, cur_ver, new_sha),
                  "should_apply_update must return false when equal version matches installed_sha");
            CHECK(horeyeus::updater::should_apply_update(eq_man, cur_ver, old_sha),
                  "should_apply_update must detect same-version rebuilds when installed_sha differs");
            CHECK(!horeyeus::updater::should_apply_update(older_man, cur_ver, old_sha),
                  "should_apply_update must return false for older semver");

            const fs::path stale_dir = tmp_hyu / "stale_ver_data";
            CHECK(horeyeus::updater::write_installed_version(stale_dir.string(), "2.0.0", old_sha),
                  "write_installed_version should persist stale version fixture");
            CHECK(horeyeus::updater::read_installed_version(stale_dir.string()) == cur_ver,
                  "read_installed_version must not downgrade below built-in kHorEyeUsVersion");
            CHECK(horeyeus::updater::read_installed_sha256(stale_dir.string()).empty(),
                  "read_installed_sha256 must ignore sha256 recorded for versions older than kHorEyeUsVersion");

            const fs::path rec_dir = tmp_hyu / "rec_ver_data";
            CHECK(horeyeus::updater::write_installed_version(rec_dir.string(), "999.0.0", new_sha),
                  "write_installed_version should persist newer version fixture");
            CHECK(horeyeus::updater::read_installed_version(rec_dir.string()) == "999.0.0" &&
                      horeyeus::updater::read_installed_sha256(rec_dir.string()) == new_sha,
                  "read_installed_version and read_installed_sha256 must return recorded newer metadata");
        }

        fs::remove_all(tmp_hyu, ec);
    }

    // ==================== LEGACY COMPATIBILITY ====================
    // Legacy (pre-rename) compatibility: saved URLs, prowseir:// links, data dir, extension + bridge aliases
    {
        const std::string cur(horeyeus::kDefaultOrigin);
        const std::string old(horeyeus::kLegacyOrigin);
        CHECK(horeyeus::migrate_legacy_url(old + "/forum") == cur + "/forum", "Legacy origin URL should map to current origin");
        CHECK(horeyeus::migrate_legacy_url(old) == cur, "Bare legacy origin should map to current origin");
        CHECK(horeyeus::migrate_legacy_url(old + ".evil.com/x") == old + ".evil.com/x",
              "Look-alike host must not be rewritten");
        CHECK(horeyeus::migrate_legacy_url("PROWSEIR://notes/") == "perow://notes/", "Legacy scheme should map case-insensitively");
        CHECK(horeyeus::migrate_legacy_url("https://example.org/prowseir://x") == "https://example.org/prowseir://x",
              "Unrelated URLs must stay untouched");

        horeyeus::UserConfig nav_cfg;
        CHECK(horeyeus::normalize_browser_input("prowseir://settings/", nav_cfg) == "perow://settings/",
              "Old prowseir:// bookmarks should open the matching built-in page");

        horeyeus::UserConfig lc;
        lc.import_config_text("homepage=prowseir://home/\nextensions_store_url=" + old + "/extensions\nforum_url=" + old +
                              "/forum\nupdate_manifest_url=" + old + "/api/releases\n");
        CHECK(lc.homepage == "perow://home/" && lc.extensions_store_url == cur + "/extensions" &&
                  lc.forum_url == cur + "/forum" && lc.update_manifest_url == cur + "/api/releases",
              "Legacy config values should be rewritten on import/load");
        lc.import_config_text("forum_url=https://forum.example.org/\n");
        CHECK(lc.forum_url == "https://forum.example.org/", "Custom user URLs must be preserved");

        std::error_code ec;
        const fs::path root = test_tmp_path("horeyeus_test_legacy_migration");
        fs::remove_all(root, ec);
        const fs::path old_dir = root / "prowseir-base";
        const fs::path new_dir = root / "perow";
        fs::create_directories(old_dir / "extensions", ec);
        fs::create_directories(old_dir / "app", ec);
        std::ofstream(old_dir / "config.ini") << "theme=emerald\nforum_url=" << old << "/forum\n";
        std::ofstream(old_dir / "account.ini") << "username=tester\ntoken=t0k\nkarma=3\napi_origin=" << old << "\n";
        std::ofstream(old_dir / "bookmarks.tsv") << "https://example.org\tExample\t1\n";
        std::ofstream(old_dir / "extensions" / "zen.pext") << "id=zen\n---CODE---\nprowseirExt.onCleanup(function(){});\n";
        std::ofstream(old_dir / "installed_version.ini") << "version=2.0.0\n";
        std::ofstream(old_dir / "app" / "prowseir-base") << "old-binary";

        CHECK(horeyeus::migrate_legacy_data_dir(new_dir.string(), old_dir.string()),
              "Legacy data dir should migrate when the new dir is missing");
        CHECK(fs::exists(new_dir / "config.ini") && fs::exists(new_dir / "bookmarks.tsv") &&
                  fs::exists(new_dir / "extensions" / "zen.pext"),
              "Migration should copy settings, bookmarks and extensions");
        CHECK(!fs::exists(new_dir / "app") && !fs::exists(new_dir / "installed_version.ini"),
              "Migration must skip the old auto-updater payload");
        CHECK(fs::exists(old_dir / "config.ini"), "Migration must leave the legacy dir intact");
        horeyeus::UserConfig mc;
        mc.load((new_dir / "config.ini").string());
        CHECK(mc.theme_name() == "emerald" && mc.forum_url == cur + "/forum", "Migrated config should load with rewritten URLs");
        const auto acc = horeyeus::load_account_session(new_dir.string());
        CHECK(acc.username == "tester" && acc.token == "t0k" && acc.api_origin == cur,
              "Migrated account should keep login and use the current origin");
        CHECK(!horeyeus::migrate_legacy_data_dir(new_dir.string(), old_dir.string()),
              "Migration must be a no-op once the new dir exists");
        bool leftover_staging = false;
        for (const auto& e : fs::directory_iterator(root, ec))
            if (e.path().filename().string().find(".migrating-") != std::string::npos) leftover_staging = true;
        CHECK(!leftover_staging, "Migration should not leave staging dirs behind");
        CHECK(!horeyeus::migrate_legacy_data_dir((root / "fresh").string(), (root / "missing").string()),
              "Migration should do nothing when there is no legacy dir");
        fs::remove_all(root, ec);

        horeyeus::HoreyeusExtension le;
        le.id = "legacy-ext";
        le.name = "Legacy Ext";
        le.js_code = "prowseirExt.onCleanup(function(){});";
        const std::string apply_js = horeyeus::ExtensionsManager::build_live_apply_script(le);
        CHECK(apply_js.find("new Function('perowExt', 'horeyeusExt', 'prowseirExt', code)") != std::string::npos,
              "Extensions written for the old prowseirExt name should still run");
        CHECK(std::string(horeyeus::kBootUserScript).find("window.prowseirBridge = window.prowseirBridge || window.horeyeusBridge") !=
                  std::string::npos,
              "Boot script should expose the legacy prowseirBridge alias");
    }

    // The horeyeus:// generation: older addresses are rewritten when they are read; only perow:// is current.
    {
        using horeyeus::has_legacy_scheme;
        CHECK(horeyeus::migrate_legacy_url("horeyeus://notes/") == "perow://notes/", "horeyeus:// maps to perow://");
        CHECK(horeyeus::migrate_legacy_url("HorEYEuS://settings/?tab=Beta") == "perow://settings/?tab=Beta",
              "the old scheme maps in any letter case and the rest is kept");
        CHECK(!has_legacy_scheme("perow://home/") && !has_legacy_scheme("https://example.org/horeyeus://x") &&
                  !has_legacy_scheme("horeyeus-go://runtime/x") && !has_legacy_scheme("horeyeus:/x") && !has_legacy_scheme(""),
              "only an address that starts with an older scheme is rewritten");
        horeyeus::UserConfig nav;
        for (const char* typed : {"horeyeus://settings", "horeyeus://settings/", "prowseir://settings/", "about:settings", "settings"})
            CHECK(horeyeus::normalize_browser_input(typed, nav) == "perow://settings/", std::string("typed opens the page: ") + typed);
        horeyeus::UserConfig saved;
        saved.import_config_text("homepage=horeyeus://home/\nstartup_url=horeyeus://notes/\n");
        CHECK(saved.homepage == "perow://home/" && saved.startup_url == "perow://notes/", "stored home and start pages are migrated");
        const auto pages = horeyeus::startup_pages::parse("horeyeus://bookmarks/\nperow://bookmarks/\nprowseir://notes/");
        CHECK(pages.size() == 2 && pages[0] == "perow://bookmarks/" && pages[1] == "perow://notes/",
              "stored start-up pages are migrated and not listed twice");

        std::error_code ec;
        const fs::path dir = test_tmp_path("perow_test_old_addresses");
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        std::ofstream(dir / "history.txt") << "horeyeus://notes/\nhttps://example.org/\n";
        std::ofstream(dir / "history_times.txt") << "7\thoreyeus://notes/\n8\thttps://example.org/\n";
        const auto visits = horeyeus::history_keep::read(dir);
        CHECK(visits.size() == 2 && visits[0].url == "perow://notes/" && visits[0].time == 7, "stored history is migrated with its time");
        std::ofstream(dir / "bookmarks.tsv") << "horeyeus://notes/\tNotes\t1\n";
        horeyeus::BookmarkManager marks;
        marks.init(dir.string());
        CHECK(marks.page_bookmarks().size() == 1 && marks.is_bookmarked("perow://notes/"), "stored bookmarks are migrated");
        fs::remove_all(dir, ec);
    }

    // The profile folder moves to "perow": fresh profile, older only, both present, oldest only.
    {
        std::error_code ec;
        const fs::path root = test_tmp_path("perow_test_data_chain");
        fs::remove_all(root, ec);
        fs::create_directories(root, ec);
        const fs::path now = root / "perow", prior = root / "horeyeus-base", oldest = root / "prowseir-base";
        const std::vector<std::string> older = {prior.string(), oldest.string()};
        const auto put = [](const fs::path& file, const std::string& text) {
            fs::create_directories(file.parent_path());
            std::ofstream(file, std::ios::binary) << text;
        };
        const auto read = [](const fs::path& file) {
            std::ifstream in(file, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        };
        CHECK(std::string(horeyeus::kDataDirName) == "perow" && std::string(horeyeus::kLegacyDataDirNames[0]) == "horeyeus-base" &&
                  std::string(horeyeus::kLegacyDataDirNames[1]) == "prowseir-base",
              "data folder names, newest older one first");
        CHECK(fs::path(horeyeus::UserConfig::data_root_dir()).filename().string().find("perow") != std::string::npos, "the profile folder is perow");
        CHECK(!horeyeus::migrate_data_dir_chain(now.string(), older) && !fs::exists(now), "fresh profile: nothing to carry, nothing made");

        put(oldest / "bookmarks.tsv", "oldest");
        CHECK(horeyeus::migrate_data_dir_chain(now.string(), older) && read(now / "bookmarks.tsv") == "oldest", "the oldest name alone moves to perow");
        fs::remove_all(now, ec);

        put(prior / "bookmarks.tsv", "prior");
        put(prior / "app" / "horeyeus-base", "binary");
        put(prior / "updates" / "p.tar.gz", "download");
        CHECK(horeyeus::migrate_data_dir_chain(now.string(), older) && read(now / "bookmarks.tsv") == "prior", "the newer older folder wins");
        CHECK(!fs::exists(now / "app") && !fs::exists(now / "updates") && fs::exists(prior / "bookmarks.tsv"),
              "updater files are left behind and the old folder stays");
        put(now / "bookmarks.tsv", "mine");
        CHECK(!horeyeus::migrate_data_dir_chain(now.string(), older) && read(now / "bookmarks.tsv") == "mine", "both present: the new one wins");

        // A folder with only what an install put there is not a profile yet.
        fs::remove_all(now, ec);
        put(now / "language.seed", "fr\n");
        put(now / "goruntime.wasm", "new wasm");
        put(now / "perow-sync", "helper");
        put(prior / "goruntime.wasm", "old wasm");
        CHECK(horeyeus::migrate_data_dir_chain(now.string(), older) && read(now / "bookmarks.tsv") == "prior", "older data joins install files");
        CHECK(read(now / "language.seed") == "fr\n" && read(now / "goruntime.wasm") == "new wasm", "what the install put there stays");
        fs::remove_all(now, ec);
        fs::remove_all(prior, ec);
        put(prior / "chatd", "helper");
        CHECK(horeyeus::migrate_data_dir_chain(now.string(), older) && read(now / "bookmarks.tsv") == "oldest",
              "a folder with only install files does not hide an older profile");
        int entries = 0;
        for (const auto& e : fs::directory_iterator(root, ec)) { (void)e; ++entries; }
        CHECK(entries == 3, "no staging folder is left");
        fs::remove_all(root, ec);
    }

    // Names kept from earlier releases: variables, user agent, page bridges, reading copies, the AI board.
    {
        const auto set_env = [](const char* name, const char* value) {
#if defined(_WIN32)
            _putenv_s(name, value ? value : "");
#else
            if (value) setenv(name, value, 1);
            else unsetenv(name);
#endif
        };
        set_env("HOREYEUS_VOTE_ORIGIN", "old");
        horeyeus::apply_env_aliases();
        CHECK(std::string(std::getenv("HOREYEUS_VOTE_ORIGIN")) == "old", "the earlier variable still works alone");
        set_env("PEROW_VOTE_ORIGIN", "new");
        horeyeus::apply_env_aliases();
        CHECK(std::string(std::getenv("HOREYEUS_VOTE_ORIGIN")) == "new", "the PEROW_ variable wins");
        set_env("PEROW_VOTE_ORIGIN", nullptr);
        set_env("HOREYEUS_VOTE_ORIGIN", nullptr);

        const std::string token = horeyeus::community::client_token("light");
        CHECK(token.rfind("PEROW/", 0) == 0 && token.find(" Horeyeus/") != std::string::npos && token.find("Theme/light") != std::string::npos,
              "user agent: PEROW, and the token the services recognise");

        const std::string boot = horeyeus::kBootUserScript;
        CHECK(boot.find("window.perowBridge = window.perowBridge || window.horeyeusBridge || {") != std::string::npos &&
                  boot.find("window.horeyeusBridge = window.horeyeusBridge || window.perowBridge;") != std::string::npos,
              "perowBridge is the bridge, horeyeusBridge stays an alias");

        std::error_code ec;
        const fs::path dir = test_tmp_path("perow_test_moved_copies");
        fs::remove_all(dir, ec);
        fs::create_directories(dir / "reading_offline", ec);
        std::ofstream(dir / "reading_offline" / "a.mhtml") << "copy";
        horeyeus::ReadingList first;
        first.init(dir.string());
        first.add("https://a.example/", "A", 100);
        first.set_offline_path("https://a.example/", (dir / "older" / "reading_offline" / "a.mhtml").string());
        horeyeus::ReadingList again;
        again.init(dir.string());
        CHECK(again.offline_path_of("https://a.example/") == (dir / "reading_offline" / "a.mhtml").string(),
              "an offline copy recorded in the older folder is found in this one");

        const fs::path notes = dir / "notes_boards.json";
        std::ofstream(notes) << R"({"activeBoardId":"brd-prowseir-ai","boards":[{"id":"brd-prowseir-ai","name":"Research","elements":[],"links":[]}]})";
        CHECK(horeyeus::ai::add_note_to_board(notes, "t", "body", "").empty(), "a card goes onto the board of an earlier release");
        const std::string stored = horeyeus::load_notes_store_json(notes);
        CHECK(stored.find("brd-prowseir-ai") == std::string::npos && stored.find("brd-perow-ai") != std::string::npos &&
                  stored.find("brd-perow-ai\",\"name\":\"PEROW AI research") == std::string::npos,
              "the board keeps its cards under the new id and no second board appears");
        fs::remove_all(dir, ec);
    }

    {
        // GTK toolbar/menu icons: every embedded path parses, stays inside the 24x24 grid and has a name.
        struct Counter {
            int segs = 0;
            bool inside = true;
            void pt(double x, double y) { if (x < -1 || x > 25 || y < -1 || y > 25) inside = false; }
            void move_to(double x, double y) { ++segs; pt(x, y); }
            void line_to(double x, double y) { ++segs; pt(x, y); }
            void curve_to(double a, double b, double c, double d, double e, double f) { ++segs; pt(a, b); pt(c, d); pt(e, f); }
            void close() {}
        };
        bool all_ok = true;
        for (const auto& icon : horeyeus::gtk_icons::kIcons) {
            Counter c;
            if (!horeyeus::gtk_icons::parse_path(icon.d, c) || c.segs < 2 || !c.inside) all_ok = false;
        }
        CHECK(all_ok, "every embedded toolbar icon path parses inside the 24x24 grid");
        CHECK(horeyeus::gtk_icons::find("shield") && horeyeus::gtk_icons::find("ellipsis-vertical") && horeyeus::gtk_icons::find("puzzle") &&
              horeyeus::gtk_icons::find("volume-2") && horeyeus::gtk_icons::find("pin") && horeyeus::gtk_icons::find("volume-x") && !horeyeus::gtk_icons::find("nope"),
              "icon table lookup by name");
    }

    {
        // Tab drag maths (no display needed).
        namespace td = horeyeus::tabdrag;
        const std::vector<int> st{0, 100, 200, 300}, sz{100, 100, 100, 100};  // four tabs, mids 50 150 250 350
        CHECK(td::target_index(st, sz, 0, 20) == 0 && td::target_index(st, sz, 0, 149) == 0,
              "tab drag: pointer left of the neighbour's midpoint keeps the slot");
        CHECK(td::target_index(st, sz, 0, 151) == 1 && td::target_index(st, sz, 0, 251) == 2 && td::target_index(st, sz, 0, 999) == 3,
              "tab drag: crossing midpoints moves right one slot at a time, up to the last");
        CHECK(td::target_index(st, sz, 3, 340) == 3 && td::target_index(st, sz, 3, 249) == 2 && td::target_index(st, sz, 3, -50) == 0,
              "tab drag: moving left past midpoints, and past the strip start, lands in slot 0");
        const std::vector<int> st2{0, 200, 300}, sz2{200, 100, 40};  // after A (wide) hopped over B: B at 0..100
        CHECK(td::target_index({0, 100}, {100, 200}, 1, 40) == 0 && td::target_index({0, 100}, {100, 200}, 1, 60) == 1,
              "tab drag: the swap point depends on the neighbour's own midpoint, not the dragged tab's width");
        CHECK(td::target_index(st2, sz2, 9, 10) == 9 && td::target_index(st2, {1}, 0, 10) == 0 &&
                  td::target_index({}, {}, 0, 10) == 0,
              "tab drag: bad index or mismatched layout returns the dragged index");
        CHECK(!td::exceeds_threshold(5, 5) && td::exceeds_threshold(9, 0) && td::exceeds_threshold(0, -9) && !td::exceeds_threshold(8, 0),
              "tab drag starts only after more than 8px of travel");
        CHECK(!td::pulled_out(20, 40) && !td::pulled_out(-39, 40) && td::pulled_out(-41, 40) && !td::pulled_out(79, 40) && td::pulled_out(81, 40),
              "pull-out needs 40px beyond the strip across its axis");
        CHECK(!td::outside_window(0, 0, 800, 600) && td::outside_window(-1, 10, 800, 600) && td::outside_window(800, 10, 800, 600) &&
                  td::outside_window(10, 600, 800, 600),
              "pointer outside the window client area counts as leaving the window");
        CHECK(!td::left_window(-1, 10, 800, 600) && !td::left_window(-td::kSideOutMarginPx, 10, 800, 600) &&
                  !td::left_window(800 + td::kSideOutMarginPx, 10, 800, 600) && td::left_window(-td::kSideOutMarginPx - 1, 10, 800, 600) &&
                  td::left_window(801 + td::kSideOutMarginPx, 10, 800, 600),
              "tab drag: overshooting the window along the strip keeps rearranging until the side margin is passed");
        CHECK(td::left_window(10, -1, 800, 600) && td::left_window(10, 600, 800, 600) && !td::left_window(10, 0, 800, 600),
              "tab drag: leaving the window across the strip counts at once");
        CHECK(td::edge_scroll_speed(400, 800) == 0 && td::edge_scroll_speed(td::kScrollEdgePx, 800) == 0 && td::edge_scroll_speed(10, 0) == 0,
              "tab drag: no scrolling away from the ends of the strip");
        CHECK(td::edge_scroll_speed(5, 800) < 0 && td::edge_scroll_speed(795, 800) > 0 &&
                  td::edge_scroll_speed(1, 800) < td::edge_scroll_speed(20, 800) &&
                  td::edge_scroll_speed(-500, 800) == -td::kScrollMaxPxPerMs && td::edge_scroll_speed(1500, 800) == td::kScrollMaxPxPerMs,
              "tab drag: near an end the strip scrolls that way, faster towards the edge, with a top speed");

        // Live preview maths: easing, slot changes, clamping, edge-based swap point, margin pair.
        CHECK(td::ease_out(-1) == 0.0 && td::ease_out(0) == 0.0 && td::ease_out(1) == 1.0 && td::ease_out(7) == 1.0,
              "tab slide: easing clamps to 0..1");
        CHECK(td::ease_out(0.5) > 0.5 && td::ease_out(0.25) > td::ease_out(0.1) && td::ease_out(0.9) < 1.0,
              "tab slide: ease-out is front-loaded and monotonic");
        CHECK(td::slide_offset(-100, 0) == -100 && td::slide_offset(-100, td::kSlideMs) == 0 && td::slide_offset(-100, td::kSlideMs + 50) == 0 &&
                  std::fabs(td::slide_offset(80, td::kSlideMs / 2.0)) < 40.0 && td::slide_offset(80, 10, 0) == 0,
              "tab slide: offset starts at its value, passes half-way early, and ends at exactly 0");
        CHECK(td::clamp_start(-30, 0, 400, 100) == 0 && td::clamp_start(150, 0, 400, 100) == 150 && td::clamp_start(380, 0, 400, 100) == 300 &&
                  td::clamp_start(5, 10, 50, 100) == 10,
              "tab drag: dragged tab is kept inside the strip (and pinned when wider than it)");
        // Four 100px tabs, slots 0/100/200/300. Dragging tab 0: swaps once its right edge passes the neighbour's mid.
        CHECK(td::target_index_visual(st, sz, 0, 0) == 0 && td::target_index_visual(st, sz, 0, 49) == 0 && td::target_index_visual(st, sz, 0, 51) == 1 &&
                  td::target_index_visual(st, sz, 0, 151) == 2 && td::target_index_visual(st, sz, 0, 300) == 3,
              "tab drag: dragging right swaps after half a tab of overlap, one slot per neighbour");
        CHECK(td::target_index_visual(st, sz, 3, 300) == 3 && td::target_index_visual(st, sz, 3, 251) == 3 && td::target_index_visual(st, sz, 3, 249) == 2 &&
                  td::target_index_visual(st, sz, 3, 0) == 0 && td::target_index_visual(st, sz, 9, 0) == 9 && td::target_index_visual(st, {1}, 0, 0) == 0,
              "tab drag: dragging left swaps when the near edge passes the neighbour's midpoint; bad input is inert");
        {
            // No flicker: after tab 0 hops over tab 1 (slots now B 0..100, A 100..200) a pointer-held A at 60 stays put.
            const auto r = td::reorder_layout(st, sz, 0, 1);
            CHECK(td::target_index_visual(r.starts, r.sizes, 1, 51) == 1 && td::target_index_visual(r.starts, r.sizes, 1, 49) == 0,
                  "tab drag: swapping back needs real travel back, no flicker at the swap point");
        }
        {
            const auto r = td::reorder_layout(st, sz, 0, 2);  // A hops over B and C
            CHECK(r.starts == std::vector<int>({0, 100, 200, 300}) && r.sizes == std::vector<int>({100, 100, 100, 100}) &&
                      r.deltas == std::vector<int>({200, -100, -100, 0}),
                  "tab slide: moving a tab right shifts the jumped-over neighbours back by its width and moves it by theirs");
            const auto l = td::reorder_layout(st, sz, 3, 1);  // D hops left over C and B
            CHECK(l.deltas == std::vector<int>({0, 100, 100, -200}), "tab slide: moving a tab left shifts the neighbours forward");
            const auto none = td::reorder_layout(st, sz, 2, 2);
            const auto bad = td::reorder_layout(st, sz, 9, 1);
            CHECK(none.deltas == std::vector<int>({0, 0, 0, 0}) && bad.deltas == std::vector<int>({0, 0, 0, 0}) && bad.starts == st,
                  "tab slide: no move or a bad index changes nothing");
            // Unequal widths with a 4px gap: the hop keeps the strip's end where it was.
            const std::vector<int> ws{0, 204, 308}, wz{200, 100, 40};
            const auto u = td::reorder_layout(ws, wz, 0, 1);
            CHECK(u.starts == std::vector<int>({0, 104, 308}) && u.sizes == std::vector<int>({100, 200, 40}) && u.deltas == std::vector<int>({104, -204, 0}),
                  "tab slide: slots stack with the original gap and the rest of the strip stays put");
        }
        {
            const auto m = td::offset_margins(0, 2, -37.4);
            const auto z = td::offset_margins(6, 2, 0.0);
            CHECK(m.first == -37 && m.second == 39 && z.first == 6 && z.second == 2 &&
                      td::offset_margins(2, 2, 12.6).first + td::offset_margins(2, 2, 12.6).second == 4,
                  "tab slide: margin pair shifts the tab and keeps its total footprint");
        }

        // Hand-over payload between windows.
        {
            const std::string enc = td::encode_payload("https://example.com/a?b=1#c", "Example\nSite\t\"quoted\"");
            const auto dec = td::decode_payload(enc.data(), enc.size());
            CHECK(enc == "https://example.com/a?b=1#c\nExample Site \"quoted\"" && dec && dec->url == "https://example.com/a?b=1#c" &&
                      dec->title == "Example Site \"quoted\"",
                  "tab payload: round trip keeps the url, newlines in the title become spaces");
            const std::string home = td::encode_payload("perow://settings/", "");
            const auto hd = td::decode_payload(home.data(), home.size());
            CHECK(hd && hd->url == "perow://settings/" && hd->title.empty() && td::decode_payload("http://x.test", 13) &&
                      td::decode_payload("HTTPS://X.TEST/p\nT", 18),
                  "tab payload: own pages, a bare url and an upper-case scheme are accepted");
            auto rej = [&](const std::string& s) { return !td::decode_payload(s.data(), s.size()); };
            CHECK(rej("javascript:alert(1)\nx") && rej("file:///etc/passwd\nx") && rej("data:text/html,hi\nx") && rej("ftp://x.test/\nx") &&
                      rej("goudp://room\nx") && rej("about:blank\nx") && rej("blob:https://x.test/1\nx"),
                  "tab payload: javascript:, file:, data:, ftp:, goudp:, about: and blob: are rejected");
            CHECK(rej("") && rej("garbage") && rej("\n\n") && rej("\nhttps://x.test") && rej("https://\nx") && rej("http://\nx") &&
                      rej("https://a b.test/\nx") && rej(std::string("https://x.test/") + std::string(1, '\0') + "y\nz") && rej("https://x.test/\rz\nt") &&
                      !td::decode_payload(nullptr, 5) && !td::decode_payload("https://x.test", 0),
                  "tab payload: garbage, empty, missing scheme target, whitespace and control characters are rejected");
            const std::string big_url = "https://x.test/" + std::string(td::kMaxUrlBytes, 'a');
            const std::string big_all = "https://x.test/\n" + std::string(td::kMaxPayloadBytes, 'T');
            CHECK(rej(big_url + "\nt") && rej(big_all) && td::encode_payload(big_url, "t").empty() &&
                      td::encode_payload("javascript:1", "t").empty() && td::encode_payload("https://x.test/\nfoo", "t").empty(),
                  "tab payload: oversized payloads and urls, and unsafe urls, are not encoded or decoded");
            const std::string longt = td::clean_title(std::string(300, 'x'));
            const std::string utf = td::clean_title(std::string(255, 'x') + "\xC3\xA9\xC3\xA9");  // e-acute straddles the limit
            CHECK(longt.size() == td::kMaxTitleBytes && utf.size() == 255 && td::clean_title("  a \n\n b  ") == "a b" &&
                      td::clean_title("\n\t ").empty(),
                  "tab payload: titles are trimmed, collapsed, and cut at 256 bytes on a character boundary");
            CHECK(td::transferable_url("https://a.test/x") && !td::transferable_url("https://") && !td::transferable_url("") &&
                      !td::transferable_url("https://a.test/\n") && std::string(td::kTabMime) == "application/x-horeyeus-tab",
                  "tab payload: transferable_url and the MIME type");
        }
    }
    return 0;
}
