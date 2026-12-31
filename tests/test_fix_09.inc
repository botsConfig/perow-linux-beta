// Tests of fix 09 of 2.9.0 (findings of the review). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/gtk_highlights.hpp"
#include "../src/gtk_save_login.hpp"
#include "../src/notice_rule.hpp"
#include "test_crypto.hpp"

static std::string f09_read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
static void f09_write(const fs::path& file, const std::string& text) { std::ofstream(file, std::ios::binary | std::ios::trunc) << text; }
static horeyeus::highlights::Mark f09_mark(const std::string& id, const std::string& url) {
    horeyeus::highlights::Mark m;
    m.id = id;
    m.url = url;
    m.text = "some words";
    m.color = "yellow";
    m.at = 1;
    return m;
}

// 1. An emptied site_prefs.ini is a missing file, not "every site setting was removed".
static int f09_emptied_site_prefs() {
    using horeyeus::Perm;
    using horeyeus::SitePrefs;
    const fs::path root = test_tmp_path("fix09-prefs");
    fs::create_directories(root);
    const fs::path file = root / "site_prefs.ini";

    SitePrefs a;
    a.set_permission("a.test", "camera", Perm::Block);
    a.set_zoom("a.test", 1.5);
    a.set_blocking_off("b.test", true);
    a.save_file(file);
    f09_write(file, "");
    a.refresh(file);
    CHECK(a.permission("a.test", "camera") == Perm::Block && a.zoom("a.test") == 1.5 && a.blocking_off("b.test"),
          "fix09-1: an emptied file removes nothing from a window");
    SitePrefs next;
    a.save_file(file);
    next.load_file(file);
    CHECK(next.permission("a.test", "camera") == Perm::Block && next.blocking_off("b.test"),
          "fix09-1: the window writes its copy back");

    // a window that saves before it looked
    f09_write(file, "");
    a.set_zoom("c.test", 1.25);
    a.save_file(file);
    next.load_file(file);
    CHECK(next.zoom("c.test") == 1.25 && next.zoom("a.test") == 1.5, "fix09-1: a save over an emptied file keeps everything");

    // and a removal made elsewhere after the file was emptied stays a removal
    SitePrefs one, two;
    one.load_file(file);
    two.load_file(file);
    f09_write(file, "");
    one.refresh(file);
    const bool kept = one.permission("a.test", "camera") == Perm::Block;
    two.save_file(file);
    two.set_permission("a.test", "camera", Perm::Ask);
    two.save_file(file);
    one.refresh(file);
    CHECK(kept && one.permission("a.test", "camera") == Perm::Ask && one.zoom("a.test") == 1.5,
          "fix09-1: a choice removed by another window later is removed here too");

    CHECK(!SitePrefs().serialize().empty() && SitePrefs().serialize()[0] == '#', "fix09-1: the file always holds a first line");
    SitePrefs last, other;
    last.load_file(file);
    other.load_file(file);
    for (const std::string& host : last.hosts()) last.clear(host);
    last.save_file(file);
    other.refresh(file);
    CHECK(!f09_read(file).empty() && other.hosts().empty(), "fix09-1: removing the last one is still taken over");

    f09_write(file, "[old.test]\nzoom=1.5\n");
    SitePrefs old;
    old.load_file(file);
    old.save_file(file);
    CHECK(old.zoom("old.test") == 1.5 && f09_read(file).rfind("# ", 0) == 0, "fix09-1: an old file loads and gets the line");
    return 0;
}

// 1. The same for the other settings files.
static int f09_emptied_others() {
    const fs::path root = test_tmp_path("fix09-others");
    fs::create_directories(root);
    const std::string dir = root.string();

    horeyeus::site_modes::Rules rules, rules_read;
    rules.set("a.test", "iso");
    rules.save(dir);
    f09_write(horeyeus::site_modes::Rules::path(dir), "");
    rules.set("b.test", "tor");
    rules.save(dir);
    rules_read.load(dir);
    CHECK(rules_read.mode_for("a.test") == "iso" && rules_read.mode_for("b.test") == "tor", "fix09-1: site modes survive an emptied file");

    horeyeus::keybinds::Keymap keys, keys_read;
    const std::string first = horeyeus::keybinds::actions()[0].id, second = horeyeus::keybinds::actions()[1].id;
    keys.add(first, "ctrl+alt+8");
    keys.save(dir);
    f09_write(horeyeus::keybinds::Keymap::path(dir), "");
    keys.add(second, "ctrl+alt+9");
    keys.save(dir);
    keys_read.load(dir);
    CHECK(keys_read.overrides.count(first) && keys_read.overrides.count(second), "fix09-1: the keymap survives an emptied file");
    return 0;
}

// 2. The list of highlights is read once and kept until the file changes.
static int f09_marks_cache() {
    namespace gh = horeyeus::gtk_highlights;
    namespace hl = horeyeus::highlights;
    const std::string dir = test_tmp_path("fix09-marks").string();
    const std::string url = "https://a.test/page";
    hl::add(dir, f09_mark("one", url));
    hl::add(dir, f09_mark("two", "https://b.test/"));

    size_t loads = hl::detail::file_loads;
    const bool right = gh::marks_of(dir, url).size() == 1 && gh::marks_of(dir, url).size() == 1 &&
                       gh::marks_of(dir, "https://b.test/").size() == 1;
    CHECK(right && hl::detail::file_loads - loads == 1, "fix09-2: an unchanged file is read once");

    hl::change(dir, "one", "note", "a note");
    loads = hl::detail::file_loads;
    const auto again = gh::marks_of(dir, url);
    const auto more = gh::marks_of(dir, url);
    CHECK(again.size() == 1 && again[0].note == "a note" && more.size() == 1 && hl::detail::file_loads - loads == 1,
          "fix09-2: a changed file is read again, once");
    return 0;
}

// 3. What was not found on a page is stored in one write.
static int f09_missing_once() {
    namespace hl = horeyeus::highlights;
    const std::string dir = test_tmp_path("fix09-missing").string();
    const std::string url = "https://a.test/page";
    for (const char* id : {"a", "b", "c", "d"}) hl::add(dir, f09_mark(id, url));
    auto seen = hl::read(dir);
    size_t loads = hl::detail::file_loads, saves = hl::detail::file_saves;
    hl::set_missing(dir, seen, {"a", "b", "c"});
    const bool once = hl::detail::file_loads - loads == 1 && hl::detail::file_saves - saves == 1;
    seen = hl::read(dir);
    CHECK(once && seen.size() == 4 && seen[0].missing && seen[1].missing && seen[2].missing && !seen[3].missing,
          "fix09-3: three marks not found are one read and one write");

    // one of them was deleted meanwhile: it stays deleted, the rest still goes in one write
    hl::remove(dir, "a");
    saves = hl::detail::file_saves;
    hl::set_missing(dir, seen, {});
    const bool one_write = hl::detail::file_saves - saves == 1;
    const auto after = hl::read(dir);
    CHECK(one_write && after.size() == 3 && !after[0].missing && !after[1].missing, "fix09-3: found again, one write");
    return 0;
}

// 4. A notification of a page costs no reading while the files are unchanged.
static int f09_notice_files() {
    using horeyeus::Perm;
    using horeyeus::SitePrefs;
    const fs::path root = test_tmp_path("fix09-notice");
    fs::create_directories(root);
    const fs::path file = root / "site_prefs.ini";
    SitePrefs there;
    there.set_permission("a.test", "notifications", Perm::Allow);
    there.save_file(file);
    SitePrefs here;
    here.load_file(file);
    CHECK(!here.refresh_if_changed(file) && !here.refresh_if_changed(file), "fix09-4: an unchanged site file is not read");
    there.set_permission("a.test", "notifications", Perm::Block);
    there.save_file(file);
    const bool read = here.refresh_if_changed(file);
    CHECK(read && here.permission("a.test", "notifications") == Perm::Block && !here.refresh_if_changed(file),
          "fix09-4: a Block of another window counts at once, then nothing is read");

    const std::string config = (root / "config.ini").string();
    f09_write(config, "permission_defaults=notifications\n");
    bool read_first = false, read_second = true;
    const bool never = horeyeus::notice_never_file(config, &read_first);
    const bool never_again = horeyeus::notice_never_file(config, &read_second);
    CHECK(never && never_again && read_first && !read_second, "fix09-4: an unchanged settings file is read once");
    f09_write(config, "permission_defaults=location\n");
    CHECK(!horeyeus::notice_never_file(config, &read_first) && read_first && !horeyeus::notice_never_file(config, &read_second) &&
              !read_second,
          "fix09-4: a changed settings file is read again, once");
    return 0;
}

// 5. A login the vault already has is not called "saved".
static int f09_stored_words() {
    namespace ui = horeyeus::save_login_ui;
    test_crypto::PlatformCryptoBackend crypto;
    horeyeus::Vault vault(crypto, test_tmp_path("fix09-vault.dat"));
    CHECK(vault.create("a long enough master").empty(), "fix09-5: a vault");
    const horeyeus::save_login::Login login{"a.test", "me", "secret one"};
    CHECK(ui::store(vault, login) == "Password saved" && ui::store(vault, login) == "This password is already saved.",
          "fix09-5: a login that is there already is said to be there");
    return 0;
}

static int run_fix_09_tests() {
    int failed = f09_emptied_site_prefs();
    failed += f09_emptied_others();
    failed += f09_marks_cache();
    failed += f09_missing_once();
    failed += f09_notice_files();
    failed += f09_stored_words();
    return failed ? 1 : 0;
}
