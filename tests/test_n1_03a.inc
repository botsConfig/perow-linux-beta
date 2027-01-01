// Tests of item n1_03a. Included by tests/test_suite.cpp after the CHECK macro.
static int run_n1_03a_tests() {
    using horeyeus::UserConfig;
    const std::filesystem::path dir = test_tmp_path("n1-03a");
    std::filesystem::create_directories(dir);

    // The opt-out signal is on by default, off stays off after a restart, a reset turns it on again.
    {
        UserConfig c;
        CHECK(c.gpc_enabled, "n1-03a: on by default");
        const std::string path = (dir / "off.ini").string();
        c.gpc_enabled = false;
        c.save(path);
        UserConfig loaded;
        loaded.load(path);
        CHECK(!loaded.gpc_enabled, "n1-03a: off survives save and load");
        loaded.reset_to_defaults();
        CHECK(loaded.gpc_enabled, "n1-03a: reset gives on");
    }
    // A config written before the setting existed reads on.
    {
        const std::string path = (dir / "old.ini").string();
        std::ofstream(path) << "strip_tracking_params=1\n";
        UserConfig old;
        old.load(path);
        CHECK(old.strip_tracking_params && old.gpc_enabled, "n1-03a: an old config without the key reads on");
    }
    // The message of the switch.
    {
        UserConfig c;
        horeyeus::keybinds::Keymap keys;
        horeyeus::site_modes::Rules rules;
        CHECK(horeyeus::port::apply_setting("cfg_gpc:0", c, keys, rules, dir.string()).handled && !c.gpc_enabled,
              "n1-03a: cfg_gpc:0 turns it off");
        CHECK(horeyeus::port::apply_setting("cfg_gpc:1", c, keys, rules, dir.string()).handled && c.gpc_enabled,
              "n1-03a: cfg_gpc:1 turns it on");
        const auto* message = horeyeus::page_messages::find("cfg_gpc:");
        CHECK(message && message->ports == (horeyeus::page_messages::kLinux | horeyeus::page_messages::kWindows), "n1-03a: a page message of Linux and Windows");
    }
#if defined(__linux__) && !defined(__APPLE__)
    // The row is in Settings, and left out when the engine has no such feature.
    {
        UserConfig c;
        horeyeus::ExtensionsManager exts;
        const auto page = [&] {
            return horeyeus::build_settings_page_html(c, exts, "advanced", nullptr, horeyeus::AccountSession(), true);
        };
        const std::string with = page();
        CHECK(with.find("data-post=\"cfg_gpc\" checked") != std::string::npos, "n1-03a: the switch, on");
        CHECK(with.find("Tell websites not to sell or share my data") != std::string::npos, "n1-03a: the row title");
        c.gpc_enabled = false;
        CHECK(page().find("data-post=\"cfg_gpc\" checked") == std::string::npos, "n1-03a: the switch, off");
        c.gpc_enabled = true;  // nothing changed, so no other card names the message
        horeyeus::g_gpc_available = false;
        const std::string without = page();
        horeyeus::g_gpc_available = true;
        CHECK(without.find("data-post=\"cfg_gpc\"") == std::string::npos, "n1-03a: no switch without the engine feature");
    }
#endif
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    return 0;
}
