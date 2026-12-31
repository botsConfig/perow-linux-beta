// `build/test_suite --emit-html <dir>` writes sample pages instead of running tests. Here and not in test_suite.cpp:
// the page builders are costly to compile, and this unit needs them for its tests anyway.
int test_emit_html(const fs::path& output) {
    fs::create_directories(output);
    horeyeus::BookmarkManager bm;
    bm.init((output / "bookmarks.txt").string());
    bm.add_or_update_page("javascript:alert(1)", "Untrusted bookmark");
    horeyeus::ExtensionsManager em;
    em.init((output / "extensions").string());
    for (const auto& theme : horeyeus::UserConfig::all_themes()) {
        horeyeus::UserConfig cfg;
        cfg.bridge_token = horeyeus::UserConfig::new_bridge_token();
        cfg.set_theme_by_name(theme.first);
        std::ofstream(output / (theme.first + "-home.html")) << horeyeus::build_home_page_html(bm, cfg);
        std::ofstream(output / (theme.first + "-bookmarks.html")) << horeyeus::build_bookmarks_page_html(bm, cfg);
        for (const char* tab : {"general", "themes", "extensions"}) {
            std::ofstream(output / (theme.first + "-settings-" + tab + ".html"))
                << horeyeus::build_settings_page_html(cfg, em, tab);
        }
        std::ofstream(output / (theme.first + "-notes.html"))
            << horeyeus::build_notes_page_html(cfg, "{\"activeBoardId\":\"b1\",\"boards\":[]}");
    }
    std::ofstream(output / "boot.js") << horeyeus::kBootUserScript;
    std::ofstream(output / "passkey-shim.js") << horeyeus::passkeys::build_passkey_shim_script("emit-token", false);
    horeyeus::HoreyeusExtension ext;
    ext.id = "test";
    ext.enabled = true;
    ext.global = false;
    ext.site_pattern = "https://trusted.example/private";
    ext.js_code = "window.hit=true;";
    std::ofstream(output / "extension.js") << horeyeus::ExtensionsManager::build_live_apply_script(ext);
    return 0;
}
