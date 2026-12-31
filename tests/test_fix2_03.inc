// Tests of fix fix2_03. Included by tests/test_suite.cpp after the CHECK macro.
// Website apps belong to the profile they were made in.
#include "../src/profiles.hpp"
#include "../src/site_apps.hpp"
#if defined(__linux__)
#include "../src/app_window.hpp"
#endif

static std::string fix2_03_read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static int run_fix2_03_tests() {
    namespace sa = horeyeus::site_apps;
    namespace pf = horeyeus::profiles;
    auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };
    const std::string url = "https://mail.example.com/";

    // ---- ids ----
    const std::string in_main = sa::id_for(url, "main"), in_work = sa::id_for(url, "pwork"), in_work2 = sa::id_for(url, "pwork2");
    CHECK(in_main == sa::id_for_url(url) && in_main == "mail-example-com-" + horeyeus::favicon_cache::hash_name(url) &&
              in_work != in_main && in_work != in_work2 && sa::valid_id(in_work) && in_work.rfind("mail-example-com-", 0) == 0,
          "fix2-03: Main keeps its id, every other profile has its own");

    // ---- the entry ----
    const std::string entry = sa::desktop_entry(in_work, "Mail", url, "perow", "pwork");
    CHECK(has(entry, "\nExec=perow-launcher --profile=pwork \"--app=https://mail.example.com/\"\n") &&
              has(entry, "\nX-Perow-App-Profile=pwork\n"),
          "fix2-03: the entry of a profile starts that profile");
    const std::string plain = sa::desktop_entry(in_main, "Mail", url, "perow");
    CHECK(has(plain, "\nExec=perow-launcher \"--app=https://mail.example.com/\"\n") && !has(plain, "--profile") &&
              !has(plain, "X-Perow-App-Profile") && sa::desktop_entry(in_work, "Mail", url, "perow", "../x").empty() &&
              sa::desktop_entry(in_work, "Mail", url, "perow", "a b").empty(),
          "fix2-03: Main's entry is as before, and only a profile id ever reaches Exec");
    sa::App parsed, spoken;
    CHECK(sa::parse_entry(entry, parsed) && parsed.profile == "pwork" && sa::parse_entry(plain, spoken) && spoken.profile == "main" &&
              sa::parse_entry(sa::desktop_entry("x", "Mail", "https://a.example/?q=--profile=other", "perow", "pwork"), parsed) &&
              parsed.profile == "pwork",
          "fix2-03: the profile of an entry is read back");
    const auto planted = [](const std::string& option, const std::string& line) {
        return "[Desktop Entry]\nName=x\nExec=perow-launcher " + option +
               "\"--app=https://a.example/\"\nX-Perow-App=1\nX-Perow-App-URL=https://a.example/\n" + line;
    };
    for (const std::string& bad : {planted("--profile=../x ", "X-Perow-App-Profile=../x\n"), planted("--profile=pwork ", ""),
                                   planted("", "X-Perow-App-Profile=pwork\n"),
                                   planted("--profile=pwork2 ", "X-Perow-App-Profile=pwork\n")}) {
        sa::App none;
        CHECK(!sa::parse_entry(bad, none), "fix2-03: a profile that is no id or that Exec does not start is not ours: " + bad);
    }

    // ---- files: two profiles, one address ----
    const fs::path base = test_tmp_path("fix2-03");
    const fs::path apps = base / "share" / "applications", data = base / "data";
    const fs::path work = data / "profiles" / "pwork", work2 = data / "profiles" / "pwork2";
    std::error_code ec;
    fs::create_directories(work, ec);
    fs::create_directories(work2, ec);
    const std::string png = std::string("\x89PNG\r\n\x1a\n", 8) + "picture";
    const auto entry_of = [&](const std::string& id) { return apps / sa::file_name(id); };
    const auto icon_of = [&](const fs::path& of, const std::string& id) { return of / "app-icons" / (id + ".png"); };
    const auto only = [&](const std::string& profile, const std::string& id) {
        const std::vector<sa::App> l = sa::list_in(apps, profile);
        return l.size() == 1 && l[0].id == id && l[0].profile == profile;
    };
    std::string m, w, w2;
    CHECK(sa::create_in(apps, data, "Mail", url, png, m, "main").empty() &&
              sa::create_in(apps, work, "Mail", url, png, w, "pwork").empty() &&
              sa::create_in(apps, work2, "Mail", url, png, w2, "pwork2").empty() && m != w && w != w2 &&
              fs::is_regular_file(entry_of(m)) && fs::is_regular_file(entry_of(w)) && fs::is_regular_file(entry_of(w2)),
          "fix2-03: the same address in two profiles is two files");
    CHECK(only("main", m) && only("pwork", w) && only("pwork2", w2), "fix2-03: each profile lists its own apps");
    CHECK(sa::remove_in(apps, data, w, "main") == sa::kNotRemoved && fs::is_regular_file(entry_of(w)) &&
              fs::exists(icon_of(work, w)),
          "fix2-03: one profile does not remove the entry of another");

    const std::string other = "https://other.example/", taken = sa::id_for(other, "pwork");
    const std::string theirs = sa::desktop_entry(taken, "Theirs", other, "perow");  // of Main, under Work's file name
    std::ofstream(entry_of(taken), std::ios::binary) << theirs;
    std::string none;
    CHECK(sa::create_in(apps, work, "Other", other, "", none, "pwork").empty() && none == taken + "-2" &&
              fix2_03_read(entry_of(taken)) == theirs,
          "fix2-03: an entry of another profile is not overwritten, the new one gets another name");
    fs::remove(entry_of(taken), ec);
    fs::remove(entry_of(none), ec);

    CHECK(sa::remove_in(apps, work, w, "pwork").empty() && !fs::exists(entry_of(w)) && sa::list_in(apps, "pwork").empty() &&
              only("main", m) && only("pwork2", w2) && fs::exists(icon_of(data, m)),
          "fix2-03: removing in one profile leaves the others");

    // ---- every entry of a deleted profile ----
    std::string second;
    CHECK(sa::create_in(apps, work, "Mail", url, png, w, "pwork").empty() &&
              sa::create_in(apps, work, "Two", "https://two.example/", png, second, "pwork").empty() &&
              sa::remove_profile(apps, data, "main") && only("main", m) && sa::list_in(apps, "pwork").size() == 2,
          "fix2-03: nothing is ever taken from Main");
    CHECK(sa::remove_profile(apps, work, "pwork") && !fs::exists(entry_of(w)) && !fs::exists(entry_of(second)) &&
              !fs::exists(icon_of(work, w)) && !fs::exists(icon_of(work, second)) && only("main", m) && only("pwork2", w2) &&
              fs::exists(icon_of(data, m)) && fs::exists(icon_of(work2, w2)),
          "fix2-03: all entries and icons of one profile go, none of one whose id begins the same");
    CHECK(sa::remove_profile(base / "no-menu", work, "pwork") && only("main", m), "fix2-03: no program menu, nothing left over");
#if !defined(_WIN32)
    if (::geteuid() != 0) {
        fs::permissions(apps, fs::perms::owner_read | fs::perms::owner_exec, ec);
        const bool stayed = !sa::remove_profile(apps, work2, "pwork2");
        fs::permissions(apps, fs::perms::owner_all, ec);
        CHECK(stayed && only("pwork2", w2), "fix2-03: an entry that stays is reported");
    }
#endif

#if defined(__linux__)
    // ---- deleting the profile ----
    const std::string root = data.string();
    const auto keyring_before = pf::keyring_erase();
    pf::keyring_erase() = nullptr;
    std::vector<std::string> asked;
    pf::apps_erase() = [&](const std::string& id, const fs::path& dir) {
        asked.push_back(id);
        return sa::remove_profile(apps, dir, id);
    };
    CHECK(sa::create_in(apps, work, "Mail", url, png, w, "pwork").empty() && pf::remove(root, "pwork").empty() &&
              asked == std::vector<std::string>{"pwork"} && !fs::exists(entry_of(w)) && !fs::exists(work) && only("main", m) &&
              only("pwork2", w2),
          "fix2-03: deleting a profile takes its entries out of the program menu");

    std::string old;
    const fs::path left = data / "profiles" / ".deleted-pold";
    fs::create_directories(left, ec);
    fs::create_directories(data / "profiles" / ".deleted-main", ec);
    fs::create_directories(data / "profiles" / "pnew", ec);
    asked.clear();
    CHECK(sa::create_in(apps, left, "Old", url, "", old, "pold").empty() && pf::remove(root, "pnew").empty() &&
              sa::list_in(apps, "pold").empty() && std::count(asked.begin(), asked.end(), "pold") == 1 &&
              std::count(asked.begin(), asked.end(), "main") == 0 && only("main", m),
          "fix2-03: an interrupted deletion is finished later, never for Main");

    pf::apps_erase() = [](const std::string&, const fs::path&) { return false; };
    CHECK(pf::remove(root, "pwork2") == "The profile was deleted, but its apps are still in the program menu." &&
              !fs::exists(work2),
          "fix2-03: entries that stay are told");
    pf::apps_erase() = nullptr;
    pf::keyring_erase() = keyring_before;

    // ---- the window of an app, in a profile ----
    const char* before = std::getenv("XDG_DATA_HOME");
    const std::string xdg_before = before ? before : "";
    setenv("XDG_DATA_HOME", (base / "xdg").string().c_str(), 1);
    fs::create_directories(work, ec);
    const std::string activated = pf::activate(root, "pwork");
    std::string own;
    const std::string made = sa::create("Work Mail", url, "", own);
    const std::vector<sa::App> listed = sa::list();
    const std::string program = horeyeus::app_window::program_name(url), named = horeyeus::app_window::app_name(url);
    const std::vector<std::string> command = horeyeus::app_window::spawn_args("/x/perow");
    pf::deactivate();
    const std::vector<sa::App> listed_in_main = sa::list();
    const std::vector<std::string> main_command = horeyeus::app_window::spawn_args("/x/perow");
    if (before) setenv("XDG_DATA_HOME", xdg_before.c_str(), 1);
    else unsetenv("XDG_DATA_HOME");
    CHECK(activated.empty() && made.empty() && own == in_work && listed.size() == 1 && listed[0].profile == "pwork" &&
              program == "perow-app-" + in_work && named == "Work Mail" && listed_in_main.empty(),
          "fix2-03: in a profile the window, its name and the list are that profile's");
    CHECK((command == std::vector<std::string>{"/x/perow", "--profile=pwork", "--app"}) &&
              (main_command == std::vector<std::string>{"/x/perow", "--app"}),
          "fix2-03: \"Open\" starts the window in the same profile");

    const std::string start = fix2_03_read(fs::path(__FILE__).parent_path().parent_path() / "src" / "main.cpp");
    CHECK(has(start, "profiles::apps_erase() =") && has(start, "site_apps::remove_profile("),
          "fix2-03: the program gives the program menu to the profiles");
#endif
    fs::remove_all(base, ec);
    return 0;
}
