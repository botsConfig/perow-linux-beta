// Defaults are never written over a good config.ini, and a save of all browsing data that fails keeps the old copy.
// Included by tests/test_unit_1.cpp; kRunOrder in tests/test_suite.cpp says when it runs.

static int run_r12_settings_lost_tests() {
    using horeyeus::UserConfig;
    namespace later = horeyeus::save_later;
    const auto slurp = [](const fs::path& f) {
        std::ifstream in(f, std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    const auto lines = [](const std::string& text) {
        std::set<std::string> out;
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) out.insert(line);
        return out;
    };
    // The lines of `a` that `b` does not have.
    const auto gone = [&](const std::string& a, const std::string& b) {
        std::vector<std::string> out;
        const auto other = lines(b);
        for (const auto& l : lines(a))
            if (!other.count(l)) out.push_back(l);
        return out;
    };
    const fs::path root = test_tmp_path("settings-lost");
    fs::create_directories(root);
    std::error_code ec;
    const auto lock_out = [&](const fs::path& f) { fs::permissions(f, fs::perms::none, fs::perm_options::replace, ec); };
    const auto let_in = [&](const fs::path& f) {
        fs::permissions(f, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, ec);
    };
    const auto make_good = [](const fs::path& f) {
        UserConfig c;
        c.mouse_gestures = true;
        c.ask_download_location = true;
        c.ai_idle_unload_min = 33;
        c.save(f.string());
    };
    // Where permissions stop nobody (Windows, root), the unreadable cases cannot be made.
    const fs::path probe = root / "probe";
    std::ofstream(probe) << "x";
    lock_out(probe);
    const bool can_lock = !std::ifstream(probe).is_open();
    let_in(probe);

    if (can_lock) {
        // ---- unreadable at load, readable at save ----
        const fs::path a = root / "a" / "config.ini";
        make_good(a);
        const std::string before_a = slurp(a);
        UserConfig cfg_a;
        lock_out(a);
        cfg_a.load(a.string());
        let_in(a);
        cfg_a.ai_idle_unload_min = 44;
        cfg_a.save(a.string());
        const std::string after_a = slurp(a);
        CHECK(gone(before_a, after_a) == std::vector<std::string>{"ai_idle_unload_min=33"} &&
                  gone(after_a, before_a) == std::vector<std::string>{"ai_idle_unload_min=44"},
              "settings lost: after a load that could not read, only the changed key is written");

        // ---- readable at load, unreadable at save ----
        const fs::path b = root / "b" / "config.ini";
        make_good(b);
        const std::string before_b = slurp(b);
        UserConfig cfg_b;
        cfg_b.load(b.string());
        lock_out(b);
        int told = 0;
        const auto failed = later::queue().failed;
        later::queue().failed = [&told](const std::string&) { ++told; };
        cfg_b.ai_idle_unload_min = 44;
        cfg_b.save(b.string());
        later::queue().failed = failed;
        let_in(b);
        CHECK(told == 1, "settings lost: a save over an unreadable file is a failed save");
        CHECK(slurp(b) == before_b, "settings lost: an unreadable file stays byte for byte");
        cfg_b.save(b.string());
        CHECK(gone(slurp(b), before_b) == std::vector<std::string>{"ai_idle_unload_min=44"},
              "settings lost: the change goes out with the next save");
    }

    // ---- nothing stored: everything is written ----
    {
        const fs::path missing = root / "c" / "config.ini";
        UserConfig fresh;
        fresh.load(missing.string());
        fresh.save(missing.string());
        CHECK(slurp(missing).find("ai_idle_unload_min=10") != std::string::npos, "settings lost: a missing file gets the defaults");
        const fs::path empty = root / "empty.ini";
        std::ofstream(empty).flush();
        UserConfig cfg;
        cfg.load(empty.string());
        cfg.save(empty.string());
        CHECK(slurp(empty).find("ai_idle_unload_min=10") != std::string::npos, "settings lost: an empty file is written");
    }

    // ---- a directory where the file should be ----
    {
        const fs::path dir = root / "d" / "config.ini";
        fs::create_directories(dir);
        UserConfig cfg;
        cfg.load(dir.string());
        cfg.mouse_gestures = true;
        cfg.save(dir.string());
        CHECK(fs::is_directory(dir) && fs::is_empty(dir), "settings lost: a directory as config.ini is left alone");
    }

    // ---- save all browsing data: the data folder to copy from is gone ----
#if !defined(_WIN32)
    {
        const fs::path saved = root / "privacy";
        horeyeus::PrivacyManager pm;
        pm.init_directories(saved.string());
        fs::create_directories(saved / "webkit_data");
        std::ofstream(saved / "webkit_data" / "cookies.sqlite") << "old";
        std::string status;
        std::ofstream(fs::path(pm.data_dir()) / "cookies.sqlite") << "new";
        pm.save_all_browsing_data({"https://example.com/"}, [&status](const std::string& s) { status = s; });
        CHECK(slurp(saved / "webkit_data" / "cookies.sqlite") == "new" && !fs::exists(saved / "webkit_data.new") &&
                  !fs::exists(saved / "webkit_data.old"),
              "settings lost: a copy that works replaces the old one and leaves nothing beside it");
        fs::remove_all(pm.data_dir(), ec);
        status.clear();
        pm.save_all_browsing_data({"https://example.com/"}, [&status](const std::string& s) { status = s; });
        CHECK(slurp(saved / "webkit_data" / "cookies.sqlite") == "new", "settings lost: a failed copy keeps the old one");
        CHECK(status.find("could not be saved") != std::string::npos, "settings lost: and says that it could not be saved");
    }

    // ---- a save cut short: the old copy comes back, and a deletion leaves none behind ----
    {
        const fs::path saved = root / "cut";
        fs::create_directories(saved / "webkit_data.old");
        std::ofstream(saved / "webkit_data.old" / "cookies.sqlite") << "old";
        horeyeus::PrivacyManager pm;
        pm.init_directories(saved.string());
        CHECK(slurp(saved / "webkit_data" / "cookies.sqlite") == "old" && !fs::exists(saved / "webkit_data.old"),
              "settings lost: a copy left under its old name is put back");
        for (const char* name : {"webkit_data.new", "webkit_data.old"}) {
            fs::create_directories(saved / name);
            std::ofstream(saved / name / "cookies.sqlite") << "left";
        }
        pm.remove_all_cookies({}, [](const std::string&) {});
        CHECK(!fs::exists(saved / "webkit_data" / "cookies.sqlite") && !fs::exists(saved / "webkit_data.new" / "cookies.sqlite") &&
                  !fs::exists(saved / "webkit_data.old" / "cookies.sqlite"),
              "settings lost: removed cookies stay in no copy");
    }
#endif
    return 0;
}
