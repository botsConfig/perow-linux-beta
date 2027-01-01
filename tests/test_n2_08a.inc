// Tests of item n2_08a. Included by tests/test_suite.cpp after the CHECK macro.

// Reads the Exec line of an entry the way a desktop does: first the escapes of a string value, then the double quotes,
// then "%%". Fails (returns false) on a field code or a reserved character that was not escaped inside the quotes.
static bool n2_08a_exec_args(const std::string& entry, std::vector<std::string>& args) {
    const size_t at = entry.find("\nExec=");
    if (at == std::string::npos || entry.find("\nExec=", at + 1) != std::string::npos) return false;
    const std::string line = horeyeus::site_apps::unescape_value(entry.substr(at + 6, entry.find('\n', at + 6) - at - 6));
    args.clear();
    std::string one;
    bool quoted = false, any = false;
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (c == '%') {
            if (i + 1 >= line.size() || line[i + 1] != '%') return false;
            one.push_back('%');
            ++i;
            any = true;
        } else if (quoted && c == '\\') {
            if (i + 1 >= line.size() || std::string("\"`$\\").find(line[i + 1]) == std::string::npos) return false;
            one.push_back(line[++i]);
        } else if (c == '"') {
            quoted = !quoted;
            any = true;
        } else if (quoted && (c == '`' || c == '$')) {
            return false;
        } else if (!quoted && c == ' ') {
            if (any) args.push_back(one);
            one.clear();
            any = false;
        } else {
            one.push_back(c);
            any = true;
        }
    }
    if (any) args.push_back(one);
    return !quoted;
}

static std::string n2_08a_read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static int run_n2_08a_tests() {
    namespace sa = horeyeus::site_apps;
    namespace page = horeyeus::site_apps_page;
    auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };

    // ---- address rules ----
    for (const char* ok : {"http://example.com", "https://example.com/a?b=c#d", "HTTPS://Example.com/", "http://127.0.0.1:8765/app.html",
                           "http://[::1]:80/", "https://example.com/a%20b", "https://example.com/\"q\";$(x)`y`"})
        CHECK(sa::valid_url(ok), std::string("n2-08a: a web address: ") + ok);
    for (const char* bad : {"", "example.com", "javascript:alert(1)", "file:///etc/passwd", "ftp://a.example/", "perow://apps/",
                            "data:text/html,x", "https://", "https:///x", " https://example.com/", "https://exa mple.com/",
                            "https://a.example:x/", "https://a.example:70000/", "https://a.example/\nExec=evil",
                            "https://a.example/\tx", "https://a.example/\r", "https://a.example/\x7f", "https://a.example/\xc2\x85",
                            "https://a.example/\xff"})
        CHECK(!sa::valid_url(bad), std::string("n2-08a: not a web address: ") + bad);
    CHECK(!sa::valid_url(std::string("https://a.example/\0x", 20)) && !sa::valid_url("https://a.example/" + std::string(3000, 'a')),
          "n2-08a: NUL and a very long address are refused");
    CHECK(sa::canonical_url("HTTPS://User:secret@Mail.Example.COM") == "https://mail.example.com/" &&
              sa::canonical_url("https://a.example?x=1") == "https://a.example/?x=1" &&
              sa::canonical_url("https://mail.example.org@evil.example/In") == "https://evil.example/In" &&
              sa::canonical_url("javascript:alert(1)").empty(),
          "n2-08a: one spelling per address, no user name or password");

    // ---- ids ----
    const std::string id = sa::id_for_url("https://mail.example.com/");
    CHECK(id.rfind("mail-example-com-", 0) == 0 && id.size() == 17 + 16 && sa::valid_id(id), "n2-08a: the id names the host");
    CHECK(sa::id_for_url("HTTPS://MAIL.example.com") == id && sa::id_for_url("https://mail.example.com/two") != id &&
              sa::id_for_url("http://mail.example.com/") != id && sa::id_for_url("file:///x").empty(),
          "n2-08a: the id follows the address alone");
    for (const char* bad : {"", "..", "../x", "a/b", "a\\b", "a.b", "-a", "A", "a b"})
        CHECK(!sa::valid_id(bad), std::string("n2-08a: not an id: ") + bad);

    // ---- names ----
    CHECK(sa::clean_name("  A=B\nExec=evil\r\n\t x  ") == "A=B Exec=evil x", "n2-08a: line breaks in a name become one space");
    CHECK(sa::clean_name(std::string(60, 'a')).size() == 40 && sa::clean_name(std::string(39, 'a') + " b") == std::string(39, 'a'),
          "n2-08a: a name has at most 40 characters and no space at the end");
    std::string umlauts;
    for (int i = 0; i < 50; ++i) umlauts += "\xc3\xa4";
    CHECK(sa::clean_name(umlauts) == umlauts.substr(0, 80) && sa::clean_name("a\xffz\xc3") == "az" && sa::clean_name(" \n ").empty(),
          "n2-08a: a name is cut between characters and loses broken bytes");

    // ---- the entry ----
    CHECK(sa::exec_argument("--app=https://a.example/a%20b?\"$`\\") ==
              "\"--app=https://a.example/a%%20b?\\\\\"\\\\$\\\\`\\\\\\\\\"",
          "n2-08a: Exec escaping of % \" $ ` and backslash");
    const std::string nasty = "https://a.example/a%20b?q=\"x\"&r=$(x)&s=`id`;t=\\d %f %% 'o' *|<>";
    const std::string entry = sa::desktop_entry(sa::id_for_url(nasty), sa::clean_name("Mail = \\n [x];\nIcon=evil %f"), nasty, "perow");
    std::vector<std::string> args;
    CHECK(n2_08a_exec_args(entry, args) && args.size() == 2 && args[0] == "perow-launcher" && args[1] == "--app=" + nasty,
          "n2-08a: the desktop reads back exactly the address");
    CHECK(has(entry, "\nName=Mail = \\\\n [x]; Icon=evil %f\n") && !has(entry, "\nIcon=evil") && has(entry, "\nIcon=perow\n"),
          "n2-08a: a name with = and a line break stays one value");
    CHECK(entry.rfind("[Desktop Entry]\n", 0) == 0 && has(entry, "\nType=Application\n") && has(entry, "\nX-Perow-App=1\n") &&
              has(entry, "\nStartupWMClass=perow-app-" + sa::id_for_url(nasty) + "\n"),
          "n2-08a: the entry says what it is and which window belongs to it");
    sa::App parsed;
    CHECK(sa::parse_entry(entry, parsed) && parsed.url == nasty && parsed.name == "Mail = \\n [x]; Icon=evil %f",
          "n2-08a: name and address are read back");
    CHECK(!sa::parse_entry("[Desktop Entry]\nName=x\nX-Perow-App-URL=https://a.example/\n", parsed) &&
              !sa::parse_entry("[Desktop Entry]\nName=x\nX-Perow-App-URL=https://a.example/\n[Desktop Action a]\nX-Perow-App=1\n", parsed) &&
              !sa::parse_entry("[Desktop Entry]\nName=x\nX-Perow-App=1\nX-Perow-App-URL=javascript:1\n", parsed),
          "n2-08a: an entry without the mark or a web address is not ours");

    // ---- where ----
#if defined(__linux__)  // the program menu folder of a Linux desktop
    CHECK(sa::applications_dir("/x/data", "/h") == fs::path("/x/data/applications") &&
              sa::applications_dir("relative", "/h") == fs::path("/h/.local/share/applications") &&
              sa::applications_dir(nullptr, "/h") == fs::path("/h/.local/share/applications") &&
              sa::applications_dir("", "").empty() && sa::applications_dir(nullptr, nullptr).empty(),
          "n2-08a: XDG_DATA_HOME, else ~/.local/share");
#endif

    // ---- files ----
    const fs::path base = test_tmp_path("n2-08a");
    const fs::path apps = base / "share" / "applications", data = base / "data";
    std::error_code ec;
    fs::remove_all(base, ec);
    std::string made, second, again;
    CHECK(sa::list_in(apps).empty() && sa::create_in(apps, data, "Mail", "  https://mail.example.com  ", "", made).empty() && made == id,
          "n2-08a: a missing folder is created");
    CHECK(fs::is_regular_file(apps / ("perow-app-" + made + ".desktop")), "n2-08a: one file per app");
    CHECK(sa::create_in(apps, data, "Mail", "https://other.example/", "", second).empty() && second != made && sa::list_in(apps).size() == 2,
          "n2-08a: the same name twice is two apps");
    CHECK(sa::create_in(apps, data, "Post", "https://mail.example.com/", "", again).empty() && again == made && sa::list_in(apps).size() == 2,
          "n2-08a: the same address replaces its entry");
    const std::vector<sa::App> both = sa::list_in(apps);
    CHECK(both.size() == 2 && both[0].name == "Mail" && both[1].name == "Post" && both[1].id == made &&
              both[1].url == "https://mail.example.com/",
          "n2-08a: the list is by name");
    std::string none = "x";
    CHECK(sa::create_in(apps, data, " \n", "https://n.example/", "", none) == "Enter a name." && none.empty() &&
              sa::create_in(apps, data, "N", "javascript:alert(1)", "", none) == "The address must start with https:// or http://." &&
              sa::create_in(apps, data, "N", "https://n.example/\nExec=x", "", none) == "The address must start with https:// or http://." &&
              sa::create_in({}, data, "N", "https://n.example/", "", none) == "The entry could not be written to the program menu." &&
              sa::list_in(apps).size() == 2,
          "n2-08a: nothing is written for a bad name, address or folder");

    // A file that PEROW did not write.
    const std::string taken = sa::id_for_url("https://taken.example/");
    const fs::path foreign = apps / ("perow-app-" + taken + ".desktop");
    const std::string theirs = "[Desktop Entry]\nType=Application\nName=Theirs\nExec=theirs\nX-Perow-App-URL=https://taken.example/\n";
    std::ofstream(foreign, std::ios::binary) << theirs;  // compared byte for byte below
    std::ofstream(apps / "theirs.desktop", std::ios::binary) << sa::desktop_entry("theirs", "Theirs", "https://t.example/", "perow");
    CHECK(sa::list_in(apps).size() == 2, "n2-08a: foreign files are not listed");
    CHECK(sa::create_in(apps, data, "Taken", "https://taken.example/", "", none) == "The entry could not be written to the program menu." &&
              n2_08a_read(foreign) == theirs,
          "n2-08a: a foreign file is not overwritten");
    CHECK(sa::remove_in(apps, data, taken) == "The entry could not be removed from the program menu." && n2_08a_read(foreign) == theirs,
          "n2-08a: a foreign file is not removed");
#if !defined(_WIN32)
    const fs::path target = base / "target.desktop";
    const std::string linked = sa::id_for_url("https://linked.example/");
    const std::string ours = sa::desktop_entry(linked, "Linked", "https://linked.example/", "perow");
    std::ofstream(target, std::ios::binary) << ours;
    fs::create_symlink(target, apps / ("perow-app-" + linked + ".desktop"), ec);
    CHECK(!ec && sa::list_in(apps).size() == 2 && !sa::remove_in(apps, data, linked).empty() &&
              !sa::create_in(apps, data, "Other", "https://linked.example/", "", none).empty() && n2_08a_read(target) == ours &&
              fs::is_symlink(apps / ("perow-app-" + linked + ".desktop")),
          "n2-08a: a link is left alone");
#endif
    std::ofstream(base / "share" / "outside.desktop", std::ios::binary) << sa::desktop_entry("outside", "O", "https://o.example/", "perow");
    fs::create_directories(apps / "perow-app-x", ec);
    CHECK(!sa::remove_in(apps, data, "x/../../outside").empty() && !sa::remove_in(apps, data, "../outside").empty() && !sa::remove_in(apps, data, "..").empty() &&
              !sa::remove_in(apps, data, "").empty() && fs::exists(base / "share" / "outside.desktop"),
          "n2-08a: an id with / or .. is refused");
    CHECK(sa::remove_in(apps, data, second).empty() && sa::list_in(apps).size() == 1 && sa::remove_in(apps, data, second).empty() &&
              !fs::exists(apps / ("perow-app-" + second + ".desktop")) && fs::exists(foreign),
          "n2-08a: remove takes that entry only");

    // ---- icons ----
    const std::string png = std::string("\x89PNG\r\n\x1a\n", 8) + "picture";
    std::string with_icon;
    CHECK(sa::create_in(apps, data, "Icon", "https://icon.example/", png, with_icon).empty() &&
              n2_08a_read(data / "app-icons" / (with_icon + ".png")) == png &&
              has(n2_08a_read(apps / ("perow-app-" + with_icon + ".desktop")), "\nIcon=" + sa::escape_value((data / "app-icons" / (with_icon + ".png")).string()) + "\n"),  // a Windows path has backslashes
          "n2-08a: the icon is copied next to the app's data");
    fs::create_directories(horeyeus::favicon_cache::dir_of(data), ec);
    std::ofstream(horeyeus::favicon_cache::path_for(data, "cached.example"), std::ios::binary) << png;
    std::string cached, plain;
    CHECK(sa::create_in(apps, data, "Cached", "https://www.cached.example/", "", cached).empty() &&
              n2_08a_read(data / "app-icons" / (cached + ".png")) == png,
          "n2-08a: without bytes the icon kept for a bookmark is used");
    CHECK(sa::create_in(apps, data, "Plain", "https://plain.example/", "<svg/>", plain).empty() &&
              has(n2_08a_read(apps / ("perow-app-" + plain + ".desktop")), "\nIcon=perow\n") && !fs::exists(data / "app-icons" / (plain + ".png")),
          "n2-08a: anything but a PNG gives the icon of PEROW");

    // ---- the icon copy goes with its app ----
    {
        const fs::path icons = data / "app-icons";
        const auto icon_of = [&](const std::string& app) { return icons / (app + ".png"); };
        CHECK(sa::remove_in(apps, data, with_icon).empty() && !fs::exists(icon_of(with_icon)) && fs::exists(icon_of(cached)),
              "n2-08a: removing an app deletes its icon copy and no other");
        CHECK(sa::remove_in(apps, data, plain).empty(), "n2-08a: a missing icon is not an error");
        fs::remove(apps / ("perow-app-" + cached + ".desktop"), ec);
        CHECK(sa::remove_in(apps, data, cached).empty() && !fs::exists(icon_of(cached)),
              "n2-08a: the icon goes even when the entry is already gone");
        std::ofstream(icon_of(taken), std::ios::binary) << png;
        CHECK(!sa::remove_in(apps, data, taken).empty() && fs::exists(icon_of(taken)), "n2-08a: a foreign entry keeps the icon");
        const fs::path elsewhere = base / "elsewhere.png";
        std::ofstream(elsewhere, std::ios::binary) << png;
        const std::string aimed = sa::id_for_url("https://aimed.example/");
        std::ofstream(apps / ("perow-app-" + aimed + ".desktop"), std::ios::binary)
            << sa::desktop_entry(aimed, "Aimed", "https://aimed.example/", elsewhere.string());
        CHECK(sa::remove_in(apps, data, aimed).empty() && fs::exists(elsewhere), "n2-08a: the path in the entry is never deleted");
        std::ofstream(data / "outside.png", std::ios::binary) << png;
        CHECK(!sa::remove_in(apps, data, "../outside").empty() && fs::exists(data / "outside.png"),
              "n2-08a: a refused id deletes no picture");
#if !defined(_WIN32)
        const std::string by_link = sa::id_for_url("https://by-link.example/");
        fs::create_symlink(elsewhere, icon_of(by_link), ec);
        CHECK(!ec && sa::remove_in(apps, data, by_link).empty() && fs::exists(elsewhere) && fs::is_symlink(icon_of(by_link)),
              "n2-08a: an icon that is a link is left alone");
        const fs::path other_data = base / "linked-data", real = base / "real-icons";
        fs::create_directories(other_data, ec);
        fs::create_directories(real, ec);
        std::ofstream(real / (by_link + ".png"), std::ios::binary) << png;
        fs::create_directory_symlink(real, other_data / "app-icons", ec);
        CHECK(!ec && sa::remove_in(apps, other_data, by_link).empty() && fs::exists(real / (by_link + ".png")),
              "n2-08a: nothing is deleted through a linked icon folder");
#endif
    }

    // ---- the calls of the browser, on a throwaway XDG_DATA_HOME ----
#if defined(__linux__)
    {
        const char* before = std::getenv("XDG_DATA_HOME");
        const std::string old = before ? before : "";
        const fs::path xdg = base / "xdg";
        setenv("XDG_DATA_HOME", xdg.string().c_str(), 1);
        std::string own;
        const bool created = sa::create("Own", "https://own.example/", "", own).empty();
        const bool listed = sa::list().size() == 1 && sa::list()[0].id == own && fs::exists(xdg / "applications" / ("perow-app-" + own + ".desktop"));
        const bool served = has(horeyeus::build_load_error_page_html(horeyeus::UserConfig{}, "perow://apps/", "x"), "data-id=\"" + own + "\"");
        const bool removed = sa::remove(own).empty() && sa::list().empty();
        if (before) setenv("XDG_DATA_HOME", old.c_str(), 1);
        else unsetenv("XDG_DATA_HOME");
        CHECK(created && listed, "n2-08a: create and list use XDG_DATA_HOME");
        CHECK(served, "n2-08a: perow://apps/ shows the apps");
        CHECK(removed, "n2-08a: remove uses XDG_DATA_HOME");
    }

    // ---- the page ----
    horeyeus::UserConfig cfg;
    cfg.bridge_token = horeyeus::UserConfig::new_bridge_token();
    CHECK(page::is_request("perow://apps/") && page::is_request("perow://apps") && page::is_request("PEROW://APPS/?add=x") &&
              !page::is_request("perow://appsx/") && !page::is_request("https://apps/"),
          "n2-08a: which address is the page");
    const std::string blank = page::page_html(cfg, "perow://apps/", {});
    CHECK(has(blank, "<h1>Website apps</h1>") && has(blank, "No apps yet") && has(blank, "Make a website an app") &&
              has(blank, "Keep me signed in on this website") && !has(blank, "data-focus>") && !has(blank, "class=\"row\""),
          "n2-08a: the empty page");
    const std::string filled = page::page_html(cfg, "perow://apps/?add=https%3A%2F%2Fa.example%2Fx%3Fq%3D%22%3Cb%3E%26y%3D1&name=%3Cscript%3E+x%0Ay", {});
    CHECK(has(filled, "data-value=\"https://a.example/x?q=&quot;&lt;b&gt;&amp;y=1\"") && has(filled, "data-value=\"&lt;script&gt;+x y\" data-focus>") &&
              !has(filled, "<script>+x") && !has(filled, "<b>"),
          "n2-08a: the form is filled and nothing becomes HTML");
    CHECK(has(page::page_html(cfg, "perow://apps/?add=https%3A%2F%2FMail.Example.com%2F", {}), "data-value=\"mail.example.com\" data-focus") &&
              has(page::page_html(cfg, "perow://apps/?add=https%3A%2F%2Fa.example&name=" + std::string(60, 'n'), {}),
                  "data-value=\"" + std::string(40, 'n') + "\""),
          "n2-08a: the name is the host without a page title, and is cut");
    const std::string listed = page::page_html(cfg, "perow://apps/", {{"a-1", "<Mail> \"x\"", "https://a.example/?<&"}});
    CHECK(has(listed, "data-id=\"a-1\"") && has(listed, "<span class=\"row-title\" translate=\"no\">&lt;Mail&gt; &quot;x&quot;</span>") &&
              has(listed, "translate=\"no\">https://a.example/?&lt;&amp;</span>") && has(listed, "aria-label=\"Open &lt;Mail&gt;") &&
              !has(listed, "<Mail>") && !has(listed, "No apps yet"),
          "n2-08a: the rows are escaped");
    std::set<std::string> posted;
    for (const auto& name : horeyeus::page_messages::posted_by(listed)) {
        posted.insert(name);
        CHECK(horeyeus::page_messages::find(name) != nullptr, "n2-08a: the page posts only listed names: " + name);
    }
    CHECK(posted.count("app-create:") && posted.count("app-open:") && posted.count("app-remove:") && has(listed, "var livepost=post;"),
          "n2-08a: create, open and remove keep the real bridge");
    bool in_list = false;
    for (const auto& p : horeyeus::internal_pages()) in_list = in_list || std::string(p.host) == "apps";
    CHECK(in_list, "n2-08a: the page is in internal_pages");
#endif
    fs::remove_all(base, ec);
    return 0;
}
