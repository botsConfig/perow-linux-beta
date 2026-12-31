// Tests of fix 15 of 2.9.0 (findings of tester D, two leftovers of fix 07). Included by tests/test_suite.cpp after the CHECK macro.

#include <regex>

static bool f15_has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

// D-D1: a button of the privacy check-up, and a control further down that a line reads, both show the new state at once.
static int f15_checkup() {
    namespace pc = horeyeus::privacy_checkup;
    horeyeus::UserConfig cfg;
    for (const char* msg : {"cfg_strict_trk:1", "cfg_cleantrack:1"}) {
        pc::CheckItem it;
        it.message = msg;
        const std::string js = pc::detail::button_action(it);
        CHECK(f15_has(js, "chkKeep();post('" + it.message + "');setTimeout(()=>location.reload(),150)"),
              std::string("fix15-1: the card button loads Settings again after ") + msg);
    }
    bool all = true;
    for (const auto& it : pc::items(cfg))
        if (!it.message.empty()) all = all && f15_has(pc::detail::button_action(it), "location.reload()");
    CHECK(all, "fix15-1: every card button loads the page again");
#if defined(__linux__)
    const std::string card = pc::card_html(cfg);
    for (const char* sel : {"[data-post=cfg_https_only]", "[data-post=cfg_strict_trk]", "[data-post=cfg_cleantrack]", "[data-post=cfg_adblock]",
                            "[data-post=cfg_clear_cookies_exit]", "[data-post=cfg_websug]", "[data-post=cfg_restore_tabs]",
                            "[data-post=cfg_debuglogs]", "#cfg-block-popups"})
        CHECK(f15_has(card, sel), std::string("fix15-1: a change of this control rebuilds the card: ") + sel);
    CHECK(f15_has(card, "b.previousElementSibling.id==='cfg-filter-list'"), "fix15-1: saving the list file rebuilds the card");
#endif
    return 0;
}

// D-D5: a text that names a shortcut says the key the keymap has, and none without one.
static int f15_keys() {
    using horeyeus::keybinds::Keymap;
    Keymap keys;
    CHECK(horeyeus::first_keys(keys, "downloads") == "Ctrl+J" && horeyeus::with_keys("Downloads", "Ctrl+J") == "Downloads (Ctrl+J)" &&
              horeyeus::with_keys("Downloads", "") == "Downloads",
          "fix15-3: the key stands in a bracket, and there is none without a key");
    keys.remove("palette", "ctrl+k");
    keys.remove("palette", "ctrl+shift+a");
    keys.add("reopen_tab", "ctrl+alt+u");
    keys.remove("reopen_tab", "ctrl+shift+t");
    std::string tips;
    for (const auto& t : horeyeus::home_tips(false, keys)) tips += t + "\n";
    CHECK(!f15_has(tips, "Quick find") && f15_has(tips, "Ctrl+Alt+U</kbd> reopens the tab") && !f15_has(tips, "Ctrl+Shift+T") &&
              horeyeus::home_tips(false, keys).size() == horeyeus::home_tips(false, Keymap{}).size() - 1,
          "fix15-3: the tips name the keys of now, and a tip without a key is left out");

    // The pages read the keymap file.
    const std::string root = horeyeus::UserConfig::data_root_dir();
    const fs::path file = Keymap::path(root), kept = fs::path(file.string() + ".f15");
    std::error_code ec;
    fs::create_directories(root, ec);
    fs::remove(kept, ec);
    fs::rename(file, kept, ec);
    const auto write = [&](const char* text) { std::ofstream(file, std::ios::binary | std::ios::trunc) << text; };
    write("downloads=ctrl+shift+l\nbookmark=ctrl+alt+b\nsplit=\nbookmarks_bar=\ndevtools=f8\nhighlight=alt+h\n");
    const std::string dl = horeyeus::downloads_empty_text(), bm = horeyeus::build_bookmarks_page_html(std::vector<horeyeus::BookmarkPageRow>{}, horeyeus::UserConfig{}),
                      row = horeyeus::settings_keys_text("See saved files and progress", "downloads"),
                      split = horeyeus::settings_keys_text("View two tabs side by side", "split"),
                      bar = horeyeus::settings_bookmarks_bar_text(), tools = horeyeus::settings_inspector_text();
    write("downloads=\nbookmark=\ndevtools=\nhighlight=\n");
    const std::string no_dl = horeyeus::downloads_empty_text(), no_bm = horeyeus::build_bookmarks_page_html(std::vector<horeyeus::BookmarkPageRow>{}, horeyeus::UserConfig{}),
                      no_tools = horeyeus::settings_inspector_text();
    const std::string hl = horeyeus::highlights::page_html(horeyeus::UserConfig{}, {}, "", true);
    fs::remove(file, ec);
    fs::rename(kept, file, ec);
    CHECK(f15_has(dl, "appear here (Ctrl+Shift+L).") && f15_has(dl, "data-keys=\"Ctrl+Shift+L\""), "fix15-3: the empty downloads page: " + dl);
    CHECK(f15_has(bm, "Press Ctrl+Alt+B or click the star") && f15_has(bm, "data-keys=\"Ctrl+Alt+B\""), "fix15-3: the empty bookmarks page");
    CHECK(f15_has(row, "progress (Ctrl+Shift+L)") && split == "View two tabs side by side" &&
              bar == "Show your bookmarks in a row under the toolbar.",
          "fix15-3: the rows of Settings: " + row + " | " + split + " | " + bar);
    CHECK(f15_has(tools, "active tab (F8)") && no_tools == "Inspect DOM, network and console on the active tab",
          "fix15-3: the developer tools row: " + tools);
    CHECK(no_dl == "Files you download appear here." && f15_has(no_bm, "<p class=\"muted\">Click the star to save a page.</p>"),
          "fix15-3: without a key the pages say no key");
    CHECK(f15_has(hl, "Select text on a website and choose Highlight in the page menu.") && !f15_has(hl, "Ctrl+Alt+G"),
          "fix15-3: the highlights page without a key");
    return 0;
}

// D-D6: no command names in the messages, and a theme saved from the colour editor is not called shared.
static int f15_messages() {
    horeyeus::PrivacyManager pm;
    pm.init_directories(test_tmp_path("fix15-privacy").string());
    std::string trackers, cookies;
    pm.remove_trackers({}, [&](const std::string& s) { trackers = s; });
    pm.remove_all_cookies({}, [&](const std::string& s) { cookies = s; });
    CHECK(f15_has(trackers, "strict tracker blocking ON") && !f15_has(trackers, "ITP") && !f15_has(trackers, "(:"),
          "fix15-4: the tracker message: " + trackers);
    CHECK(f15_has(cookies, "ALL COOKIES REMOVED: purged") && !f15_has(cookies, "(:"), "fix15-4: the cookie message: " + cookies);

    const std::string own = "PTHEME1:Mine|101010|202020|fefefe|ffcc00|00cc88|ff4444|333333|own";
    CHECK(horeyeus::is_own_theme_message("theme_import:" + own) && !horeyeus::is_own_theme_message("theme_install:" + own) &&
              !horeyeus::is_own_theme_message("theme_import:" + own.substr(0, own.size() - 4)),
          "fix15-4: only the colour editor's theme is the user's own");
    horeyeus::UserConfig cfg;
    horeyeus::ExtensionsManager em;
    em.init(test_tmp_path("fix15-ext").string());
    CHECK(f15_has(horeyeus::build_settings_page_html(cfg, em), "post('theme_import:'+code+'|own')") &&
              cfg.import_shared_theme(own, true) && cfg.custom_theme_label == "Mine" && cfg.custom_palette.border == "#333333",
          "fix15-4: the editor marks its theme and the mark changes nothing in it");
    return 0;
}

// D-D8: a status line says the words of the control, never the stored value.
static int f15_values() {
    horeyeus::UserConfig cfg;
    horeyeus::ExtensionsManager em;
    em.init(test_tmp_path("fix15-ext2").string());
    const std::string page = horeyeus::build_settings_page_html(cfg, em);
    bool options = true;
    for (const char* mode : {"always", "new_tab_only", "never"})
        options = options && std::regex_search(page, std::regex("<option value=\"" + std::string(mode) + "\"[^>]*>" +
                                                                horeyeus::settings_bookmarks_bar_label(mode) + "</option>"));
    CHECK(options, "fix15-5: the bookmarks bar words are those of the drop-down");
    cfg.search_engine = "wiki";
    const std::string wiki = horeyeus::settings_engine_label(cfg);
    cfg.search_engine = "ddg";
    const std::string ddg = horeyeus::settings_engine_label(cfg);
    cfg.search_engine = "custom";
    cfg.custom_search_url = "https://example.com/?q=%s";
    CHECK(wiki == "Wikipedia" && ddg == "DuckDuckGo" && horeyeus::settings_engine_label(cfg) == "Custom",
          "fix15-5: the search engine words");

    const std::string root = test_tmp_path("fix15-port").string();
    fs::create_directories(root);
    horeyeus::keybinds::Keymap keys;
    horeyeus::site_modes::Rules rules;
    const auto firefox = horeyeus::port::apply_setting("kb_preset:firefox", cfg, keys, rules, root);
    const auto plain = horeyeus::port::apply_setting("kb_preset:default", cfg, keys, rules, root);
    CHECK(firefox.toast == "Shortcuts set to the Firefox preset" && plain.toast == "Shortcuts set to the PEROW default preset",
          "fix15-5: the shortcut set by its name: " + plain.toast);
    CHECK(f15_has(page, ".segmented>button{white-space:nowrap}"), "fix15-5: a search engine button never breaks its word");
    return 0;
}

// Leftovers of fix 07: the chip's "Remove ... from ..." and the saved message follow the language.
static int f15_leftovers() {
    const horeyeus::keybinds::Action* a = horeyeus::keybinds::find_action("new_tab");
    horeyeus::keybinds::Keymap keys;
    const std::string row = horeyeus::shortcut_groups::row_html(*a, keys);
    CHECK(f15_has(row, "class=\"pill kb-chip\" data-c=\"ctrl+t\"") && !f15_has(row, "translate=\"no\""),
          "fix15-7: the chip's button is translated");

    const std::string lang = "de", root = test_tmp_path("fix15-keys").string();
    fs::create_directories(root);
    const std::string* before = horeyeus::ui_i18n::ui_language_source();
    horeyeus::ui_i18n::ui_language_source() = &lang;
    const std::string note = horeyeus::port::save_recorded_shortcut("new_tab", "ctrl+alt+shift+u", keys, root);
    const std::string word = horeyeus::ui_i18n::say("New tab");
    horeyeus::ui_i18n::ui_language_source() = before;
    CHECK(word != "New tab" && f15_has(note, "-> " + word) && !f15_has(note, "New tab"), "fix15-7: the action of the saved message: " + note);
    return 0;
}

static int run_fix_15_tests() {
    if (f15_checkup() != 0) return 1;
    if (f15_keys() != 0) return 1;
    if (f15_messages() != 0) return 1;
    if (f15_values() != 0) return 1;
    if (f15_leftovers() != 0) return 1;
    return 0;
}
