// Tests of fix 14 of 2.9.0 (no window writes over another window's data). Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/bookmark_backups.hpp"
#include "../src/closed_tabs_store.hpp"
#include "../src/download_log.hpp"
#include "../src/highlights.hpp"
#include "../src/kept_cookies.hpp"
#include "../src/keybinds.hpp"
#include "../src/save_later.hpp"
#include "../src/site_modes.hpp"

#include <sys/file.h>
#include <sys/stat.h>

static std::string f14_read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
static void f14_write(const fs::path& file, const std::string& text) { std::ofstream(file, std::ios::binary | std::ios::trunc) << text; }
static void f14_add(const fs::path& file, const std::string& lines) { std::ofstream(file, std::ios::binary | std::ios::app) << lines; }
static bool f14_has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
static fs::path f14_dir(const char* name) {
    const fs::path dir = test_tmp_path(name);
    fs::create_directories(dir);
    return dir;
}

// Another window: it has the folder until release().
struct F14Held {
    int fd;
    explicit F14Held(const fs::path& dir) : fd(::open(dir.c_str(), O_RDONLY | O_DIRECTORY)) { ::flock(fd, LOCK_EX); }
    void release() {
        if (fd >= 0) ::close(fd);
        fd = -1;
    }
    ~F14Held() { release(); }
    F14Held(const F14Held&) = delete;
};

// A queue without a timer for one test. Every lock is tried once, so that a busy one costs no time. Declared after the
// objects that write, so that it is stopped before they go.
struct F14Queue {
    F14Queue() {
        horeyeus::save_later::start([] {});
        horeyeus::platform::lock_deadline() = std::chrono::steady_clock::time_point::min();
    }
    ~F14Queue() {
        horeyeus::save_later::stop(std::chrono::milliseconds(0));
        horeyeus::platform::lock_deadline().reset();
    }
};

static int f14_config() {
    namespace later = horeyeus::save_later;
    const fs::path dir = f14_dir("fix14-config"), path = dir / "config.ini";
    horeyeus::UserConfig cfg;
    cfg.load(path.string());
    cfg.save(path.string());

    const auto stamp = horeyeus::platform::file_stamp(path);
    cfg.save(path.string());
    CHECK(horeyeus::platform::file_stamp(path) == stamp, "fix14: config.ini that already says the same is not written again");

    F14Queue queue;
    F14Held other(dir);
    cfg.homepage = "https://mine.example/";
    cfg.cookie_keep_sites = "mine.example";
    const std::string before = f14_read(path);
    cfg.save(path.string());
    CHECK(f14_read(path) == before && !later::empty(), "fix14: config.ini is not written while another window has the folder");
    horeyeus::kept_cookies::adopt_list(cfg, path.string());
    CHECK(cfg.cookie_keep_sites == "mine.example", "fix14: a list that waits to be written is not replaced by the file's");
    std::string theirs = before;
    const size_t at = theirs.find("restore_tabs=");
    CHECK(at != std::string::npos, "fix14: config.ini has the restore_tabs line");
    horeyeus::UserConfig fresh;
    const bool was = fresh.restore_tabs;
    theirs.replace(at, theirs.find('\n', at) - at, std::string("restore_tabs=") + (was ? "0" : "1"));
    f14_write(path, theirs);
    other.release();
    CHECK(later::run(), "fix14: the queue is empty after the release");
    horeyeus::UserConfig read;
    read.load(path.string());
    CHECK(read.homepage == "https://mine.example/" && read.restore_tabs != was, "fix14: config.ini holds both windows' changes");
    return 0;
}

static int f14_settings_files() {
    namespace later = horeyeus::save_later;
    {
        const fs::path dir = f14_dir("fix14-prefs"), file = dir / "site_prefs.ini";
        horeyeus::SitePrefs prefs;
        prefs.set_zoom("a.example", 1.5);
        CHECK(prefs.save_file(file), "fix14: site settings are written");
        F14Queue queue;
        F14Held other(dir);
        prefs.set_zoom("b.example", 1.2);
        const std::string before = f14_read(file);
        CHECK(prefs.save_file(file) && f14_read(file) == before, "fix14: site settings wait, and that counts as saved");
        f14_add(file, "[c.example]\nzoom=2\n");
        other.release();
        CHECK(later::run(), "fix14: site settings are written after the release");
        horeyeus::SitePrefs read;
        read.load_file(file);
        CHECK(read.zoom("a.example") && read.zoom("b.example") && read.zoom("c.example"), "fix14: site_prefs.ini holds both changes");
    }
    {
        const fs::path dir = f14_dir("fix14-keys");
        horeyeus::keybinds::Keymap keys;
        keys.save(dir.string());
        F14Queue queue;
        F14Held other(dir);
        CHECK(keys.add("new_tab", "ctrl+alt+j"), "fix14: a free combo");
        const fs::path file = horeyeus::keybinds::Keymap::path(dir.string());
        const std::string before = f14_read(file);
        keys.save(dir.string());
        CHECK(f14_read(file) == before, "fix14: keybinds.ini is not written while the folder is busy");
        f14_add(file, "new_window=ctrl+alt+k\n");
        keys.load(dir.string());  // the window follows the other one's write
        CHECK(!keys.action_for("ctrl+alt+j").empty(), "fix14: following the file keeps a shortcut that waits");
        other.release();
        CHECK(later::run(), "fix14: keybinds are written after the release");
        horeyeus::keybinds::Keymap read;
        read.load(dir.string());
        CHECK(read.action_for("ctrl+alt+j") == "new_tab" && read.action_for("ctrl+alt+k") == "new_window",
              "fix14: keybinds.ini holds both changes");
    }
    {
        const fs::path dir = f14_dir("fix14-modes"), file = dir / "site_modes.ini";
        horeyeus::site_modes::Rules rules;
        rules.set("a.example", "iso");
        rules.save(dir.string());
        F14Queue queue;
        F14Held other(dir);
        rules.set("b.example", "tor");
        const std::string before = f14_read(file);
        CHECK(rules.save(dir.string()) && f14_read(file) == before, "fix14: site_modes.ini is not written while the folder is busy");
        f14_add(file, "site.c.example=std\n");
        rules.load(dir.string());
        other.release();
        CHECK(later::run(), "fix14: site modes are written after the release");
        const std::string text = f14_read(file);
        CHECK(f14_has(text, "site.a.example=iso") && f14_has(text, "site.b.example=tor") && f14_has(text, "site.c.example=std"),
              "fix14: site_modes.ini holds both changes");
    }
    return 0;
}

static int f14_lists() {
    namespace later = horeyeus::save_later;
    namespace hl = horeyeus::highlights;
    {
        const fs::path dir = f14_dir("fix14-marks"), file = dir / "highlights.tsv";
        CHECK(hl::add(dir.string(), f09_mark("a", "https://a.example/")).empty(), "fix14: a first highlight");
        F14Queue queue;
        F14Held other(dir);
        const std::string before = f14_read(file);
        CHECK(hl::add(dir.string(), f09_mark("b", "https://b.example/")).empty(), "fix14: a highlight that waits counts as saved");
        CHECK(hl::change(dir.string(), "b", "note", "later").empty() && f14_read(file) == before,
              "fix14: highlights.tsv is not written while the folder is busy, a note for a waiting mark is kept");
        f14_add(file, hl::detail::write_line(f09_mark("c", "https://c.example/")) + "\n");
        other.release();
        CHECK(later::run(), "fix14: highlights are written after the release");
        const auto marks = hl::read(dir.string());
        CHECK(marks.size() == 3 && f14_has(f14_read(file), "later"), "fix14: highlights.tsv holds both windows' marks and the note");
    }
    {
        const fs::path dir = f14_dir("fix14-marks-gone");
        hl::add(dir.string(), f09_mark("keep", "https://other.example/"));
        hl::add(dir.string(), f09_mark("old", "https://x.example/"));
        F14Queue queue;
        F14Held other(dir);
        hl::add(dir.string(), f09_mark("new", "https://x.example/page"));
        hl::forget_host(dir.string(), "x.example");
        CHECK(hl::read(dir.string()).size() == 2, "fix14: nothing is deleted while the folder is busy");
        other.release();
        CHECK(later::run(), "fix14: the deletion runs after the release");
        const auto marks = hl::read(dir.string());
        CHECK(marks.size() == 1 && marks[0].id == "keep", "fix14: a forgotten site's waiting highlight does not come back");
    }
    {
        const fs::path dir = f14_dir("fix14-books"), file = dir / "bookmarks.tsv";
        horeyeus::BookmarkManager books;
        books.init(dir.string());
        books.add_or_update_page("https://a.example/", "A");
        F14Queue queue;
        F14Held other(dir);
        const std::string before = f14_read(file);
        books.add_or_update_page("https://b.example/", "B");
        CHECK(f14_read(file) == before, "fix14: bookmarks.tsv is not written while the folder is busy");
        f14_add(file, "https://c.example/\tC\t2026-01-01 10:00\n");
        other.release();
        CHECK(later::run(), "fix14: bookmarks are written after the release");
        horeyeus::BookmarkManager read;
        read.init(dir.string());
        CHECK(read.is_bookmarked("https://a.example/") && read.is_bookmarked("https://b.example/") &&
                  read.is_bookmarked("https://c.example/"),
              "fix14: bookmarks.tsv holds both windows' bookmarks");

        const std::string name = horeyeus::bookmark_backups::keep(horeyeus::bookmark_backups::folder(dir.string()),
                                                                  "https://old.example/\tOld\t2025-01-01 10:00\n", 1700000000);
        F14Held again(dir);
        const std::string full = f14_read(file);
        const auto restored = books.restore_backup(name);
        CHECK(restored.status == horeyeus::BookmarkManager::RestoreStatus::Done && f14_read(file) == full,
              "fix14: a backup restored while the folder is busy waits");
        books.add_or_update_page("https://after.example/", "After");
        again.release();
        CHECK(later::run(), "fix14: the restore runs after the release");
        horeyeus::BookmarkManager last;
        last.init(dir.string());
        CHECK(last.page_bookmarks().size() == 2 && last.is_bookmarked("https://old.example/") &&
                  last.is_bookmarked("https://after.example/"),
              "fix14: the file is the backup plus what was added afterwards");
    }
    {
        const fs::path dir = f14_dir("fix14-reading"), file = dir / "reading_list.tsv";
        horeyeus::ReadingList list;
        list.init(dir.string());
        list.add("https://a.example/", "A", 1);
        F14Queue queue;
        F14Held other(dir);
        const std::string before = f14_read(file);
        list.add("https://b.example/", "B", 2);
        list.set_read("https://a.example/", true);
        CHECK(f14_read(file) == before, "fix14: the reading list is not written while the folder is busy");
        f14_add(file, "https://c.example/\tC\t3\t0\n");
        other.release();
        CHECK(later::run(), "fix14: the reading list is written after the release");
        horeyeus::ReadingList read;
        read.init(dir.string());
        CHECK(read.items().size() == 3 && f14_has(f14_read(file), "https://a.example/\tA\t1\t1"),
              "fix14: the reading list holds both windows' changes");
    }
    return 0;
}

static int f14_history() {
    namespace later = horeyeus::save_later;
    const fs::path root = f14_dir("fix14-history"), saved = root / "saved_data", file = saved / "history.txt";
    fs::create_directories(saved);
    f14_write(root / "config.ini", "history_keep=max\n");
    horeyeus::PrivacyManager pm;
    pm.init_directories(saved.string());
    pm.record_history("https://one.example/");
    {
        F14Queue queue;
        F14Held other(saved);
        const std::string before = f14_read(file);
        pm.record_history("https://two.example/");
        CHECK(f14_read(file) == before, "fix14: history.txt is not written while the folder is busy");
        f14_add(file, "https://other.example/\n");
        other.release();
        CHECK(later::run(), "fix14: history is written after the release");
        const std::string text = f14_read(file);
        CHECK(f14_has(text, "one.example") && f14_has(text, "two.example") && f14_has(text, "other.example"),
              "fix14: history.txt holds both windows' pages");

        F14Held again(saved);
        pm.record_history("https://secret.example/");
        const std::string full = f14_read(file);
        pm.remove_history_entry("https://two.example/");
        pm.remove_history_for_host("secret.example");
        pm.record_history("https://after.example/");
        CHECK(f14_read(file) == full, "fix14: a deletion waits while the folder is busy");
        again.release();
        CHECK(later::run(), "fix14: the deletion runs after the release");
        const std::string left = f14_read(file);
        CHECK(!f14_has(left, "secret.example") && !f14_has(left, "two.example") && f14_has(left, "after.example") &&
                  f14_has(left, "other.example"),
              "fix14: what was forgotten is gone, what came after is kept");

        F14Held third(saved);
        pm.persist_history();  // an older write of everything
        pm.clear_history();
        CHECK(fs::exists(file), "fix14: clearing waits while the folder is busy");
        third.release();
        CHECK(later::run() && !fs::exists(file), "fix14: an older waiting write does not bring cleared history back");
    }
    {
        F14Queue queue;
        CHECK(pm.save_site_domain("a.example"), "fix14: a saved site");
        F14Held other(saved);
        const std::string before = f14_read(saved / "saved_sites.txt");
        CHECK(pm.save_site_data("b.example", "{\"k\":1}") && f14_read(saved / "saved_sites.txt") == before &&
                  pm.is_site_saved("b.example"),
              "fix14: a site saved while busy waits and is known at once");
        CHECK(pm.clear_all_saved_sites() == 2 && pm.saved_sites().empty(), "fix14: clearing the sites counts both");
        other.release();
        CHECK(later::run(), "fix14: the site list runs after the release");
        CHECK(!fs::exists(saved / "saved_sites.txt") && !fs::exists(saved / "sites"), "fix14: no saved site comes back");
    }
    return 0;
}

static int f14_downloads_and_cookies() {
    namespace later = horeyeus::save_later;
    namespace log = horeyeus::download_log;
    {
        const fs::path root = f14_dir("fix14-downloads");
        f14_write(root / "config.ini", "remember_downloads=1\n");
        const std::string config = (root / "config.ini").string();
        horeyeus::UserConfig cfg;
        cfg.load(config);
        horeyeus::DownloadItemInfo item;
        item.id = 1;
        item.filename = "a.bin";
        item.url = "https://a.example/a.bin";
        item.status = "completed";
        std::vector<horeyeus::DownloadItemInfo> list{item};
        const std::set<uint64_t> hidden;
        log::Window window;
        log::changed(window, cfg, root.string(), list, hidden);
        const fs::path file = log::path(root.string());
        CHECK(f14_has(f14_read(file), "a.bin"), "fix14: a download is remembered");
        F14Queue queue;
        F14Held other(root);
        const std::string before = f14_read(file);
        item.id = 2;
        item.filename = "b.bin";
        item.url = "https://a.example/b.bin";
        list.push_back(item);
        log::changed(window, cfg, root.string(), list, hidden);
        log::forget(root.string());
        CHECK(f14_read(file) == before, "fix14: downloads.tsv is left alone while the folder is busy");
        other.release();
        CHECK(later::run() && !fs::exists(file), "fix14: forgotten downloads stay forgotten after a waiting write");

        F14Held again(root);
        log::changed(window, cfg, root.string(), list, hidden);
        again.release();
        cfg.remember_downloads = false;  // the switch, used before the waiting write has run
        cfg.chosen("remember_downloads");
        cfg.save(config);
        CHECK(!cfg.remember_downloads && f14_has(f14_read(config), "remember_downloads=0"),
              "fix14: a waiting write of the list does not take back a switch used after it");
    }
    {
        namespace kc = horeyeus::kept_cookies;
        const fs::path saved = f14_dir("fix14-cookies");
        const std::string config = (saved / "none.ini").string();
        kc::Cookie c;
        c.name = "session";
        c.value = "1";
        c.domain = ".example.com";
        c.path = "/";
        kc::Store base;
        F14Queue queue;
        {
            F14Held other(saved);
            CHECK(!kc::store_now(saved.string(), config, "example.com", {c}, base, 1000) && !fs::exists(kc::file_in(saved.string())),
                  "fix14: kept cookies are not written while the folder is busy");
            kc::drop_cookies(saved.string(), {"example.com"}, true);
            other.release();
            CHECK(later::run(), "fix14: the cookie jobs run after the release");
            CHECK(!f14_has(f14_read(kc::file_in(saved.string())), "session"), "fix14: a waiting store does not bring cookies back");
        }
        {
            F14Held other(saved);
            kc::store_now(saved.string(), config, "example.com", {c}, base, 1000);
            ++kc::generation();  // deleted meanwhile, with nothing to write
            other.release();
            CHECK(later::run(), "fix14: the queue empties");
            CHECK(!f14_has(f14_read(kc::file_in(saved.string())), "session"), "fix14: a snapshot taken before a deletion is dropped");
        }
    }
    return 0;
}

static int f14_closing() {
    namespace later = horeyeus::save_later;
    namespace hl = horeyeus::highlights;
    const fs::path dir = f14_dir("fix14-close"), path = dir / "config.ini";
    horeyeus::UserConfig cfg;
    cfg.load(path.string());
    cfg.save(path.string());
    hl::add(dir.string(), f09_mark("x", "https://x.example/"));
    F14Held other(dir);  // never released
    later::start([] {});
    cfg.homepage = "https://never.example/";
    const std::string before = f14_read(path);
    cfg.save(path.string());
    hl::forget_host(dir.string(), "x.example");
    const auto from = std::chrono::steady_clock::now();
    later::stop();
    const auto took = std::chrono::steady_clock::now() - from;
    CHECK(took >= std::chrono::milliseconds(1900) && took < std::chrono::milliseconds(2800),
          "fix14: closing waits about two seconds for a lock that is never released");
    CHECK(later::empty() && !later::active() && f14_read(path) == before, "fix14: then the queue is off and the file as it was");
    CHECK(hl::read(dir.string()).empty(), "fix14: a deletion is done even then");
    return 0;
}

static int f14_no_lock_and_closed_tabs() {
    namespace later = horeyeus::save_later;
    {
        const fs::path dir = f14_dir("fix14-nolock"), path = dir / "config.ini";
        horeyeus::UserConfig cfg;
        cfg.load(path.string());
        cfg.save(path.string());
        F14Queue queue;
        fs::permissions(dir, fs::perms::owner_write | fs::perms::owner_exec, fs::perm_options::replace);  // cannot be opened
        cfg.homepage = "https://still.example/";
        cfg.save(path.string());
        fs::permissions(dir, fs::perms::owner_all, fs::perm_options::replace);
        CHECK(f14_has(f14_read(path), "still.example") && later::empty(), "fix14: without any lock a write goes on as before");
    }
    {
        const fs::path file = f14_dir("fix14-closed") / "closed_tabs.txt";
        f14_write(file, "old");
        struct stat before {}, after {};
        ::stat(file.c_str(), &before);
        horeyeus::ClosedTabsStore store;
        store.push({"https://a.example/", "A", false, 0, 1});
        const int old = ::open(file.c_str(), O_RDONLY);  // keeps the old file's number from being used again
        CHECK(horeyeus::write_closed_tabs(file, store), "fix14: closed tabs are written");
        ::stat(file.c_str(), &after);
        ::close(old);
        CHECK(before.st_ino != after.st_ino && (after.st_mode & 0777) == 0600 && f14_read(file) == store.serialize(),
              "fix14: closed_tabs.txt is replaced by a new owner-only file");
    }
    return 0;
}

static int run_fix_14_tests() {
    if (f14_config() || f14_settings_files() || f14_lists() || f14_history() || f14_downloads_and_cookies() || f14_closing() ||
        f14_no_lock_and_closed_tabs())
        return 1;
    return 0;
}
