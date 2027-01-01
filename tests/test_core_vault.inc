// The password vault and the data import.
static int run_vault_tests() {
#if defined(__linux__)
    namespace hy = horeyeus;
    std::error_code ec;
    const fs::path dir = hy::platform::temp_root_dir() / ("horeyeus_vault_test_" + std::to_string(hy::platform::current_pid()));
    fs::remove_all(dir, ec);
    const fs::path file = dir / "vault.bin";
    const auto slurp = [&] {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const std::string master = "correct horse battery";
    const std::string tricky = "p\"a\nss\\}{ word<>&";
    hy::passkeys::OpenSslCryptoBackend crypto;
    {
        hy::Vault v(crypto, file);
        CHECK(!v.exists() && !v.unlocked(), "new vault does not exist");
        CHECK(!v.create("short").empty() && !v.exists(), "vault: short master rejected");
        CHECK(v.create(master).empty() && v.exists() && v.unlocked(), "vault create");
        CHECK(!v.create(master).empty(), "vault: second create rejected");
        CHECK((fs::status(file).permissions() & fs::perms::all) == (fs::perms::owner_read | fs::perms::owner_write),
              "vault file is 0600");
        const std::string first = slurp();
        CHECK(v.add("https://Example.com/login", "alice", tricky).empty(), "vault add");
        CHECK(slurp().substr(24, 12) != first.substr(24, 12), "vault: fresh IV per write");
        CHECK(slurp().find("alice") == std::string::npos, "vault: nothing in clear text");
        CHECK(!v.add("not a host", "x", "y").empty() && !v.add("example.com", "x", "").empty(), "vault: bad entry rejected");
    }
    {
        hy::Vault v(crypto, file);
        const std::string before = slurp();
        CHECK(!v.unlock("wrong password").empty() && !v.unlocked(), "vault: wrong master rejected");
        CHECK(slurp() == before, "vault: wrong master leaves the file unchanged");
        CHECK(!v.add("example.com", "x", "y").empty() && v.list().empty() && slurp() == before, "vault: locked is read-only");
        CHECK(v.unlock(master).empty(), "vault unlock");
        auto all = v.list();
        CHECK(all.size() == 1 && all[0].host == "example.com" && all[0].username == "alice" && all[0].password == tricky,
              "vault round trip keeps newline, quote and braces");
        // Adding after a fresh unlock must keep the existing entries.
        CHECK(v.add("other.org", "bob", "b-secret").empty() && v.list().size() == 2, "vault keeps old entries");
        CHECK(v.for_host("example.com").size() == 1, "for_host exact match");
        CHECK(v.for_host("sub.example.com").empty() && v.for_host("example.co").empty() &&
                  v.for_host("example.com.evil.org").empty() && v.for_host("").empty(),
              "for_host: exact host only");
        CHECK(v.update(all[0].id, "example.com", "alice2", "").empty() &&
                  v.for_host("example.com")[0].password == tricky && v.for_host("example.com")[0].username == "alice2",
              "vault update with empty password keeps it");
        CHECK(v.update(all[0].id, "example.com", "alice2", "changed").empty() &&
                  v.for_host("example.com")[0].password == "changed",
              "vault update password");
        CHECK(!v.remove("nope").empty() && v.remove(all[0].id).empty() && v.list().size() == 1, "vault remove");
        v.lock();
        CHECK(!v.unlocked() && v.list().empty(), "vault lock");
    }
    {
        const std::string good = slurp();
        for (const size_t at : {size_t(0), size_t(10), size_t(30), good.size() - 1}) {
            std::string bad = good;
            bad[at] = static_cast<char>(bad[at] ^ 1);
            std::ofstream(file, std::ios::binary | std::ios::trunc) << bad;
            hy::Vault v(crypto, file);
            CHECK(!v.unlock(master).empty() && !v.unlocked() && slurp() == bad, "vault: tampered file rejected");
        }
    }
    {
        // Built-in "Password Manager" extension: off refuses everything and leaves the file alone.
        hy::Vault v(crypto, file);
        fs::remove(file, ec);
        CHECK(v.enabled() && v.create(master).empty() && v.add("other.org", "bob", "b-secret").empty(),
              "password manager is on by default");
        const std::string before = slurp();
        v.set_enabled(false);
        CHECK(!v.unlocked() && v.list().empty() && v.for_host("other.org").empty(), "password manager off: locked");
        CHECK(!v.unlock(master).empty() && !v.unlocked() && !v.add("example.com", "x", "y").empty() &&
                  !v.update("x", "example.com", "x", "y").empty() && !v.remove("x").empty(),
              "password manager off: unlock and changes refused");
        hy::Vault fresh(crypto, dir / "none.bin");
        fresh.set_enabled(false);
        CHECK(!fresh.create(master).empty() && !fresh.exists(), "password manager off: no new vault");
        CHECK(slurp() == before, "password manager off: vault file untouched");
        v.set_enabled(true);
        CHECK(v.unlock(master).empty() && v.list().size() == 1, "password manager back on: entries still there");

        hy::UserConfig off;
        CHECK(off.password_manager_enabled, "password_manager_enabled defaults to on");
        off.password_manager_enabled = false;
        const fs::path ini = dir / "config.ini";
        std::ofstream(ini) << off.export_config_text();
        hy::UserConfig back;
        std::ifstream in(ini);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(text.find("password_manager_enabled=0") != std::string::npos, "password manager setting is saved");

        hy::ExtensionsManager none;
        const std::string on_page = hy::build_settings_page_html(hy::UserConfig(), none, "extensions", nullptr,
                                                                 hy::AccountSession(), true);
        const std::string off_page = hy::build_settings_page_html(off, none, "extensions", nullptr, hy::AccountSession(), true);
        const std::string pwm_switch = "<input type=\"checkbox\" role=\"switch\" data-exs=\"pwm\" autocomplete=\"off\"";
        CHECK(on_page.find("id=\"builtin-passwords\"") != std::string::npos && on_page.find(pwm_switch + " checked>") != std::string::npos,
              "extensions page lists the built-in password manager");
        CHECK(off_page.find(pwm_switch + ">") != std::string::npos &&
                  off_page.find("href=\"perow://passwords/\"") == std::string::npos,
              "extensions page shows the password manager switched off");
        CHECK(on_page.find("ext_delete:builtin") == std::string::npos && !none.remove("builtin-passwords"),
              "built-in password manager cannot be uninstalled");
        CHECK(hy::build_settings_page_html(off, none, "extensions").find("builtin-passwords") == std::string::npos,
              "platforms without a vault do not list it");
        const std::string page_off =
            hy::build_passwords_page_html(true, true, {{"id1", "example.com", "alice", "s"}}, off);
        CHECK(page_off.find("turned off") != std::string::npos && page_off.find("alice") == std::string::npos &&
                  page_off.find("onsubmit") == std::string::npos,
              "passwords page is inert when off");
    }
    fs::remove_all(dir, ec);

    const std::string js = hy::build_vault_fill_script("example.com", "a\"b", "</script>\n'");
    CHECK(js.find("location.host!==h") != std::string::npos && js.find("</script>") == std::string::npos &&
              js.find("\"a\\\"b\"") != std::string::npos,
          "vault fill script: host re-checked, values JSON encoded");
    CHECK(hy::Vault::normalize_host("HTTPS://WWW.Example.com:8443/a?b") == "www.example.com:8443" &&
              hy::Vault::normalize_host("https://example.com@evil.org/").empty(),
          "vault host normalisation");
    const hy::UserConfig cfg;
    const std::string page = hy::build_passwords_page_html(true, true, {{"id1", "example.com", "<img src=x>\"", "TOPSECRET"}}, cfg);
    CHECK(page.find("<img src=x>") == std::string::npos && page.find("&lt;img src=x&gt;&quot;") != std::string::npos &&
              page.find("TOPSECRET") == std::string::npos,
          "passwords page escapes values and never contains passwords");
#endif
    return 0;
}

static int run_data_import_tests() {
    namespace di = horeyeus::data_import;

    // Chromium passwords CSV (standard export header order).
    {
        const std::string csv =
            "name,url,username,password,note\n"
            "Example,https://example.com/,alice,\"p,a\"\"ss\",hello\n"
            "Multi,https://b.test/,bob,\"line1\nline2\",\n";
        auto logins = di::parse_passwords_csv(csv);
        CHECK(logins.size() == 2, "CSV: two records parsed");
        CHECK(logins[0].host == "https://example.com/" && logins[0].username == "alice" &&
                  logins[0].password == "p,a\"ss",
              "CSV: quoted comma and escaped quote decoded");
        CHECK(logins[1].password == "line1\nline2", "CSV: embedded newline inside quotes kept");
    }

    // Firefox CSV (login_uri / login_username / login_password header names).
    {
        const std::string csv =
            "\"url\",\"username\",\"password\"\n\"https://c.test\",\"carol\",\"pw\"\n";
        auto logins = di::parse_passwords_csv(csv);
        CHECK(logins.size() == 1 && logins[0].username == "carol" && logins[0].password == "pw",
              "CSV: fully quoted header and row");
    }

    // A CSV with no password column yields nothing.
    {
        auto logins = di::parse_passwords_csv("a,b\n1,2\n");
        CHECK(logins.empty(), "CSV: no password column -> empty");
    }

    // Chromium Bookmarks JSON tree is flattened, folders dropped, urls kept with titles.
    {
        const std::string json = R"({"roots":{"bookmark_bar":{"type":"folder","children":[
            {"type":"url","name":"A","url":"https://a.test/"},
            {"type":"folder","name":"sub","children":[{"type":"url","name":"B","url":"https://b.test/"}]}
        ]},"other":{"type":"folder","children":[{"type":"url","name":"C","url":"https://c.test/"}]}}})";
        horeyeus::passkeys::Json root;
        CHECK(horeyeus::passkeys::JsonParser(json, 50).parse(root), "bookmarks JSON parses");
        std::vector<di::ImportedBookmark> out;
        for (const auto& [k, v] : root.find("roots")->members) di::collect_chromium_bookmarks(v, out);
        CHECK(out.size() == 3, "bookmarks: three urls collected across nested folders");
        bool a = false, b = false, c = false;
        for (const auto& bm : out) {
            if (bm.url == "https://a.test/" && bm.title == "A") a = true;
            if (bm.url == "https://b.test/" && bm.title == "B") b = true;
            if (bm.url == "https://c.test/" && bm.title == "C") c = true;
        }
        CHECK(a && b && c, "bookmarks: titles and urls preserved");
    }

    // import_history de-duplicates, skips about:, persists, and reports the added count.
    {
        const fs::path dir = test_tmp_path("horeyeus_test_import_history");
        std::error_code ec;
        fs::remove_all(dir, ec);
        horeyeus::PrivacyManager pm;
        pm.init_directories(dir.string());
        const size_t added = pm.import_history({"https://x.test/", "about:blank", "https://x.test/", "https://y.test/"});
        CHECK(added == 2, "import_history: de-dupes and skips about:");
        CHECK(std::ifstream(dir / "history.txt").good(), "import_history: persisted history.txt");
        fs::remove_all(dir, ec);
    }

    // The import page offers CSV import only when a vault is available.
    {
        horeyeus::UserConfig cfg;
        const std::string with = horeyeus::build_import_page_html({}, cfg, true, true);
        const std::string without = horeyeus::build_import_page_html({}, cfg, false, false);
        CHECK(with.find("import_csv:") != std::string::npos, "import page: CSV import shown when vault available");
        CHECK(without.find("import_csv:") == std::string::npos, "import page: no CSV import without a vault");
    }
    return 0;
}
