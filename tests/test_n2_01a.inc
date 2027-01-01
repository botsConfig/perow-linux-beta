// Tests of item n2_01a. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/ai_secrets.hpp"
#include "../src/profiles.hpp"

static void n2_01a_put(const fs::path& file, const std::string& text) {
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}

static std::string n2_01a_slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

// Keeps the ids it was asked to store, in memory: no test touches the keyring of the person who runs it.
struct N2_01aKeyring : horeyeus::passkeys::OsSecretStore {
    std::vector<std::string> ids;
    std::set<std::string> entries;
    bool locked = false;
    std::string provider() const override { return "test"; }
    bool available() override { return true; }
    bool store(const std::string& id, const horeyeus::passkeys::Bytes&) override {
        if (locked) return false;
        ids.push_back(id);
        entries.insert(id);
        return true;
    }
    bool load(const std::string&, horeyeus::passkeys::Bytes&) override { return false; }
    bool erase(const std::string& id) override { return !locked && entries.erase(id) == 1; }
};

static std::string n2_01a_source(const char* file) {
    return n2_01a_slurp(fs::path(__FILE__).parent_path().parent_path() / "src" / file);
}

// The passkeys.json of a folder whose PIN uses the keyring entry `secret`.
static void n2_01a_passkeys(const fs::path& dir, const std::string& secret) {
    n2_01a_put(dir / "passkeys.json", "{\"version\":1,\"osSecret\":{\"provider\":\"secret-service\",\"id\":\"" + secret + "\"},\"credentials\":[]}");
}

#if defined(__linux__)  // only the Linux port has profiles to open (profiles.hpp: exists)
static int n2_01a_keyring_tests() {
    namespace pf = horeyeus::profiles;
    using Ids = std::set<std::string>;
    horeyeus::passkeys::OpenSslCryptoBackend crypto;
    N2_01aKeyring keyring;
    pf::keyring_erase() = [&keyring](const std::string& id) { return keyring.erase(id); };

    const fs::path base = test_tmp_path("n2_01a_keyring");
    const std::string root = base.string();
    fs::create_directories(base);
    std::string a, b, c, d, other;
    CHECK(pf::create(root, "A", a).empty() && pf::create(root, "B", b).empty(), "n2-01a: two profiles for the keyring");
    const auto ai = [&](const fs::path& dir) { return horeyeus::ai::SecretStore(crypto, &keyring, dir); };

    CHECK(ai(base).set("byok_key", "main"), "n2-01a: Main stores its key");
    n2_01a_passkeys(base, "mainpasskey");
    keyring.entries.insert("mainpasskey");
    CHECK(!fs::exists(base / "in-keyring-byok_key"), "n2-01a: Main notes nothing");
    for (const std::string& id : {a, b}) {
        CHECK(pf::activate(root, id).empty(), "n2-01a: in the profile");
        auto store = ai(base / "profiles" / id);
        CHECK(store.set("byok_key", "k") && store.set("gateway_token", "t"), "n2-01a: the profile stores its secrets");
        CHECK(fs::exists(base / "profiles" / id / "in-keyring-byok_key"), "n2-01a: and notes it");
        n2_01a_passkeys(base / "profiles" / id, "passkey" + id);
        keyring.entries.insert("passkey" + id);
    }
    pf::deactivate();
    const Ids of_main = {"hyai-byok_key", "mainpasskey"};
    const Ids of_b = {"hyai-" + b + "-byok_key", "hyai-" + b + "-gateway_token", "passkey" + b};
    Ids others = of_main;
    others.insert(of_b.begin(), of_b.end());
    CHECK(keyring.entries.size() == 8, "n2-01a: one entry per profile and secret, none shared");

    CHECK(pf::remove(root, a).empty(), "n2-01a: remove with a keyring");
    CHECK(keyring.entries == others, "n2-01a: exactly the entries of the deleted profile are gone");

    keyring.locked = true;
    CHECK(pf::remove(root, b) == "The profile was deleted, but its key could not be removed from the system keyring.",
          "n2-01a: a locked keyring is told");
    CHECK(!fs::exists(base / "profiles" / b) && pf::list(root).size() == 1 && keyring.entries == others,
          "n2-01a: and the profile is deleted all the same");
    keyring.locked = false;

    // ---- no keyring at all ----
    CHECK(pf::create(root, "C", c).empty() && pf::create(root, "D", d).empty(), "n2-01a: two more");
    n2_01a_put(base / "profiles" / c / "in-keyring-byok_key", "");
    pf::keyring_erase() = nullptr;
    CHECK(pf::remove(root, c).find("could not be removed") != std::string::npos && !fs::exists(base / "profiles" / c),
          "n2-01a: a missing keyring is told when something was stored there");
    CHECK(pf::remove(root, d).empty(), "n2-01a: and not when nothing was");
    pf::keyring_erase() = [&keyring](const std::string& id) { return keyring.erase(id); };

    // ---- entries of others, named by a file in the profile ----
    for (const std::string& named : {std::string("mainpasskey"), std::string("hyai-byok_key")}) {
        CHECK(pf::create(root, "E", other).empty(), "n2-01a: a profile with a copied passkeys.json");
        n2_01a_passkeys(base / "profiles" / other, named);
        CHECK(pf::remove(root, other).empty() && keyring.entries == others, "n2-01a: the entry of Main stays: " + named);
    }
    fs::create_directories(base / "profiles" / ".deleted-main");
    CHECK(pf::create(root, "F", other).empty() && pf::remove(root, other).empty() && keyring.entries == others,
          "n2-01a: a left-over folder never takes Main's entries with it");

    // ---- a key the user removed again ----
    CHECK(pf::create(root, "G", other).empty() && pf::activate(root, other).empty(), "n2-01a: one more");
    {
        auto store = ai(base / "profiles" / other);
        CHECK(store.set("byok_key", "k") && store.remove("byok_key") && !fs::exists(base / "profiles" / other / "in-keyring-byok_key"),
              "n2-01a: a removed key is not noted any more");
    }
    pf::deactivate();
    CHECK(pf::remove(root, other).empty() && keyring.entries == others, "n2-01a: its empty entry goes too");
    pf::keyring_erase() = nullptr;
    return 0;
}
#endif

static int run_n2_01a_tests() {
    namespace pf = horeyeus::profiles;
    namespace hp = horeyeus::platform;
    pf::deactivate();
#if defined(__linux__)
    if (n2_01a_keyring_tests() != 0) return 1;
#endif

    // ---- the profile of a starting program, and of the windows it opens ----
#if !defined(_WIN32)
    ::setenv("PEROW_PROFILE_ID", "work", 1);
    CHECK(pf::take_env_profile() == "work" && std::getenv("PEROW_PROFILE_ID") == nullptr,
          "n2-01a: read once and gone, so no program inherits it");
    CHECK(pf::take_env_profile().empty(), "n2-01a: nothing without it");
#endif
    CHECK(pf::profile_option("main").empty() && pf::profile_option("p1") == "--profile=p1", "n2-01a: the option of a profile");
    CHECK((pf::window_args("/x/perow") == std::vector<std::string>{"/x/perow"}) &&
              pf::keyring_sign_ins_allowed(),
          "n2-01a: Main opens windows as before and may use remembered sign-ins");
#if defined(__linux__)
    {
        const fs::path dir = test_tmp_path("n2_01a_windows");
        fs::create_directories(dir / "profiles" / "p1");
        CHECK(pf::activate(dir.string(), "p1").empty(), "n2-01a: in a profile");
        CHECK((pf::window_args("/x/perow") == std::vector<std::string>{"/x/perow", "--profile=p1"}),
              "n2-01a: a new window names its profile");
        CHECK(!pf::keyring_sign_ins_allowed(), "n2-01a: the one keyring entry per server is Main's alone");
        pf::deactivate();
    }
#endif
    {
        const std::string start = n2_01a_source("main.cpp");
        CHECK(start.find("take_env_profile()") < start.find("hand_over_to_launcher(argc, argv, ") &&
                  start.find("setenv(\"PEROW_PROFILE_ID\"") == std::string::npos,
              "n2-01a: main takes the variable first and never sets it");
        CHECK(start.find("profiles::keyring_erase() =") != std::string::npos, "n2-01a: the program gives the keyring to the profiles");
        CHECK(n2_01a_source("gtk_system_helpers.hpp").find("profiles::window_args(exe)") != std::string::npos,
              "n2-01a: Ctrl+N and a pulled-out tab use these arguments");
        CHECK(n2_01a_source("privacy_manager.cpp").find("!profiles::keyring_sign_ins_allowed()") != std::string::npos,
              "n2-01a: another profile does not use the engine's stored sign-ins");
    }

#if defined(__linux__)
    // ---- the storage page ----
    {
        namespace sp = horeyeus::storage_page;
        const fs::path dir = test_tmp_path("n2_01a_storage");
        horeyeus::UserConfig cfg;
        fs::create_directories(dir);
        n2_01a_put(dir / "config.ini", "a=1\n");
        CHECK(sp::page_html(cfg, sp::measure(dir.string()), "").find("data-kind=\"profiles\"") == std::string::npos,
              "n2-01a: no row without other profiles");
        fs::create_directories(dir / "profiles" / "p1" / "saved_data");
        n2_01a_put(dir / "profiles" / "p1" / "saved_data" / "history.txt", "x\n");
        n2_01a_put(dir / "profiles" / "names.tsv", "p1\tWork\n");
        const sp::Measured m = sp::measure(dir.string());
        CHECK(m.of("profiles").files == 2 && m.of("other").files == 0, "n2-01a: other profiles are counted on their own");
        const std::string page = sp::page_html(cfg, m, "");
        CHECK(page.find("data-kind=\"profiles\"") != std::string::npos && page.find("href=\"perow://profiles/\">Open profiles</a>") != std::string::npos,
              "n2-01a: and have their own line");
    }
#endif

    // ---- rules ----
    CHECK(pf::valid_id("work") && pf::valid_id("main") && pf::valid_id("p0a-_9") && pf::valid_id(std::string(64, 'a')),
          "n2-01a: ordinary ids are taken");
    CHECK(!pf::valid_id("..") && !pf::valid_id("../x") && !pf::valid_id("a/b") && !pf::valid_id("") && !pf::valid_id(std::string(65, 'a')) &&
              !pf::valid_id("Work") && !pf::valid_id("a b") && !pf::valid_id(".deleted-x"),
          "n2-01a: .., /, empty, 65 characters and upper case are refused");
    CHECK(pf::name_error("Work").empty() && pf::name_error(std::string(40, 'a')).empty(), "n2-01a: a name up to 40 characters");
    std::string wide;
    for (int i = 0; i < 40; ++i) wide += "\xc5\xbd";
    CHECK(pf::name_error(wide).empty() && pf::name_error(wide + "a") == "This name is too long.", "n2-01a: 40 characters, not 40 bytes");
    CHECK(pf::name_error("") == "Enter a name." && pf::trimmed_name("  a b  ") == "a b" && pf::trimmed_name("   ").empty(),
          "n2-01a: an empty name");
    for (const char* bad : {"a\tb", "a\nb", "a\x7f", "a\xc2\x85", "a\xe2\x80\xae", "a\xff"})
        CHECK(pf::name_error(bad) == "A name cannot contain control characters.", "n2-01a: control characters are refused");

    // ---- create and list ----
    pf::deactivate();
    const fs::path base = test_tmp_path("n2_01a_profiles");
    const std::string root = base.string();
    fs::create_directories(base);
    n2_01a_put(base / "bookmarks.tsv", "keep me\n");
    auto rows = pf::list(root);
    CHECK(rows.size() == 1 && rows[0].id == "main" && rows[0].name == "Main" && rows[0].active && !fs::exists(base / "profiles"),
          "n2-01a: only Main at first, and looking creates nothing");

    std::string work, abc, other;
    CHECK(pf::create(root, " Work ", work).empty() && pf::valid_id(work) && work != "main", "n2-01a: create");
    CHECK(fs::is_directory(base / "profiles" / work) && fs::is_empty(base / "profiles" / work), "n2-01a: a new profile starts empty");
    CHECK(pf::create(root, "Work", other) == "There is already a profile with this name." && other.empty(), "n2-01a: no name twice");
    CHECK(pf::create(root, "wORK", other) == "There is already a profile with this name." &&
              pf::create(root, "main", other) == "There is already a profile with this name.",
          "n2-01a: not in other letter case either, and Main is taken");
    CHECK(pf::create(root, "", other) == "Enter a name." && pf::create(root, std::string(41, 'x'), other) == "This name is too long.",
          "n2-01a: create checks the name");
    CHECK(pf::create(root, "abc", abc).empty() && abc != work, "n2-01a: a second profile");
    rows = pf::list(root);
    CHECK(rows.size() == 3 && rows[0].id == "main" && rows[1].name == "abc" && rows[2].name == "Work" && rows[2].id == work &&
              !rows[1].active && !rows[2].in_use,
          "n2-01a: Main first, then by name");
    CHECK(n2_01a_slurp(base / "bookmarks.tsv") == "keep me\n", "n2-01a: the data of Main stays as it was");

    // ---- rename ----
    CHECK(pf::rename(root, "main", "Home") == "The main profile cannot be renamed.", "n2-01a: Main keeps its name");
    CHECK(pf::rename(root, abc, "work") == "There is already a profile with this name.", "n2-01a: no rename to a taken name");
    CHECK(pf::rename(root, "../x", "New") == "This profile no longer exists." &&
              pf::rename(root, "nothere", "New") == "This profile no longer exists.",
          "n2-01a: rename of an unknown id");
    CHECK(pf::rename(root, abc, "Zoo").empty() && pf::list(root)[2].name == "Zoo" && pf::rename(root, abc, "ZOO").empty(),
          "n2-01a: rename, also only the letter case");

    // ---- a damaged names file ----
    n2_01a_put(base / "profiles" / "names.tsv", "\x01garbage\n../x\tEvil\n");
    rows = pf::list(root);
    CHECK(rows.size() == 3 && rows[1].name == rows[1].id && rows[2].name == rows[2].id,
          "n2-01a: folders stay listed under their id");
    CHECK(pf::rename(root, work, "Work").empty() && pf::list(root).size() == 3, "n2-01a: a damaged file is written again");
    CHECK(n2_01a_slurp(base / "profiles" / "names.tsv.damaged") == "\x01garbage\n../x\tEvil\n" &&
              n2_01a_slurp(base / "profiles" / "names.tsv") == work + "\tWork\n",
          "n2-01a: and the old bytes are kept aside");

    // ---- activate, override, lock ----
#if defined(__linux__)
    const std::string plain_perow = hp::user_data_dir("perow"), plain_other = hp::user_data_dir("other");
    CHECK(!pf::activate(root, "nothere").empty() && !pf::activate(root, "../x").empty() && !pf::activate(root, "").empty() &&
              !fs::exists(base / "profiles" / "nothere") && hp::data_dir_override().empty() && pf::active_id() == "main",
          "n2-01a: an unknown id changes nothing and creates nothing");
    CHECK(pf::activate(root, work).empty() && pf::active_id() == work && pf::active_name() == "Work" && pf::base_root() == root,
          "n2-01a: activate");
    CHECK(hp::user_data_dir("perow") == (base / "profiles" / work).string() &&
              horeyeus::UserConfig::data_root_dir() == (base / "profiles" / work).string() && hp::user_data_dir("other") == plain_other,
          "n2-01a: the override changes only perow");
    rows = pf::list(root);
    CHECK(rows[2].id == work && rows[2].active && rows[2].in_use && !rows[0].active, "n2-01a: the active profile is in use");

    // ---- the keyring entry ----
    {
        horeyeus::passkeys::OpenSslCryptoBackend crypto;
        N2_01aKeyring keyring;
        horeyeus::ai::SecretStore store(crypto, &keyring, base / "secrets");
        CHECK(store.set("anthropic", "k"), "n2-01a: stored");
        pf::deactivate();
        CHECK(hp::user_data_dir("perow") == plain_perow && pf::active_id() == "main", "n2-01a: back to Main");
        CHECK(store.set("anthropic", "k") && keyring.ids.size() == 2 && keyring.ids[0] == "hyai-" + work + "-anthropic" &&
                  keyring.ids[1] == "hyai-anthropic",
              "n2-01a: a keyring entry per profile, Main keeps its own");
    }

#endif

    // ---- remove ----
    CHECK(pf::remove(root, "main") == "Your first profile. It cannot be deleted." && fs::exists(base / "bookmarks.tsv"),
          "n2-01a: Main cannot be deleted");
    CHECK(pf::remove(root, "..") == "This profile no longer exists." && pf::remove(root, "nothere") == "This profile no longer exists.",
          "n2-01a: remove of an unknown id");
#if defined(__linux__)
    CHECK(pf::activate(root, work).empty() &&
              pf::remove(root, work) == "Close this window to delete this profile from another one." && fs::is_directory(base / "profiles" / work),
          "n2-01a: the active profile cannot be deleted");
    pf::deactivate();
#endif
#if defined(__linux__)
    {
        const int fd = ::open((base / "profiles" / abc / "in-use.lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        CHECK(fd >= 0 && ::flock(fd, LOCK_SH | LOCK_NB) == 0, "n2-01a: another window holds it");
        CHECK(pf::list(root)[1].id == abc && pf::list(root)[1].in_use, "n2-01a: the list says it is in use");
        CHECK(pf::remove(root, abc) == "This profile is open in another window." && fs::is_directory(base / "profiles" / abc),
              "n2-01a: an open profile cannot be deleted");
        ::close(fd);
    }
#endif
    n2_01a_put(base / "profiles" / abc / "bookmarks.tsv", "x\n");
    CHECK(pf::remove(root, abc).empty() && !fs::exists(base / "profiles" / abc), "n2-01a: remove");
    CHECK(pf::list(root).size() == 2 && n2_01a_slurp(base / "profiles" / "names.tsv") == work + "\tWork\n",
          "n2-01a: and it leaves the list and the names");

    // ---- at most 20 ----
    for (int i = 2; i < 20; ++i) CHECK(pf::create(root, "n" + std::to_string(i), other).empty(), "n2-01a: up to 20 profiles");
    CHECK(pf::list(root).size() == 20 && pf::create(root, "one more", other) == "You have 20 profiles. Delete one to add another.",
          "n2-01a: not a 21st");

#if defined(__linux__)
    // ---- the page ----
    namespace page = horeyeus::profiles_page;
    CHECK(page::is_request("perow://profiles") && page::is_request("perow://profiles/") && page::is_request("PEROW://Profiles/?new=a") &&
              !page::is_request("perow://profilesx") && !page::is_request("https://profiles/") && !page::is_request(""),
          "n2-01a: which address is the page");
    horeyeus::UserConfig cfg;
    cfg.bridge_token = "tok";
    const auto has = [](const std::string& h, const std::string& n) { return h.find(n) != std::string::npos; };
    const std::vector<pf::Profile> shown = {{"main", "Main", false, false}, {"p1", "Here", true, true},
                                            {"p2", "<b>\"x\"", false, false}, {"p3", "Busy", false, true}};
    const std::string html = page::page_html(cfg, shown);
    CHECK(has(html, "<h1>Profiles</h1>") && has(html, ">This window</span>") && has(html, "Your first profile. It cannot be deleted.") &&
              has(html, "Close this window to delete this profile from another one.") &&
              has(html, "Open in another window. Close it to delete this profile.") && has(html, "They do not protect against other people"),
          "n2-01a: the page and its reasons");
    CHECK(has(html, "aria-label=\"Delete profile &lt;b&gt;&quot;x&quot;\"") && !has(html, "<b>\"x\""), "n2-01a: names are escaped");
    CHECK(!has(html, "Delete profile Main") && !has(html, "Delete profile Here") && !has(html, "Delete profile Busy") &&
              !has(html, "Rename profile Main") && !has(html, "Open profile Here") && has(html, "Open profile Main") &&
              has(html, "Rename profile Busy"),
          "n2-01a: which buttons a row has");
    CHECK(!has(html, "You have 20 profiles") && has(page::page_html(cfg, std::vector<pf::Profile>(20, shown[2])), "You have 20 profiles"),
          "n2-01a: the full list says so");
    size_t posted = 0;
    for (const auto& name : horeyeus::page_messages::posted_by(html)) {
        CHECK(horeyeus::page_messages::find(name) != nullptr, "n2-01a: listed page message " + name);
        ++posted;
    }
    CHECK(posted == 4, "n2-01a: create, open, rename and delete are posted");
    CHECK(has(horeyeus::build_load_error_page_html(cfg, "perow://profiles/", "not known"), "<h1>Profiles</h1>"),
          "n2-01a: the browser serves the page");
    bool listed = false;
    for (const auto& p : horeyeus::internal_pages()) listed = listed || std::string(p.host) == "profiles";
    CHECK(listed, "n2-01a: in the list of all pages");
#endif
    pf::deactivate();
    return 0;
}
