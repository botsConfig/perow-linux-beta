// The last good copy of config.ini: lost settings come back, and what the user removed does not stay in the copy.
// Included by tests/test_unit_1.cpp; kRunOrder in tests/test_suite.cpp says when it runs.

static int run_r12_good_config_tests() {
    using horeyeus::UserConfig;
    const auto slurp = [](const fs::path& f) {
        std::ifstream in(f, std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    const fs::path root = test_tmp_path("good-config");
    std::error_code ec;
    // A profile that has been started once with its own settings: config.ini and the copy.
    const auto started = [&](const char* name) {
        const fs::path f = root / name / "config.ini";
        fs::create_directories(f.parent_path());
        UserConfig c;
        c.mouse_gestures = true;
        c.ask_download_location = true;
        c.clear_cookies_on_exit = true;
        c.restore_tabs = true;
        c.cookie_keep_sites = "example.com,example.org";
        c.save(f.string());
        UserConfig first;
        first.load_at_start(f.string());
        return f;
    };
    const auto copy_of = [](const fs::path& f) { return fs::path(f.string() + ".good"); };

    const fs::path a = started("a");
    CHECK(slurp(copy_of(a)) == slurp(a), "good config: a start with a good file writes the copy");
#if !defined(_WIN32)
    CHECK((fs::status(copy_of(a)).permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none,
          "good config: the copy is private");
#endif

    for (const std::string& lost : {std::string("missing"), std::string(), std::string(64, '\0')}) {
        const fs::path f = started("lost");
        if (lost == "missing") fs::remove(f);
        else std::ofstream(f, std::ios::binary | std::ios::trunc) << lost;
        UserConfig c;
        c.load_at_start(f.string());
        CHECK(c.restored_from_copy && c.mouse_gestures && c.cookie_keep_sites == "example.com,example.org" &&
                  slurp(f) == slurp(copy_of(f)),
              "good config: a missing, empty or zeroed file comes back from the copy");
        fs::remove_all(f.parent_path(), ec);
    }

    const fs::path u = started("unreadable");
    const std::string before = slurp(u);
    fs::permissions(u, fs::perms::none, fs::perm_options::replace, ec);
    if (!std::ifstream(u).is_open()) {  // where permissions stop nobody, this case cannot be made
        UserConfig c;
        c.load_at_start(u.string());
        CHECK(c.restored_from_copy && c.mouse_gestures, "good config: an unreadable file is answered with the copy");
        fs::permissions(u, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, ec);
        CHECK(slurp(u) == before, "good config: an unreadable file is not touched");
    }
    fs::permissions(u, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, ec);

    {
        const fs::path f = root / "new" / "config.ini";
        UserConfig c;
        c.load_at_start(f.string());
        CHECK(!c.restored_from_copy && c.release_seen == horeyeus::kBetaRelease && !fs::exists(f) && !fs::exists(copy_of(f)),
              "good config: without a copy a missing file is a new profile");
    }
    {
        const fs::path f = started("reset");
        const std::string good = slurp(copy_of(f));
        UserConfig().save(f.string() + ".fresh");
        fs::rename(f.string() + ".fresh", f);
        UserConfig c;
        c.load_at_start(f.string());
        CHECK(!c.restored_from_copy && slurp(copy_of(f)) == good, "good config: a reset file does not replace the copy");
        CHECK(horeyeus::good_copy::keep_old_copy(0, 4) && !horeyeus::good_copy::keep_old_copy(1, 4) &&
                  !horeyeus::good_copy::keep_old_copy(0, 3),
              "good config: less than a quarter of four or more keeps the copy");
    }
    {
        const fs::path f = started("removed");
        UserConfig c;
        c.load(f.string());
        c.cookie_keep_sites = "example.org";
        c.save(f.string());
        CHECK(slurp(copy_of(f)).find("example.com") == std::string::npos, "good config: a removed site leaves the copy");
        const std::string before = slurp(copy_of(f));
        c.reset_to_defaults();
        c.save(f.string());
        CHECK(slurp(copy_of(f)) == before, "good config: a save that resets everything at once leaves the copy");
        c.refresh_good_copy(f.string());
        CHECK(slurp(copy_of(f)) == slurp(f), "good config: after a reset the copy is the reset file");
        fs::remove(f);
        c.refresh_good_copy(f.string());
        CHECK(!fs::exists(copy_of(f)), "good config: without a file to read the copy goes");
    }
    {
        const fs::path f = started("forget");
        horeyeus::PrivacyManager pm;
        UserConfig c;
        c.load(f.string());
        std::ofstream(copy_of(f), std::ios::app) << "autofill_enabled=1\n";
        c.cookie_keep_sites = "example.org";
        c.save(f.string());
        horeyeus::forget_lists::forget(c, pm, f.string(), "example.com");
        CHECK(slurp(copy_of(f)) == slurp(f), "good config: forgetting a site refreshes the copy");
    }
    {
        const fs::path f = started("damaged");
        std::ofstream(copy_of(f), std::ios::trunc) << "nothing here";
        fs::remove(f);
        UserConfig c;
        c.load_at_start(f.string());
        CHECK(!c.restored_from_copy && !fs::exists(f), "good config: a damaged copy is ignored");
    }
    fs::remove_all(root, ec);
    return 0;
}
