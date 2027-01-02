// Config, search routing and the developer beta layouts. run_core_toolbar_tests puts HOREYEUS_DEV back.
static int run_core_config_tests() {
    const fs::path& tmp_root = g_tmp_root;
    std::error_code ec;
    std::string tmp_cfg = (tmp_root / "perow-test-cfg.ini").string();
    fs::remove(tmp_cfg, ec);
    {
        horeyeus::UserConfig cfg;
        cfg.set_theme_by_name("light");
        cfg.search_engine = "scholar";
        cfg.default_zoom = 1.2;
        cfg.save(tmp_cfg);

        horeyeus::UserConfig cfg2;
        cfg2.load(tmp_cfg);
        CHECK(cfg2.theme == horeyeus::ThemeMode::HighContrastLight, "Config should persist theme");
        CHECK(cfg2.search_engine == "scholar", "Config should persist search engine");
        CHECK(cfg2.search_url_for("test").find("scholar.google.com") != std::string::npos,
              "Config search_url_for should route to Google Scholar");
        cfg2.search_engine = "brave";
        CHECK(cfg2.search_url_for("privacy").find("search.brave.com") != std::string::npos,
              "Config search_url_for should route to Brave");
        cfg2.search_engine = "startpage";
        CHECK(cfg2.search_url_for("privacy").find("startpage.com") != std::string::npos,
              "Config search_url_for should route to Startpage");
    }
    fs::remove(tmp_cfg, ec);

    // ==================== DEVELOPER BETA LAYOUTS ====================
    {
        namespace beta = horeyeus::beta;
        auto set_dev = [](const char* v) {
#if defined(_WIN32)
            _putenv_s("HOREYEUS_DEV", v ? v : "");
#else
            if (v) setenv("HOREYEUS_DEV", v, 1);
            else unsetenv("HOREYEUS_DEV");
#endif
        };

        set_dev(nullptr);
        CHECK(!beta::dev_enabled(), "Beta layouts must be off without HOREYEUS_DEV");
        beta::Layout fresh;
        CHECK(fresh.preset == "classic" && fresh.get(beta::kTabStyle) == "classic" &&
                  fresh.get(beta::kTabPosition) == "top" && !fresh.active(),
              "Fresh beta layout should be the classic layout");

        // ==================== BETA PRESETS ====================
        // Every preset is complete, uses only valid values and ships a theme that imports.
        for (const auto& p : beta::presets()) {
            CHECK(p.values.size() == beta::options().size(), std::string("Preset covers every option: ") + p.id);
            for (const auto& kv : p.values)
                CHECK(beta::valid_value(kv.first, kv.second), std::string("Preset value valid: ") + p.id + "/" + kv.first);
            if (*p.theme_code) {
                horeyeus::UserConfig tc;
                CHECK(tc.import_shared_theme(p.theme_code, true), std::string("Preset theme code imports: ") + p.id);
            }
        }

        beta::Layout l;
        CHECK(l.apply_preset("lagoon").empty() && l.preset == "classic" && !l.active(),
              "Uninstalled reskin must be refused without HOREYEUS_DEV");
        l.set_installed({"classic", "lagoon"});
        const std::string code = l.apply_preset("lagoon");
        CHECK(code.rfind("PTHEME1:", 0) == 0, "Applying an installed reskin returns its theme share code");
        CHECK(l.preset == "lagoon" && l.stored(beta::kTabPosition) == "left" && l.stored(beta::kTabStyle) == "pill",
              "Preset stores all of its option values");
        CHECK(l.get(beta::kTabPosition) == "left" && l.get(beta::kToolbar) == "classic" && l.get(beta::kHome) == "rail" && l.active(),
              "Installed reskin exposes its layout values without HOREYEUS_DEV");

        beta::Layout fallback_l;
        fallback_l.set_installed({"classic", "lagoon"});
        fallback_l.apply_preset("lagoon");
        fallback_l.set_installed({"classic"});
        CHECK(fallback_l.preset == "classic" && !fallback_l.active(),
              "Removing an active reskin from installed set falls back to classic");

        beta::Layout dev_only;
        dev_only.preset = "lagoon";
        dev_only.values.emplace_back(beta::kTabPosition, "left");
        dev_only.values.emplace_back(beta::kToolbar, "split");
        CHECK(dev_only.get(beta::kTabPosition) == "top" && !dev_only.active(),
              "Without HOREYEUS_DEV uninstalled preset values stay classic");
        set_dev("1");
        CHECK(beta::dev_enabled() && dev_only.get(beta::kTabPosition) == "left" &&
                  dev_only.get(beta::kToolbar) == "split" && dev_only.active(),
              "HOREYEUS_DEV=1 exposes any stored beta values");
        set_dev("0");
        CHECK(!beta::dev_enabled() && dev_only.get(beta::kTabPosition) == "top", "HOREYEUS_DEV must be exactly 1");
        set_dev("1");

        CHECK(l.apply_preset("no-such-preset").empty() && l.preset == "lagoon" && l.stored(beta::kTabPosition) == "left",
              "Unknown preset is rejected and leaves the layout unchanged");
        CHECK(!l.set(beta::kTabPosition, "diagonal") && l.stored(beta::kTabPosition) == "left" && l.preset == "lagoon",
              "Invalid option value is rejected");
        CHECK(!l.set("no_such_key", "classic"), "Unknown option key is rejected");
        CHECK(l.set(beta::kDensity, "compact") && l.preset == "custom" && l.get(beta::kDensity) == "compact",
              "Hand-mixing an option switches the preset to custom");

        // ==================== CONFIG.INI ROUND TRIP ====================
        // config.ini round-trip through UserConfig (file + text), invalid values ignored.
        const std::string beta_cfg = (tmp_root / "perow-test-beta.ini").string();
        fs::remove(beta_cfg, ec);
        horeyeus::UserConfig bc;
        bc.beta.set_installed({"classic", "walnut"});
        bc.beta.apply_preset("walnut");
        bc.beta.set(beta::kNewTabButton, "toolbar");
        bc.save(beta_cfg);
        horeyeus::UserConfig bc2;
        bc2.load(beta_cfg);
        CHECK(bc2.beta.preset == "custom" && bc2.beta.is_installed("walnut") &&
                  bc2.beta.stored(beta::kTabPosition) == "bottom" && bc2.beta.stored(beta::kTabStyle) == "folder" &&
                  bc2.beta.stored(beta::kNewTabButton) == "toolbar",
              "Beta layout should survive a config.ini save/load round-trip");
        fs::remove(beta_cfg, ec);

        horeyeus::UserConfig bc3;
        bc3.import_config_text(bc.export_config_text());
        CHECK(bc3.beta.stored(beta::kHome) == "shelf" && bc3.beta.stored(beta::kDensity) == "comfortable",
              "Beta layout should survive config export/import text");
        bc3.import_config_text("beta_tab_style=wobbly\nbeta_preset=not-a-preset\nbeta_bogus_key=1\n");
        CHECK(bc3.beta.stored(beta::kTabStyle) == "folder" && bc3.beta.preset == "custom",
              "Invalid beta values in config.ini are ignored");

        // ==================== HOME ENGAGEMENT STATS ====================
        // Home progress and badges: local-only engagement stats (engagement.hpp).
        {
            horeyeus::UserConfig eng_cfg;
            CHECK(eng_cfg.engagement_badges_enabled, "engagement_badges_enabled should default to on");

            const std::string eng_cfg_file = (tmp_root / "perow-test-engage.ini").string();
            fs::remove(eng_cfg_file, ec);
            eng_cfg.engagement_badges_enabled = false;
            eng_cfg.save(eng_cfg_file);
            horeyeus::UserConfig eng_cfg_loaded;
            eng_cfg_loaded.load(eng_cfg_file);
            CHECK(!eng_cfg_loaded.engagement_badges_enabled,
                  "engagement_badges_enabled should survive a config.ini round-trip");
            fs::remove(eng_cfg_file, ec);

            horeyeus::UserConfig eng_cfg_text;
            eng_cfg_text.import_config_text(eng_cfg.export_config_text());
            CHECK(!eng_cfg_text.engagement_badges_enabled,
                  "engagement_badges_enabled should survive config export/import text");

            horeyeus::EngagementStats eng_stats;
            horeyeus::engagement_record_page(eng_stats, 20261218);
            horeyeus::engagement_record_page(eng_stats, 20261219);
            horeyeus::engagement_record_page(eng_stats, 20261219);
            bool streak_ok = eng_stats.current_streak == 2 && eng_stats.pages_total == 3 && eng_stats.days_used == 2;
            horeyeus::engagement_mark_day(eng_stats, 20261221);
            streak_ok = streak_ok && eng_stats.current_streak == 1 && eng_stats.best_streak == 2;
            CHECK(streak_ok, "Engagement streak counts consecutive days and restarts after a gap");

            CHECK(horeyeus::engagement_days_between(20261231, 20270101) == 1, "Engagement day gap crosses year end");

            const std::string eng_file = (tmp_root / "perow-test-engagement.ini").string();
            fs::remove(eng_file, ec);
            horeyeus::save_engagement(eng_stats, eng_file);
            const horeyeus::EngagementStats eng_back = horeyeus::load_engagement(eng_file);
            CHECK(eng_back.last_day == eng_stats.last_day && eng_back.current_streak == eng_stats.current_streak &&
                      eng_back.best_streak == eng_stats.best_streak && eng_back.days_used == eng_stats.days_used &&
                      eng_back.pages_total == eng_stats.pages_total && eng_back.recent_days == eng_stats.recent_days,
                  "Engagement stats round-trip through engagement.ini");
            fs::remove(eng_file, ec);

            const horeyeus::BookmarkManager eng_bm;
            const horeyeus::UserConfig eng_home_cfg;
            const horeyeus::AccountSession eng_acc;
            const std::string shown = horeyeus::build_home_page_html(eng_bm, eng_home_cfg, nullptr, eng_acc, nullptr, &eng_stats);
            horeyeus::UserConfig eng_off_cfg;
            eng_off_cfg.engagement_badges_enabled = false;
            const std::string hidden_cfg = horeyeus::build_home_page_html(eng_bm, eng_off_cfg, nullptr, eng_acc, nullptr, &eng_stats);
            const std::string hidden_null = horeyeus::build_home_page_html(eng_bm, eng_home_cfg, nullptr, eng_acc, nullptr, nullptr);
            CHECK(shown.find("Your progress") != std::string::npos &&
                      hidden_cfg.find("Your progress") == std::string::npos &&
                      hidden_null.find("Your progress") == std::string::npos,
                  "Home progress card follows engagement_badges_enabled");

            CHECK(horeyeus::engagement_counts_url("https://example.org/") && !horeyeus::engagement_counts_url("perow://home/") &&
                      !horeyeus::engagement_counts_url("goudp://x") && !horeyeus::engagement_counts_url("about:blank"),
                  "Only web pages count toward engagement stats");

            const std::string ep = (tmp_root / "perow-test-engage-hook.ini").string();
            fs::remove(ep, ec);
            horeyeus::UserConfig hook_cfg;
            hook_cfg.engagement_badges_enabled = false;
            horeyeus::engagement_note_page(hook_cfg, "https://example.org/", ep);
            CHECK(!fs::exists(ep), "Engagement off writes no stats file");
            hook_cfg.engagement_badges_enabled = true;
            horeyeus::engagement_note_page(hook_cfg, "https://example.org/", ep);
            CHECK(horeyeus::load_engagement(ep).pages_total == 1, "Engagement on counts a web page visit");
            CHECK(horeyeus::engagement_open_home(hook_cfg, ep).days_used == 1, "Opening home on the same day does not add a day");
            fs::remove(ep, ec);
            hook_cfg.tor_whole_browser = true;
            horeyeus::engagement_note_page(hook_cfg, "https://example.org/", ep);
            horeyeus::engagement_open_home(hook_cfg, ep);
            CHECK(!fs::exists(ep), "Whole-browser Tor mode writes no engagement stats");
            hook_cfg.tor_whole_browser = false;
            {
                horeyeus::EngagementStats nb;
                nb.last_day = 20261220;
                nb.current_streak = 3;
                nb.best_streak = 9;
                CHECK(!horeyeus::engagement_badge_new("streak3", nb, 20261220), "A badge already earned is not marked New again");
                nb.best_streak = 3;
                CHECK(horeyeus::engagement_badge_new("streak3", nb, 20261220), "A badge earned today is marked New");
            }
        }
        bc3.import_config_text("beta_preset=switchyard\n");
        CHECK(bc3.beta.preset == "switchyard", "Known preset ids load from config.ini");

        // ==================== MOVE FROM THE REPLACED RESKINS ====================
        // People on a 2.2.5 reskin get its replacement: layout, colours, installed list, installer file.
        {
            set_dev("0");
            for (const auto& r : beta::replaced_reskins()) {
                const beta::Preset* to = beta::find_preset(r.id);
                CHECK(to && !beta::find_preset(r.old_id) && beta::current_id(r.old_id) == r.id,
                      std::string("Old reskin id has a replacement: ") + r.old_id);
                horeyeus::UserConfig mc;
                mc.import_config_text(std::string("theme=custom\ncustom_theme_code=PTHEME1:Old|101010|202020|303030|404040|F0F0F0|A0A0A0|505050|606060|FFFFFF|000000|80FF80|8080FF|FF8080|0\n") +
                    "beta_preset=" + r.old_id + "\nbeta_reskins_installed=classic," + r.old_id + "\nbeta_tab_style=classic\nbeta_home=" + r.old_home +
                    "\nbeta_voted=" + r.old_id + "|" + r.old_id + ",classic\n");
                CHECK(mc.beta.preset == r.id && mc.beta.active() && mc.beta.is_installed(r.id) &&
                          mc.beta.get(beta::kHome) == to->value(beta::kHome) && mc.beta.get(beta::kTabStyle) == to->value(beta::kTabStyle),
                      std::string("Saved reskin moves to its replacement with the new layout: ") + r.old_id);
                CHECK(mc.custom_theme_label == "Old", "Colours the user picked stay when the reskin is replaced");
                CHECK(mc.beta.voted.empty(), "A vote for a removed reskin is not counted for its replacement");
                horeyeus::UserConfig tc;
                std::string enc = r.old_name;
                while (enc.find(' ') != std::string::npos) enc.replace(enc.find(' '), 1, "%20");
                tc.import_shared_theme("PTHEME1:" + enc + "|101010|202020|303030|404040|F0F0F0|A0A0A0|505050|606060|FFFFFF|000000|80FF80|8080FF|FF8080|0", true);
                CHECK(horeyeus::reskin::theme_is_reskin_theme(tc), std::string("Colours of an old reskin are still known as reskin colours: ") + r.old_name);
                tc.import_config_text(std::string("beta_preset=") + r.old_id + "\nbeta_reskins_installed=classic," + r.old_id + "\n");
                CHECK(tc.custom_theme_label == to->name && tc.theme == horeyeus::ThemeMode::CustomShared,
                      std::string("The old reskin's own colours become the new reskin's: ") + r.old_id);
                horeyeus::UserConfig again;
                again.import_config_text(tc.export_config_text());
                CHECK(again.beta.preset == r.id && again.beta.get(beta::kHome) == to->value(beta::kHome) && again.beta.replaced_theme.empty(),
                      "The moved reskin saves and loads as a normal one");
                beta::Layout seed;
                seed.consume_seed_text(std::string("installed=classic,") + r.old_id + "\nactive=" + r.old_id + "\nvote=0\n");
                CHECK(seed.preset == r.id && seed.is_installed(r.id), std::string("Installer file with an old id picks the replacement: ") + r.old_id);
            }
            horeyeus::UserConfig mix;
            mix.import_config_text("beta_preset=custom\nbeta_home=hud\nbeta_tab_style=pill\n");
            CHECK(mix.beta.stored(beta::kHome) == "board" && mix.beta.stored(beta::kTabStyle) == "pill",
                  "A hand-made mix keeps its options and gets today's start page");
            set_dev("1");
        }

        // ==================== RESKIN PAGES ====================
        // Every reskin draws the same start page blocks on the shared page design, in its own arrangement.
        for (const auto& p : beta::presets()) {
            horeyeus::UserConfig rc;
            rc.beta.set_installed({p.id});
            rc.beta.apply_preset(p.id);
            horeyeus::BookmarkManager rbm;
            horeyeus::HoreyeusExtension ext;
            ext.id = "demo"; ext.name = "Demo <b>"; ext.enabled = true;
            const std::vector<horeyeus::HoreyeusExtension> exts = {ext};
            const std::string page = horeyeus::build_home_page_html(rbm, rc, nullptr, horeyeus::AccountSession(), &exts);
            const bool original = std::string(p.id) == "classic";
            CHECK(page.find(original ? "<body>" : "<body class=\"hl layout-" + p.value(beta::kHome) + "\">") != std::string::npos &&
                      page.find("id=\"q\"") != std::string::npos && page.find("Workspace tools") != std::string::npos,
                  std::string("Start page uses the shared page design: ") + p.id);
            CHECK((page.find("data-ext-id=\"demo\"") != std::string::npos) == !original && page.find("Demo <b>") == std::string::npos,
                  std::string("Extensions card on the reskin start pages, names escaped: ") + p.id);
            const std::string done = horeyeus::finish_builtin_page(page, rc, false);
            CHECK((done.find("horeyeus-reskin-corners") != std::string::npos) == !original, std::string("Reskin corner sizes reach the page: ") + p.id);
            rc.corner_style = "square";
            CHECK(horeyeus::finish_builtin_page(page, rc, false).find("horeyeus-reskin-corners") == std::string::npos &&
                      horeyeus::reskin_control_radius(rc) == -1,
                  "Square corners win over the reskin's corners");
            rc.home_show_greeting = rc.home_show_sites = rc.home_show_tools = rc.home_show_driftline = false;
            const std::string bare = horeyeus::build_home_page_html(rbm, rc);
            CHECK(bare.find("id=\"greet\"") == std::string::npos && bare.find("Workspace tools") == std::string::npos &&
                      bare.find("<summary>Driftline") == std::string::npos && bare.find("id=\"q\"") != std::string::npos,
                  std::string("Start page blocks can be hidden, search stays: ") + p.id);
        }
        CHECK(horeyeus::corners::gtk_css("round", 1.0, 2, true).find(".tab-item") == std::string::npos &&
                  horeyeus::corners::gtk_css("square", 1.0, -1, true).find(".tab-item") != std::string::npos,
              "Round corners leave a tab look's own shape alone; square corners apply to it");
        CHECK(horeyeus::corners::gtk_css("square", 1.0).find("border-radius: 0px") != std::string::npos &&
                  horeyeus::corners::gtk_css("square", 1.0).find("menu menuitem") != std::string::npos,
              "Square corners zero the menu radius and the menu item selectors are styled");
        CHECK(horeyeus::corners::native_radius("round", 32, 4) == 4 && horeyeus::corners::native_radius("round", 32) == 16 &&
                  horeyeus::corners::native_radius("square", 32, 4) == 0,
              "Native controls follow the reskin's corners unless square or angled is chosen");
        CHECK(horeyeus::corners::page_css("angle-l").find(".searchpill,.home-cards") != std::string::npos,
              "Angled corners do not clip the search box and its suggestions");

        // ==================== MORE CUSTOMIZATION SETTINGS ====================
        // Layout mix for everyone, start page, text and motion, startup and tabs (config.hpp, port_common.hpp).
        {
            set_dev("0");
            horeyeus::UserConfig d;
            CHECK(!d.restore_tabs && d.new_tab_page == "home" && d.page_animations && d.page_text_size == 100 && d.page_font == "default" &&
                      d.home_show_greeting && d.home_show_sites && d.home_background.empty() && d.download_dir.empty() &&
                      d.new_tab_url() == "perow://home/",
                  "New settings keep today's behaviour by default");
            CHECK(!d.hardware_acceleration && !d.vim_mode_enabled && !d.strip_tracking_params && !d.auto_fullscreen_videos,
                  "Protected defaults stay off");
            horeyeus::keybinds::Keymap km;
            horeyeus::site_modes::Rules sr;
            const std::string root = (tmp_root / "horeyeus-settings-test").string();
            fs::remove_all(root, ec);
            fs::create_directories(root, ec);
            namespace port = horeyeus::port;
            horeyeus::UserConfig c;
            auto run = [&](const std::string& m) { return port::apply_setting(m, c, km, sr, root); };
            port::SettingResult r = run("cfg_beta:tab_position=left");
            CHECK(r.handled && r.layout_changed && c.beta.preset == "custom" && c.beta.active() && c.beta.get(beta::kTabPosition) == "left",
                  "Anyone can mix a layout; the window lays itself out again");
            CHECK(!run("cfg_beta:tab_position=diagonal").layout_changed && c.beta.get(beta::kTabPosition) == "left", "Bad layout values are refused");
            CHECK(run("cfg_home_show:sites:0").pages_changed && !c.home_show_sites && run("cfg_home_show:sites:1").handled && c.home_show_sites,
                  "Start page blocks switch on and off");
            run("cfg_home_bg:#123abc");
            CHECK(c.home_background == "#123ABC", "Start page colour saved as #RRGGBB");
            run("cfg_home_bg:red;}body{x");
            CHECK(c.home_background.empty(), "A colour that is not #RRGGBB is not stored");
            CHECK(!run("cfg_home_bg_image:data:image/svg+xml;base64,PHN2Zz4=").pages_changed && !c.home_background_image,
                  "SVG and other non-picture data are refused as background");
            CHECK(!horeyeus::UserConfig::valid_background_image("data:image/png;base64,AA\"),url(x)") &&
                      horeyeus::UserConfig::valid_background_image("data:image/png;base64,iVBORw0KGgo="),
                  "Background picture must be plain base64");
            {
                // The largest picture must fit both ways it travels: one page message (route_script drops longer ones) and,
                // on Windows, the whole start page in NavigateToString (2 MB of UTF-16, so 1,048,576 characters).
                const std::string head = "data:image/jpeg;base64,";
                const std::string biggest = head + std::string(horeyeus::UserConfig::kMaxBackgroundText - head.size(), 'A');
                CHECK(horeyeus::UserConfig::valid_background_image(biggest) && !horeyeus::UserConfig::valid_background_image(biggest + "A"),
                      "Background pictures are limited to kMaxBackgroundText characters");
                CHECK(horeyeus::page_actions::route_script("t").find("m.length>" + std::to_string(horeyeus::page_actions::kMaxMessageChars) + ")") !=
                              std::string::npos &&
                          std::string("cfg_home_bg_image:").size() + biggest.size() <= horeyeus::page_actions::kMaxMessageChars,
                      "The largest background picture fits one page message");
                run("cfg_home_bg_image:" + biggest);
                CHECK(c.home_background_image, "The largest background picture is saved");
                for (const auto& p : beta::presets()) {
                    horeyeus::UserConfig look = c;
                    look.beta.set_installed({p.id});
                    look.beta.apply_preset(p.id);
                    const std::string home = horeyeus::finish_builtin_page(
                        horeyeus::build_home_page_html(horeyeus::BookmarkManager(), look, nullptr, horeyeus::AccountSession{}), look, false);
                    CHECK(home.find(biggest) != std::string::npos && home.size() + 128 * 1024 <= 1024 * 1024,
                          std::string("The start page with the largest picture stays under the WebView2 limit: ") + p.id);
                }
                run("cfg_home_bg_image:");
                CHECK(!c.home_background_image, "The background picture can be removed");
            }
            // Start page artwork: a scene name from the list, drawn for the light or dark theme.
            run("cfg_home_art:orbit");
            CHECK(c.home_art == "orbit", "A start page scene is stored");
            run("cfg_home_art:../x");
            CHECK(c.home_art == "orbit", "A scene name outside the list is not stored");
            {
                horeyeus::UserConfig dark = c, light = c;
                dark.set_theme_by_name("obsidian");
                light.set_theme_by_name("light");
                const std::string dark_css = horeyeus::home_background_css(dark);
                const std::string light_css = horeyeus::home_background_css(light);
                CHECK(dark_css.find("data:image/svg+xml") != std::string::npos && light_css.find("data:image/svg+xml") != std::string::npos &&
                          dark_css != light_css,
                      "The start page scene is drawn for the current light or dark theme");
            }
            run("cfg_home_art:sunrise");
            run("cfg_home_bg_image:data:image/png;base64,iVBORw0KGgo=");
            CHECK(c.home_art.empty(), "Saving a start page picture clears the scene artwork");
            run("cfg_home_bg_image:");
            run("cfg_home_art:sunrise");
            run("cfg_home_art:");
            CHECK(c.home_art.empty(), "An empty start page artwork value clears the scene");
            for (const char* name : {"mascot/welcome", "mascot/listening", "badge/sun", "badge/star", "drift/chat", "drift/welcome", "deco/sparkle",
                                     "empty/messages", "error/disconnected", "privacy/identity", "welcome/protect"})
                CHECK(!horeyeus::art::img(name, false, 64, 64).empty(), std::string("Artwork resolves: ") + name);
            CHECK(!horeyeus::art::icon("archive").empty() && !horeyeus::art::icon("storage").empty(), "Inline icons resolve");
            run("cfg_page_font:serif"); run("cfg_text_size:125"); run("cfg_motion:0");
            const std::string css = horeyeus::page_text_css(c);
            CHECK(css.find("Georgia") != std::string::npos && css.find("zoom:125%") != std::string::npos && css.find("animation:none") != std::string::npos,
                  "Font, text size and motion reach the built-in pages");
            run("cfg_text_size:999");
            CHECK(c.page_text_size == 150 && horeyeus::page_text_css(horeyeus::UserConfig()).empty(), "Text size is clamped; defaults add no style");
            run("cfg_newtab:blank");
            CHECK(c.new_tab_url() == "about:blank", "New tabs can open a blank page");
            for (const std::string bad : {"http://example.com/?q=%s", "https://example.com/search", "https://%s.example.com/",
                                           "https://example.com/?q=%s&r=%s", "https://example.com/?q=%s\"><script>", "javascript:%s"})
                CHECK(!horeyeus::UserConfig::valid_custom_search_url(bad), "Unsafe custom search refused: " + bad);
            r = run("cfg_search_custom:https://search.example.org/find?q=%s");
            CHECK(c.search_engine == "custom" && c.search_url_for("a%20b") == "https://search.example.org/find?q=a%20b",
                  "Custom search address is used for searches");
            CHECK(!run("cfg_download_dir:/no/such/folder/xyz").toast.empty() && c.download_dir.empty(), "Missing download folder is refused");
            run("cfg_download_dir:" + root);
            CHECK(c.download_dir == root && c.download_folder("/fallback") == fs::path(root), "Download folder is used while it exists");
            horeyeus::UserConfig rt;
            rt.import_config_text(c.export_config_text());
            CHECK(rt.page_font == "serif" && rt.page_text_size == 150 && !rt.page_animations && rt.new_tab_page == "blank" &&
                      rt.custom_search_url == c.custom_search_url && rt.download_dir == root && rt.home_background.empty() &&
                      rt.beta.preset == "custom" && rt.beta.get(beta::kTabPosition) == "left",
                  "New settings survive export and import");
            // Logo on the built-in pages: four choices, classic by default, unknown ids refused and never stored.
            CHECK(d.brand_logo == "classic" && horeyeus::UserConfig::brand_logos().size() == 4, "The logo defaults to the classic mark");
            r = run("cfg_brand_logo:pirate");
            CHECK(r.handled && r.pages_changed && c.brand_logo == "pirate", "Choosing a logo stores it and redraws the built-in pages");
            for (const char* bad : {"cfg_brand_logo:", "cfg_brand_logo:Pirate", "cfg_brand_logo:../x", "cfg_brand_logo:eye\"><script>", "cfg_brand_logo:none"}) {
                CHECK(!run(bad).pages_changed && c.brand_logo == "pirate", std::string("A logo that is not on the list is refused: ") + bad);
            }
            run("cfg_brand_logo:pirate_deluxe");
            CHECK(c.brand_logo == "pirate_deluxe", "The detailed pirate logo can be chosen");
            {
                const std::string ini = (fs::path(root) / "brand-logo-config.ini").string();
                c.save(ini);
                horeyeus::UserConfig back_cfg;
                back_cfg.load(ini);
                CHECK(back_cfg.brand_logo == "pirate_deluxe", "The logo survives save and load");
                horeyeus::UserConfig imp;
                imp.import_config_text(c.export_config_text());
                CHECK(imp.brand_logo == "pirate_deluxe", "The logo survives export and import");
                imp.import_config_text("brand_logo=skull\n");
                CHECK(imp.brand_logo == "classic", "An unknown logo in a config file falls back to classic");
                imp.import_config_text("brand_logo=eye\n");
                CHECK(imp.brand_logo == "eye", "A known logo in a config file is read");
                fs::remove(ini, ec);
            }
            {
                const std::string classic = horeyeus::build_horeyeus_mark_svg(64);
                const std::string eye = horeyeus::build_horeyeus_mark_svg(64, "eye");
                const std::string pirate = horeyeus::build_horeyeus_mark_svg(64, "pirate");
                const std::string deluxe = horeyeus::build_horeyeus_mark_svg(64, "pirate_deluxe");
                CHECK(classic == horeyeus::build_horeyeus_mark_svg(64, "classic") && classic == horeyeus::build_horeyeus_mark_svg(64, "nonsense") &&
                          classic.find("id=\"hym-bg\"") != std::string::npos && classic.find("id=\"hym-acc\"") != std::string::npos &&
                          classic.find("<image") == std::string::npos,
                      "Classic (and any unknown id) is the purple square with the yellow eye");
                CHECK(eye.find("fill=\"#ffffff\"") != std::string::npos && eye.find("<image") != std::string::npos &&
                          eye.find("clip-path=\"url(#hym-eye-clip)\"") != std::string::npos && eye.find("hym-bg") == std::string::npos,
                      "The eye logo is the picture on a white rounded square");
                for (const std::string* m : {&pirate, &deluxe})
                    CHECK(m->find("<image") != std::string::npos && m->find("data:image/png;base64,iVBOR") != std::string::npos &&
                              m->find("<rect") == std::string::npos && m->find("hym-bg") == std::string::npos,
                          "The pirate logos are a plain transparent picture without a backing square");
                CHECK(pirate != deluxe && pirate != eye && eye != classic, "Each logo draws something different");
                for (const std::string* m : {&classic, &eye, &pirate, &deluxe})
                    CHECK(m->find("aria-label=\"PEROW eye mark\"") != std::string::npos && m->find("width=\"64\" height=\"64\"") != std::string::npos &&
                              m->find("viewBox=\"0 0 128 128\"") != std::string::npos && m->find("class=\"hyu-mark\"") != std::string::npos,
                          "Every logo keeps the label, size and class that pages and tests rely on");
                run("cfg_brand_logo:eye");
                const std::string st = horeyeus::build_settings_page_html(c, horeyeus::ExtensionsManager(), "appearance");
                for (const char* want : {"id=\"logo\"", "post('cfg_brand_logo:classic')", "post('cfg_brand_logo:eye')", "post('cfg_brand_logo:pirate')",
                                         "post('cfg_brand_logo:pirate_deluxe')", ">Classic</span>", ">Eye and key</span>", ">Pirate</span>", ">Pirate, detailed</span>",
                                         "data-keywords=\"logo icon brand mark\""})
                    CHECK(st.find(want) != std::string::npos, std::string("Settings has a logo tile: ") + want);
                CHECK(st.find("logo-pick on\" onclick=\"post('cfg_brand_logo:eye')") != std::string::npos &&
                          st.find("logo-pick\" onclick=\"post('cfg_brand_logo:classic')") != std::string::npos &&
                          st.find("logo-pick on\" onclick=\"post('cfg_brand_logo:pirate')") == std::string::npos,
                      "Only the chosen logo's tile is marked");
                CHECK(st.find("<div class=\"side-head\">" + horeyeus::build_horeyeus_mark_svg(32, "eye")) != std::string::npos,
                      "The Settings header shows the chosen logo");
                const std::string home = horeyeus::build_home_page_html(horeyeus::BookmarkManager(), c);
                const size_t foot = home.find("<footer class=\"home-foot\">");
                CHECK(foot != std::string::npos &&
                          home.find("aria-label=\"PEROW home\" title=\"PEROW home\">" + horeyeus::build_horeyeus_mark_svg(24, "eye"), foot) != std::string::npos,
                      "The foot of the start page shows the chosen logo");
            }
            // Reopen last tabs: off by default, never Tor-wide, only safe addresses.
            port::save_open_tabs(c, {"https://example.org/"}, root);
            CHECK(!fs::exists(port::open_tabs_path(root)) && port::load_open_tabs(c, root).empty(), "Nothing is kept while the setting is off");
            run("cfg_restore_tabs:1");
            port::save_open_tabs(c, {"https://example.org/a", "javascript:alert(1)", "file:///etc/passwd", "perow://act/?t=x", "perow://notes/"}, root);
            const auto back = port::load_open_tabs(c, root);
            CHECK(back.size() == 2 && back[0] == "https://example.org/a" && back[1] == "perow://notes/", "Only websites and built-in pages reopen");
            // Pinned tabs: written as "pin <address>", loaded first; a file without any pin line (older builds) loads unchanged.
            const std::vector<port::SavedTab> to_save = {{"https://a.example/", false}, {"https://b.example/", true},
                                                         {"https://c.example/", false}, {"https://d.example/", true}};
            port::save_open_session(c, to_save, root);
            const auto sess = port::load_open_session(c, root);
            CHECK(sess.size() == 4 && sess[0].url == "https://b.example/" && sess[0].pinned && sess[1].url == "https://d.example/" &&
                      sess[1].pinned && sess[2].url == "https://a.example/" && !sess[2].pinned && !sess[3].pinned,
                  "Pinned tabs are saved with a flag and come back first");
            CHECK(port::load_open_tabs(c, root).size() == 4, "The plain address list still lists every tab");
            {
                std::ofstream old_file(port::open_tabs_path(root), std::ios::binary | std::ios::trunc);
                old_file << "https://old.example/1\nhttps://old.example/2\n";
            }
            const auto legacy = port::load_open_session(c, root);
            CHECK(legacy.size() == 2 && !legacy[0].pinned && !legacy[1].pinned && legacy[1].url == "https://old.example/2",
                  "A session file from before pinned tabs loads with no pinned tab");
            c.tor_whole_browser = true;
            CHECK(port::load_open_tabs(c, root).empty(), "Nothing reopens while Tor covers the whole browser");
            CHECK(port::opens_page({"https://a.example/", "perow://ai/"}, "perow://ai") &&
                      !port::opens_page({"https://a.example/ai"}, "perow://ai"),
                  "A restored AI tab is found, so start-up does not open a second one");
            c.tor_whole_browser = false;
            run("cfg_restore_tabs:0");
            CHECK(!fs::exists(port::open_tabs_path(root)), "Switching it off forgets the saved tabs");
            const std::string settings = horeyeus::build_settings_page_html(c, horeyeus::ExtensionsManager(), "appearance");
            for (const char* want : {"id=\"layout\"", "id=\"start-page\"", "id=\"text-motion\"", "data-post=\"cfg_newtab\"",
                                     "cfg_restore_tabs", "cfg_search_custom:", "cfg_download_dir:", "cfg_home_bg_image:", "function choose(", "function shrinkPicture("})
                CHECK(settings.find(want) != std::string::npos, std::string("Settings page has the control: ") + want);
            fs::remove_all(root, ec);
            set_dev("1");
        }

        // ==================== PAGES FOR MISSING FEATURES ====================
        {
            horeyeus::UserConfig uc;
            uc.bridge_token = "tok123";
            const std::string un = horeyeus::build_unavailable_page_html(uc, "Pass<words>", "Why & how");
            CHECK(un.find("Not available on this system yet") != std::string::npos && un.find("Pass<words>") == std::string::npos &&
                      un.find("Why &amp; how") != std::string::npos && un.find("--accent") != std::string::npos,
                  "Missing features get a page on the shared design, text escaped");
            const std::string le = horeyeus::build_load_error_page_html(uc, "https://a.example/?<x>", "Error resolving host");
            CHECK(le.find("could not be found") != std::string::npos && le.find("&lt;x&gt;") != std::string::npos &&
                      le.find("<x>") == std::string::npos,
                  "Load error page picks the not-found artwork and escapes the URL");
            const std::string le_js = horeyeus::build_load_error_page_html(uc, "javascript:alert(1)", "Error resolving host");
            CHECK(le_js.find("Try again") == std::string::npos, "Load error page has no retry link for javascript: URLs");
            const std::string le_missing = horeyeus::build_load_error_page_html(uc, "https://a.example/missing", "no such perow page");
            CHECK(le_missing.find("There is no such page") != std::string::npos && le_missing.find("Try again") == std::string::npos,
                  "Missing PEROW page shows its heading and no retry link");
            const std::string le_refused = horeyeus::build_load_error_page_html(uc, "https://a.example/", "Connection refused");
            CHECK(le_refused.find("The site refused the connection") != std::string::npos,
                  "Connection refused reason gives the refused-connection heading");
            const std::string tb = horeyeus::build_tor_blocked_page_html(uc);
            CHECK(tb.find("post('tor_retry')") != std::string::npos && tb.find("post('tor_direct')") != std::string::npos &&
                      tb.find("@internal:tok123:") != std::string::npos && tb.find("--accent") != std::string::npos,
                  "Tor-blocked page uses the shared design and keeps both buttons");
        }

        // ==================== WINDOW LAYOUT RULES ====================
        // Toolbar order, tab look and strip geometry every port follows (chrome_layout.hpp).
        {
            namespace ch = horeyeus::chrome;
            auto names = [](const ch::ToolbarPlan& p) { std::string o; for (const auto& s : p.order) o += std::to_string(static_cast<int>(s.item)) + ","; return o; };
            const ch::ToolbarPlan classic = ch::toolbar_plan("classic", "top", "end");
            CHECK(classic.order.front().item == ch::Item::Back && classic.order.back().item == ch::Item::Menu &&
                      !classic.has(ch::Item::NewTab) && !classic.has(ch::Item::InlineTabs) && classic.hidden.empty(),
                  "Classic toolbar: navigation left, menu last, nothing hidden");
            const ch::ToolbarPlan cen = ch::toolbar_plan("centered", "inline", "toolbar");
            CHECK(cen.centered && cen.inline_tabs && cen.has(ch::Item::SpacerLeft) && cen.has(ch::Item::SpacerRight) &&
                      cen.has(ch::Item::NewTab) && cen.has(ch::Item::InlineTabs),
                  "Centered toolbar holds spacers, inline tabs and the toolbar + button");
            for (const auto& s : cen.order) if (s.item == ch::Item::Address) CHECK(!s.expand, "Centered address keeps its width");
            const ch::ToolbarPlan split = ch::toolbar_plan("split", "top", "end");
            CHECK(split.order.front().item == ch::Item::Settings && split.order.back().item == ch::Item::Home,
                  "Split toolbar: actions left, navigation right");
            const ch::ToolbarPlan minimal = ch::toolbar_plan("minimal", "top", "end");
            CHECK(minimal.is_hidden(ch::Item::Forward) && minimal.is_hidden(ch::Item::Settings) && !minimal.is_hidden(ch::Item::Menu) &&
                      minimal.has(ch::Item::Reload),
                  "Minimal toolbar hides secondary buttons but keeps the menu");
            CHECK(ch::toolbar_plan("cockpit", "top", "end").order.front().item == ch::Item::Privacy, "Cockpit toolbar starts with status");
            CHECK(classic.has(ch::Item::Ai) && minimal.is_hidden(ch::Item::Ai), "AI button sits in the toolbar except in minimal");
            CHECK(names(ch::toolbar_plan("nonsense", "top", "end")) == names(classic), "Unknown toolbar values fall back to classic");
            CHECK(ch::tab_look("pill").mark == ch::Mark::Fill && ch::tab_look("pill").radius == -1 &&
                      ch::tab_look("bracket").mono_caps && ch::tab_look("indicator").mark == ch::Mark::SideBar &&
                      ch::tab_look("classic").mark == ch::Mark::ShortLine && ch::tab_look("folder").mark == ch::Mark::Folder &&
                      ch::tab_look("underline").mark == ch::Mark::Underline,
                  "Every tab style has a native look");
            const ch::Metrics m = ch::metrics("regular", ch::Place::Top);
            CHECK(ch::metrics("compact", ch::Place::Top).toolbar_h < m.toolbar_h && ch::metrics("comfortable", ch::Place::Top).toolbar_h > m.toolbar_h,
                  "Density changes toolbar height");
            const ch::StripGeom h = ch::strip_geom(3, 1000, 44, false, ch::PlusAt::End, m, 44);
            CHECK(h.tabs.size() == 3 && h.tabs[1].x > h.tabs[0].x && h.plus.x > h.tabs[2].x && h.tabs[0].w == m.tab_max &&
                      h.closes[0].x + h.closes[0].w == h.tabs[0].x + h.tabs[0].w,
                  "Horizontal strip: tabs in a row, + after them");
            const ch::StripGeom st = ch::strip_geom(3, 1000, 44, false, ch::PlusAt::Start, m, 44);
            CHECK(st.plus.x < st.tabs[0].x && ch::strip_geom(3, 1000, 44, false, ch::PlusAt::Toolbar, m, 44).plus.empty(),
                  "+ before the tabs, or none in the strip when it lives in the toolbar");
            const ch::StripGeom v = ch::strip_geom(3, 220, 800, true, ch::PlusAt::End, m, 44);
            CHECK(v.vertical && v.tabs[1].y > v.tabs[0].y && v.tabs[0].x == v.tabs[1].x && v.plus.y > v.tabs[2].y &&
                      ch::along(v.tabs[1], true) == v.tabs[1].y && ch::length(v.tabs[1], true) == m.strip_h,
                  "Side strip: tabs stacked, drag runs along y");
            const ch::StripGeom many = ch::strip_geom(40, 800, 44, false, ch::PlusAt::End, m, 44);
            CHECK(many.tabs[0].w == m.tab_min, "Many tabs shrink to the minimum width");
            const ch::TabFit few = ch::tab_fit(3, 1000, 2, 36, 220, 96), mid = ch::tab_fit(8, 1000, 2, 36, 220, 96);
            CHECK(few.tab == 220 && few.active == 220, "A few tabs keep the full width");
            CHECK(mid.tab == (1000 - 14) / 8 && mid.active == mid.tab, "More tabs share the strip evenly");
            CHECK(ch::tab_fit(8, 700, 2, 36, 220, 96).tab < mid.tab, "A narrower window makes the tabs smaller");
            const ch::TabFit tight = ch::tab_fit(15, 1000, 2, 36, 220, 96);
            CHECK(tight.active == 96 && tight.tab < 96 && tight.active + 14 * (tight.tab + 2) <= 1000,
                  "The active tab stays usable and all tabs still fit");
            const ch::TabFit full = ch::tab_fit(60, 1000, 2, 36, 220, 96);
            CHECK(full.tab == 36 && full.active == 96, "Tabs stop at the smallest size");
            CHECK(ch::tab_fit(0, 1000, 2, 36, 220, 96).tab == 220 && ch::tab_fit(1, 10, 2, 36, 220, 96).active == 96,
                  "No tabs and a tiny strip are safe");
            // Pinned tabs: group order, drop slots, width share, close rules.
            const std::vector<bool> pf{true, true, false, false, false};  // two pinned, three others
            CHECK(ch::pinned_count(pf) == 2 && ch::pin_slot(pf, 3) == 2 && ch::pin_slot(pf, 1) == 1 && ch::pin_slot(pf, 0) == 1,
                  "Pinning goes to the end of the pinned group, unpinning to the start of the others");
            const auto g_pinned = ch::group_range(pf, 0), g_other = ch::group_range(pf, 3);
            CHECK(g_pinned.first == 0 && g_pinned.second == 1 && g_other.first == 2 && g_other.second == 4,
                  "Each tab may move only inside its own group");
            CHECK(ch::clamp_drop_slot(pf, 4, 0) == 2 && ch::clamp_drop_slot(pf, 2, 1) == 2 && ch::clamp_drop_slot(pf, 3, 99) == 4,
                  "An unpinned tab dropped among the pinned ones lands right behind them");
            const std::vector<bool> none2, unpinned2{false, false};
            CHECK(ch::clamp_drop_slot(pf, 0, 4) == 1 && ch::clamp_drop_slot(pf, 1, 0) == 0 && ch::clamp_drop_slot(none2, 0, 7) == 7 &&
                      ch::clamp_drop_slot(unpinned2, 1, 0) == 0,
                  "A pinned tab cannot leave the pinned group; with no pinned tabs nothing changes");
            CHECK(ch::new_tab_slot(pf, 0) == 2 && ch::new_tab_slot(pf, 5) == 5 && ch::new_tab_slot(none2, 0) == 0,
                  "New tabs open after the pinned group");
            const ch::TabFit plain = ch::tab_fit(6, 1000 - 2 * (40 + 2), 2, 36, 220, 96);  // the two pinned tabs and their gaps come off first
            const ch::TabFit shared = ch::tab_fit_pinned(8, 2, 1000, 2, 40, 36, 220, 96);
            CHECK(shared.tab == plain.tab && shared.active == plain.active,
                  "Two pinned tabs are taken out of the share: the other six get what is left");
            CHECK(ch::tab_fit_pinned(3, 3, 1000, 2, 40, 36, 220, 96).tab == 220 && ch::tab_fit_pinned(4, 9, 1000, 2, 40, 36, 220, 96).tab == 220 &&
                      ch::tab_fit_pinned(5, 0, 700, 2, 40, 36, 220, 96).tab == ch::tab_fit(5, 700, 2, 36, 220, 96).tab,
                  "All-pinned and no-pinned strips are safe");
            const std::vector<bool> all_pinned{true, true}, none;
            CHECK(ch::next_unpinned(pf, 0) == 2 && ch::next_unpinned(pf, 4) == 2 && ch::next_unpinned(pf, 2) == 3 &&
                      !ch::next_unpinned(all_pinned, 0) && !ch::next_unpinned(none, 0),
                  "Ctrl+W on a pinned tab goes to the next unpinned one, or nowhere");
            const std::vector<bool> mixed{false, true, false, true, false};
            const std::vector<std::size_t> o04{0, 4}, r24{2, 4}, o024{0, 2, 4};
            CHECK(ch::close_others_slots(mixed, 2) == o04 && ch::close_right_slots(mixed, 0) == r24 &&
                      ch::close_right_slots(mixed, 4).empty() && ch::close_others_slots(mixed, 1) == o024,
                  "Close other tabs / to the right never include pinned tabs");
            CHECK(ch::linux_metrics("", ch::Place::Top).tab_min == 96 && ch::linux_metrics("", ch::Place::Top).tab_max == 208 &&
                      ch::linux_metrics("compact", ch::Place::Top).tab_max == ch::metrics("compact", ch::Place::Top).tab_max &&
                      ch::linux_metrics("", ch::Place::Inline).tab_max == ch::metrics("", ch::Place::Inline).tab_max &&
                      ch::kActiveCloseFromW < ch::kTitleFromW && ch::kTitleFromW <= ch::kCloseFromW,
                  "a tab of the GTK window is 96 to 208 wide; other densities and places keep their widths");
            CHECK(ch::tab_min_width("tiny", m) < ch::tab_min_width("small", m) &&
                      ch::tab_min_width("small", m) < ch::tab_min_width("readable", m) && ch::tab_min_width("readable", m) == m.tab_min,
                  "Smallest tab size: three steps");
            CHECK(v.tabs[0].contains(v.tabs[0].x + 1, v.tabs[0].y + 1) && !v.tabs[0].contains(v.tabs[1].x + 1, v.tabs[1].y + 1),
                  "Hit test of a tab box");
        }

        // ==================== PAGE ACTIONS ====================
        // Page actions routed around the bridge (page_actions.hpp): token required, batched, back stays internal.
        {
            namespace pa = horeyeus::page_actions;
            const std::string tok = "abc123";
            auto a = pa::parse_act("perow://act/?t=abc123&m=reskins_install%3Aclassic%2Clagoon&m=reskin_switch%3Alagoon&n=x1&back=perow%3A%2F%2Freskins%2F", tok);
            CHECK(a.ok && a.messages.size() == 2 && a.messages[0] == "reskins_install:classic,lagoon" &&
                      a.messages[1] == "reskin_switch:lagoon" && a.back == "perow://reskins/" && a.nonce == "x1",
                  "parse_act decodes batched messages, nonce and back page");
            CHECK(!pa::parse_act("perow://act/?t=wrong&m=priv_js_toggle", tok).ok, "Wrong token must be rejected");
            CHECK(!pa::parse_act("perow://act/?m=priv_js_toggle", tok).ok, "Missing token must be rejected");
            CHECK(!pa::parse_act("perow://act/?t=abc123&m=x", "").ok, "Empty bridge token never authorizes");
            CHECK(pa::parse_act("perow://act/?t=abc123&m=x&back=https%3A%2F%2Fevil.example%2F", tok).back == "perow://home/",
                  "back must stay on a perow:// page");
            CHECK(pa::return_page("perow://settings/?tab=themes').alert(1)//").find("').alert") == std::string::npos,
                  "return_page strips quote characters from back");
            CHECK(pa::route_script("tok<>\"1").find("<>") == std::string::npos, "route_script keeps only token characters");
            // Settings do not reload on every change: cfg_* keep the real bridge there, and any act round trip keeps the place.
            {
                const std::string plain = pa::route_script("tok");
                const std::string settings = pa::route_script("tok", pa::settings_direct_messages());
                CHECK(plain.find("'cfg_'") == std::string::npos, "Other built-in pages still route cfg_* through the act route");
                CHECK(settings.find("'cfg_'") != std::string::npos && settings.find("'websug:'") != std::string::npos,
                      "The settings page keeps the real bridge for cfg_* next to the live-page messages");
                CHECK(pa::route_script("tok", {"x'];alert(1);//"}).find("alert(1)") == std::string::npos,
                      "Extra direct prefixes cannot break out of the script");
                CHECK(settings.find("__hyKeep") != std::string::npos && settings.find("hy_pos") != std::string::npos &&
                          settings.find("window.scrollTo(0,o.y)") != std::string::npos && settings.find("hy-noenter") != std::string::npos,
                      "The act route remembers the scroll position and comes back without the entrance animation");
                CHECK(settings.find("keep();location.replace(u)") != std::string::npos,
                      "The place is remembered right before the act navigation");
                CHECK(settings.find("m.length>" + std::to_string(pa::kMaxMessageChars) + ")return") != std::string::npos,
                      "The message length cap stays on the routed post");
                namespace pm2 = horeyeus::page_actions;
                CHECK(!pm2::parse_act("perow://act/?t=abc123&m=cfg_x%3A1&back=perow%3A%2F%2Fact%2F", "abc123").back.empty() &&
                          pm2::parse_act("perow://act/?t=abc123&m=cfg_x%3A1&back=perow%3A%2F%2Fact%2F", "abc123").back == "perow://home/",
                      "back can never be the act page itself");
                horeyeus::UserConfig sc;
                const std::string page = horeyeus::build_settings_page_html(sc, horeyeus::ExtensionsManager(), "privacy");
                CHECK(page.find("function post(m){keepPlace();") != std::string::npos && page.find("window.__hyKeep=keepPlace") != std::string::npos &&
                          page.find("y:Math.round(window.pageYOffset||0)") != std::string::npos,
                      "Settings remembers its section and scroll position on every post");
                CHECK(page.find("window.scrollTo(0,y)") != std::string::npos,
                      "Settings scrolls back to the remembered position after a reload");
            }
            horeyeus::UserConfig rc;
            CHECK(rc.theme_follows_reskin, "Reskins bring their colours by default");
            rc.import_config_text("theme_follows_reskin=0\n");
            CHECK(!rc.theme_follows_reskin, "theme_follows_reskin=0 loads from config");
            CHECK(!horeyeus::beta::preset_theme_code("lagoon").empty() && horeyeus::beta::preset_theme_code("classic").empty(),
                  "preset_theme_code returns reskin colours, none for Original");
            CHECK(horeyeus::corners::gtk_css("round", 1.0).find("#url-entry") != std::string::npos &&
                      horeyeus::corners::gtk_css("round", 1.0).find("999px") != std::string::npos &&
                      horeyeus::corners::gtk_css("square", 1.0).find("#menu-btn") != std::string::npos,
                  "Toolbar controls become pills when round and rectangles when square");
        }
    }
    return 0;
}
