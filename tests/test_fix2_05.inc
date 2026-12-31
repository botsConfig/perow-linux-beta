// Tests of fix fix2_05 (a write that really fails is told once). Included by tests/test_suite.cpp after the CHECK macro.
// F14Held, F14Queue and f14_dir come from test_fix_14.inc.
#include "../src/highlights.hpp"
#include "../src/save_later.hpp"
#include "../src/site_prefs.hpp"
#if defined(__linux__)
#include "../src/gtk_save_later.hpp"
#endif

// The window of one test: what it was told, in order. Gone with it: the hook and what was told.
struct F05Told {
    std::vector<std::string> stores;
    F05Told() {
        horeyeus::save_later::queue().told.clear();
        horeyeus::save_later::queue().failed = [this](const std::string& store) { stores.push_back(store); };
    }
    ~F05Told() {
        horeyeus::save_later::queue().failed = nullptr;
        horeyeus::save_later::queue().told.clear();
    }
    F05Told(const F05Told&) = delete;
    // True when exactly this store was told since the last look; the next failure of it is told again.
    bool once(const std::string& store) {
        const bool yes = stores.size() == 1 && stores[0] == store;
        stores.clear();
        horeyeus::save_later::queue().told.clear();
        return yes;
    }
};

// A folder where the file is written first: the file can be read, but not replaced.
static void f05_block(const fs::path& file) { fs::create_directories(fs::path(file.string() + ".tmp") / "full"); }
static void f05_unblock(const fs::path& file) { fs::remove_all(fs::path(file.string() + ".tmp")); }

static horeyeus::highlights::Mark f05_mark(const std::string& text) {
    horeyeus::highlights::Mark m;
    m.url = "https://site.example/page";
    m.text = text;
    return m;
}

static int f05_once() {
    namespace later = horeyeus::save_later;
    later::queue().failed = nullptr;
    later::queue().told.clear();
    later::note_failure("highlights:a");
    CHECK(later::queue().told.empty(), "fix2_05: without a hook nothing happens and nothing counts as told");
    F05Told told;
    later::note_failure("highlights:a");
    later::note_failure("highlights:a");
    CHECK(told.stores.size() == 1 && told.stores[0] == "highlights:a", "fix2_05: a store that fails is told once");
    later::note_success("config:b");
    later::note_failure("highlights:a");
    later::note_failure("config:b");
    CHECK(told.stores.size() == 2 && told.stores[1] == "config:b", "fix2_05: only a success of the same store lets it speak again");
    later::note_success("highlights:a");
    later::note_failure("highlights:a");
    CHECK(told.stores.size() == 3 && told.stores[2] == "highlights:a", "fix2_05: after a success a new failure is told");
    CHECK(later::failure_text("highlights:a") == "A highlight could not be saved. Check the free space on your disk.",
          "fix2_05: the text for highlights");
    CHECK(later::failure_text("site_prefs:a") == "Your choice for a website could not be saved. Check the free space on your disk.",
          "fix2_05: the text for site choices");
    CHECK(later::failure_text("config:a") == "Your settings could not be saved. Check the free space on your disk.",
          "fix2_05: the text for settings");
    CHECK(later::failure_text("keymap:a").empty(), "fix2_05: other stores have no text");
    return 0;
}

static int f05_highlights() {
    namespace later = horeyeus::save_later;
    namespace hl = horeyeus::highlights;
    const fs::path dir = f14_dir("fix05-highlights"), file = dir / "highlights.tsv";
    const std::string data = dir.string(), store = "highlights:" + data;
    CHECK(hl::add(data, f05_mark("first words")).empty(), "fix2_05: a highlight to start with");
    const std::vector<hl::Mark> marks = hl::read(data);
    CHECK(marks.size() == 1, "fix2_05: it is stored");
    const std::string id = marks[0].id;

    F05Told told;
    f05_block(file);
    CHECK(hl::add(data, f05_mark("direct words")) == hl::kSaveFailedMessage && !hl::remove(data, id) && told.stores.empty(),
          "fix2_05: a direct call answers its caller and tells nobody else");
    f05_unblock(file);

    F14Queue queue;
    // Waits for another window, then cannot be written.
    const auto fails_later = [&](const std::function<void()>& change) {
        F14Held other(dir);
        change();
        const bool waited = later::waiting(store);
        f05_block(file);
        other.release();
        const bool gone = later::run();
        f05_unblock(file);
        return waited && gone;
    };

    CHECK(fails_later([&] { hl::add(data, f05_mark("queued words")); }), "fix2_05: an added highlight waits and is tried");
    CHECK(told.once(store), "fix2_05: a queued highlight that cannot be written is told");
    CHECK(fails_later([&] { hl::change(data, id, "note", "a note"); }), "fix2_05: a changed note waits and is tried");
    CHECK(told.once(store), "fix2_05: a queued change that cannot be written is told");
    CHECK(fails_later([&] { hl::set_missing(data, marks, {id}); }), "fix2_05: the missing state waits and is tried");
    CHECK(told.once(store), "fix2_05: a queued missing state that cannot be written is told");
    CHECK(fails_later([&] { hl::remove(data, id); }), "fix2_05: a removal waits and is tried");
    CHECK(told.once(store), "fix2_05: a queued removal that cannot be written is told");
    CHECK(fails_later([&] { hl::forget_host(data, "site.example"); }), "fix2_05: forgetting a site waits and is tried");
    CHECK(told.once(store), "fix2_05: a queued forget that cannot be written is told");

    // Once, and again only after a success.
    CHECK(fails_later([&] { hl::add(data, f05_mark("one")); }), "fix2_05: first failure");
    CHECK(fails_later([&] { hl::add(data, f05_mark("two")); }), "fix2_05: second failure");
    CHECK(told.stores.size() == 1, "fix2_05: a second failure is quiet");
    {
        F14Held other(dir);
        hl::add(data, f05_mark("three"));
        other.release();
        CHECK(later::run(), "fix2_05: a queued highlight is written");
    }
    CHECK(fails_later([&] { hl::add(data, f05_mark("four")); }), "fix2_05: a new failure after the success");
    CHECK(told.stores.size() == 2 && told.stores[1] == store, "fix2_05: after a success it speaks again");
    told.stores.clear();
    later::queue().told.clear();

    // Another window deleted it meanwhile: there is nothing to write.
    {
        F14Held other(dir);
        hl::remove(data, id);
        CHECK(later::waiting(store), "fix2_05: the removal waits");
        f14_write(file, "");
        f05_block(file);
        other.release();
        CHECK(later::run() && told.stores.empty(), "fix2_05: nothing to delete is no failure");
        f05_unblock(file);
    }

    // The file cannot be read by the time the queue gets to it.
    CHECK(hl::add(data, f05_mark("five")).empty(), "fix2_05: a highlight to delete");
    const std::string five = hl::read(data).at(0).id;
    {
        F14Held other(dir);
        hl::remove(data, five);
        fs::remove(file);
        fs::create_directories(file / "full");
        other.release();
        CHECK(later::run(), "fix2_05: the removal is tried");
        CHECK(told.once(store), "fix2_05: a file that cannot be read before the write is told");
        fs::remove_all(file);
    }

    // The window closes while another one still holds the folder.
    CHECK(hl::add(data, f05_mark("six")).empty(), "fix2_05: a highlight for the last try");
    const std::string six = hl::read(data).at(0).id;
    F14Held other(dir);
    hl::remove(data, six);
    f05_block(file);
    later::stop(std::chrono::milliseconds(0));
    CHECK(told.once(store), "fix2_05: a deletion that fails at the last try is told");
    f05_unblock(file);
    return 0;
}

static int f05_site_prefs_and_config() {
    namespace later = horeyeus::save_later;
    const fs::path dir = f14_dir("fix05-choices"), prefs_file = dir / "site_prefs.ini", ini = dir / "config.ini";
    horeyeus::SitePrefs prefs;
    horeyeus::UserConfig cfg;
    cfg.load(ini.string());
    F05Told told;

    f05_block(prefs_file);
    prefs.set_zoom("one.example", 1.5);
    CHECK(!prefs.save_file(prefs_file), "fix2_05: site choices cannot be written");
    prefs.save_file(prefs_file);
    CHECK(told.stores.size() == 1 && told.stores[0] == "site_prefs:" + prefs_file.string(),
          "fix2_05: a site choice written at once that fails is told once");
    f05_unblock(prefs_file);
    CHECK(prefs.save_file(prefs_file), "fix2_05: then it is written");
    f05_block(prefs_file);
    prefs.save_file(prefs_file);
    CHECK(told.stores.size() == 2, "fix2_05: after a success site choices speak again");
    f05_unblock(prefs_file);
    told.stores.clear();
    later::queue().told.clear();

    // A folder in the place of the file: it cannot be read, so it is not written.
    fs::remove(prefs_file);
    fs::create_directories(prefs_file / "full");
    prefs.save_file(prefs_file);
    CHECK(told.once("site_prefs:" + prefs_file.string()), "fix2_05: a site choices file that cannot be read is told");
    fs::remove_all(prefs_file);

    fs::create_directories(ini / "full");
    cfg.save(ini.string());
    cfg.save(ini.string());
    CHECK(told.stores.size() == 1 && told.stores[0] == "config:" + ini.string(), "fix2_05: settings that fail are told once");
    fs::remove_all(ini);
    cfg.save(ini.string());
    f05_block(ini);
    cfg.homepage = "https://other.example/";
    cfg.save(ini.string());
    CHECK(told.stores.size() == 2, "fix2_05: after a success settings speak again");
    f05_unblock(ini);
    told.stores.clear();
    later::queue().told.clear();

    F14Queue queue;
    F14Held other(dir);
    prefs.set_zoom("two.example", 2.0);
    cfg.homepage = "https://third.example/";
    prefs.save_file(prefs_file);
    cfg.save(ini.string());
    CHECK(told.stores.empty() && !later::empty(), "fix2_05: a busy folder is no failure");
    f05_block(prefs_file);
    f05_block(ini);
    other.release();
    CHECK(later::run(), "fix2_05: both are tried");
    CHECK(told.stores.size() == 2 && told.stores[0] == "site_prefs:" + prefs_file.string() && told.stores[1] == "config:" + ini.string(),
          "fix2_05: queued site choices and settings that fail are told");
    f05_unblock(prefs_file);
    f05_unblock(ini);
    return 0;
}

#if defined(__linux__)
static int f05_toast() {
    namespace later = horeyeus::save_later;
    const auto before = horeyeus::app_alive_flag();
    horeyeus::app_alive_flag() = std::make_shared<std::atomic<bool>>(true);
    later::queue().told.clear();
    std::vector<std::string> shown;
    const auto turn = [] {
        for (int i = 0; i < 100 && g_main_context_iteration(nullptr, 0); ++i) {}
    };
    horeyeus::gtk_save_later::start([&shown](const std::string& text) { shown.push_back(text); });
    later::note_failure("config:toast");
    const bool at_once = !shown.empty();
    turn();
    const std::vector<std::string> first = shown;
    later::note_failure("highlights:toast");
    horeyeus::app_alive_flag()->store(false);  // the window closes before the main loop gets to it
    turn();
    later::stop(std::chrono::milliseconds(0));
    later::queue().failed = nullptr;
    later::queue().told.clear();
    horeyeus::app_alive_flag() = before;
    CHECK(!at_once, "fix2_05: the message is not shown from inside the save");
    CHECK(first.size() == 1 && first[0] == later::failure_text("config:toast"), "fix2_05: the window shows the message");
    CHECK(shown.size() == 1, "fix2_05: nothing is shown after the window is gone");
    return 0;
}
#endif

static int run_fix2_05_tests() {
    if (f05_once() != 0) return 1;
    if (f05_highlights() != 0) return 1;
    if (f05_site_prefs_and_config() != 0) return 1;
#if defined(__linux__)
    if (f05_toast() != 0) return 1;
#endif
    return 0;
}
