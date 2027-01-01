// Tests of item r211_08a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// The start page with your day: the to-do store, the newest articles, the messages and the cards.
#include "../src/builtin_pages.hpp"
#include "../src/page_actions.hpp"
#include "../src/page_messages.hpp"
#include "../src/port_common.hpp"

#if !defined(_WIN32)
#include <unistd.h>
#endif

namespace r211_08a {

inline bool has(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

inline size_t count(const std::string& hay, const std::string& needle) {
    size_t n = 0;
    for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) ++n;
    return n;
}

inline std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

inline std::string fresh(const char* name) {
    const fs::path dir = test_tmp_path(name);
    fs::create_directories(dir);
    return dir.string();
}

// No other test may see the source.
struct Source {
    explicit Source(const horeyeus::home_day::Day& day) {
        horeyeus::home_day::source() = [day] { return day; };
    }
    ~Source() { horeyeus::home_day::source() = nullptr; }
};

}  // namespace r211_08a

static int r211_08a_store() {
    namespace td = horeyeus::todo;
    using namespace r211_08a;
    const std::string root = fresh("r211-08a-store");
    CHECK(td::load(root).empty(), "r211-08a: a new profile has no entries");

    const auto first = td::add(root, "  Buy milk ", 100);
    CHECK(first.changed && first.error.empty() && first.list.size() == 1 && first.list[0].text == "Buy milk" && !first.list[0].done && first.list[0].time == 100,
          "r211-08a: one entry, trimmed");
    CHECK(first.list.size() == 1 && first.list[0].id.size() == 16 && first.list[0].id.find_first_not_of("0123456789abcdef") == std::string::npos,
          "r211-08a: the browser makes the id");
    const std::string odd = "line\nbreak\ttab \\t back";
    const auto second = td::add(root, odd, 101);
    CHECK(second.list.size() == 2 && second.list[0].text == odd && td::load(root).size() == 2 && td::load(root)[0].text == odd,
          "r211-08a: newest first; a line break, a tab and a backslash come back as they were");
    CHECK(count(text_of(td::file_of(root)), "\n") == 2, "r211-08a: one line per entry");

    std::string wide;
    for (int i = 0; i < 200; ++i) wide += "\xC3\xA9";
    CHECK(td::add(root, wide, 102).changed, "r211-08a: 200 characters are accepted, counted as characters");
    const auto long_one = td::add(root, wide + "x", 103);
    CHECK(!long_one.changed && long_one.error.empty() && long_one.list.size() == 3, "r211-08a: 201 characters are not accepted");
    CHECK(!td::add(root, "   ", 103).changed && td::load(root).size() == 3, "r211-08a: an empty text adds nothing");

    const std::string id = first.list[0].id;
    const auto ticked = td::set_done(root, id, true);
    CHECK(ticked.changed && ticked.list.size() == 3 && ticked.list[2].id == id && ticked.list[2].done && td::load(root)[2].done, "r211-08a: a tick is stored");
    CHECK(!td::set_done(root, "00000000", true).changed && !td::remove(root, "00000000").changed, "r211-08a: an unknown id changes nothing");
    const auto cleared = td::clear_done(root);
    CHECK(cleared.changed && cleared.list.size() == 2 && td::load(root).size() == 2, "r211-08a: clear done removes the done ones only");
    const auto gone = td::remove(root, second.list[0].id);
    CHECK(gone.changed && gone.list.size() == 1, "r211-08a: remove one entry");
    const auto back = td::restore(root, odd, true, 104);
    CHECK(back.changed && back.list.size() == 2 && back.list[0].done && back.list[0].text == odd, "r211-08a: undo brings text and state back");

    // ---- 100 entries ----
    const std::string full = fresh("r211-08a-full");
    for (int i = 0; i < 100; ++i) td::add(full, "entry " + std::to_string(i), i);
    CHECK(td::load(full).size() == 100 && td::load(full)[0].text == "entry 99", "r211-08a: 100 entries fit");
    const std::string before = text_of(td::file_of(full));
    const auto over = td::add(full, "one more", 200);
    CHECK(!over.changed && over.error == "full" && over.list.size() == 100 && text_of(td::file_of(full)) == before, "r211-08a: the 101st is refused");

    // ---- damaged, empty, unreadable ----
    const std::string bad = fresh("r211-08a-bad");
    const std::string rubbish = "0123456789abcdef\t0\t5\tfine\nnot a line\n";
    std::ofstream(td::file_of(bad), std::ios::binary) << rubbish;
    CHECK(td::load(bad).empty() && !fs::exists(td::file_of(bad)) && text_of(td::file_of(bad).string() + ".bad") == rubbish,
          "r211-08a: a damaged file is kept as todo.tsv.bad and the list starts empty");
    CHECK(td::add(bad, "again", 1).changed && td::load(bad).size() == 1, "r211-08a: and the list works again");
    const std::string empty = fresh("r211-08a-empty");
    std::ofstream(td::file_of(empty), std::ios::binary).flush();
    CHECK(td::load(empty).empty() && !fs::exists(td::file_of(empty).string() + ".bad"), "r211-08a: an empty file is an empty list");
    const std::string folder = fresh("r211-08a-folder");
    fs::create_directories(td::file_of(folder));
    const auto unreadable = td::add(folder, "x", 1);
    CHECK(!unreadable.changed && unreadable.error == "save" && fs::is_directory(td::file_of(folder)), "r211-08a: what cannot be read is not written over");
#if !defined(_WIN32)
    if (::geteuid() != 0) {
        const std::string locked = fresh("r211-08a-readonly");
        td::add(locked, "kept", 1);
        const std::string stored = text_of(td::file_of(locked));
        fs::permissions(locked, fs::perms::owner_read | fs::perms::owner_exec);
        const auto refused = td::add(locked, "lost", 2);
        fs::permissions(locked, fs::perms::owner_all);
        CHECK(!refused.changed && refused.error == "save" && refused.list.size() == 1 && refused.list[0].text == "kept" && text_of(td::file_of(locked)) == stored,
              "r211-08a: without the right to write the stored list is answered");
    }
#endif
    return 0;
}

static int r211_08a_messages() {
    namespace hd = horeyeus::home_day;
    namespace td = horeyeus::todo;
    namespace fd = horeyeus::feeds;
    using namespace r211_08a;
    const std::string root = fresh("r211-08a-messages");

    const auto added = hd::handle(root, "todo-add:<script>alert(1)</script>", 10);
    CHECK(added.known && has(added.script, "todoSet({\"op\":\"add\",\"ok\":true") && !has(added.script, "<script") && td::load(root).size() == 1 &&
              td::load(root)[0].text == "<script>alert(1)</script>",
          "r211-08a: add answers with the list; the text is stored as typed and cannot leave its string");
    const std::string id = td::load(root)[0].id;
    hd::handle(root, "todo-done:{\"id\":\"" + id + "\"}", 11);
    CHECK(!td::load(root)[0].done, "r211-08a: a tick without a state changes nothing");
    hd::handle(root, "todo-done:{\"id\":\"" + id + "\",\"done\":true}", 11);
    CHECK(td::load(root)[0].done, "r211-08a: the tick message");
    hd::handle(root, "todo-remove:" + id, 12);
    CHECK(td::load(root).empty(), "r211-08a: the remove message");
    hd::handle(root, "todo-restore:{\"text\":\"back\",\"done\":true}", 13);
    CHECK(td::load(root).size() == 1 && td::load(root)[0].done && td::load(root)[0].text == "back", "r211-08a: the undo message");
    CHECK(has(hd::handle(root, "todo-list", 14).script, "\"text\":\"back\""), "r211-08a: the list message");
    hd::handle(root, "todo-clear-done", 15);
    CHECK(td::load(root).empty(), "r211-08a: the clear done message");
    CHECK(!hd::handle(root, "todo-other", 16).known && !hd::handle(root, "feed-read:{}", 16).known, "r211-08a: other messages are not its own");

    fd::add(root, "https://a.example/feed", "A");
    fd::Parsed got;
    got.ok = true;
    got.entries.push_back({"one", "One", "https://a.example/1", "", 1000, false});
    got.entries.push_back({"two", "Two", "https://a.example/2", "", 2000, false});
    fd::store(root, "https://a.example/feed", got, "", 3000);
    CHECK(hd::newest(root, 5).size() == 2, "r211-08a: two unread");
    hd::handle(root, "home-article-read:{\"url\":\"\",\"id\":\"\"}", 17);
    hd::handle(root, "home-article-read:{\"url\":\"https://a.example/feed\",\"id\":\"\"}", 17);
    CHECK(hd::newest(root, 5).size() == 2, "r211-08a: an empty address or id never marks everything read");
    const auto read = hd::handle(root, "home-article-read:{\"url\":\"https://a.example/feed\",\"id\":\"two\"}", 18);
    const auto left = hd::newest(root, 5);
    CHECK(read.known && read.script.empty() && left.size() == 1 && left[0].id == "one", "r211-08a: a click marks that article read, the kept result follows");
    return 0;
}

static int r211_08a_newest() {
    namespace hd = horeyeus::home_day;
    namespace fd = horeyeus::feeds;
    using namespace r211_08a;
    const std::string root = fresh("r211-08a-feeds");
    CHECK(hd::newest(root, 5).empty(), "r211-08a: no feeds, no articles");
    fd::add(root, "https://www.a.example/feed", "A");
    fd::add(root, "https://b.example/feed", "B");
    fd::Parsed a, b;
    a.ok = b.ok = true;
    for (int i = 0; i < 6; ++i) {
        a.entries.push_back({"a" + std::to_string(i), "A" + std::to_string(i), "https://www.a.example/" + std::to_string(i), "", 1000 + 20 * i, i == 5});
        b.entries.push_back({"b" + std::to_string(i), "B" + std::to_string(i), "https://b.example/" + std::to_string(i), "", 1010 + 20 * i, false});
    }
    b.entries.push_back({"nolink", "No link", "", "", 5000, false});
    fd::store(root, "https://www.a.example/feed", a, "", 9000);
    fd::store(root, "https://b.example/feed", b, "", 9000);
    const auto got = hd::newest(root, 5);
    std::string order;
    for (const auto& x : got) order += x.id + " ";
    CHECK(order == "b5 b4 a4 b3 a3 ", "r211-08a: the 5 newest unread of all feeds, read ones and ones without a link left out");
    CHECK(got.size() == 5 && got[2].feed == "https://www.a.example/feed" && got[2].site == "a.example" && got[2].title == "A4" &&
              got[2].link == "https://www.a.example/4" && got[2].time == 1080,
          "r211-08a: what an article carries");
    fd::remove(root, "https://b.example/feed");
    CHECK(hd::newest(root, 5).size() == 5 && hd::newest(root, 5)[0].id == "a4", "r211-08a: a removed feed is gone from the kept result");
    return 0;
}

static int r211_08a_page() {
    namespace hd = horeyeus::home_day;
    namespace td = horeyeus::todo;
    using horeyeus::UserConfig;
    using namespace r211_08a;
    horeyeus::BookmarkManager bm;
    UserConfig cfg;
    cfg.bridge_token = "t";
    auto page = [&](const UserConfig& c) { return horeyeus::build_home_page_html(bm, c); };

    const std::string plain = page(cfg);
    CHECK(!has(plain, "home-date") && !has(plain, "home-todo") && !has(plain, "todo") && !has(plain, "home-articles") && !has(plain, "home-reading"),
          "r211-08a: without a source the start page is as before");

    hd::Day day;
    day.data_root = fresh("r211-08a-page");
    td::add(day.data_root, "<script>alert('todo')</script>", 1);
    day.follows = true;
    const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
    for (int i = 0; i < 6; ++i)
        day.articles.push_back({"https://f.example/feed", "id" + std::to_string(i), "Article " + std::to_string(i) + " <script>x</script>",
                                "https://f.example/" + std::to_string(i), "f.example", now - 7200});
    day.loaded = now - 2 * 86400 - 100;
    for (int i = 0; i < 4; ++i) day.read.push_back({"https://r.example/" + std::to_string(i), "Saved <b>" + std::to_string(i), 7});
    {
        const Source source(day);
        const std::string p = page(cfg);
        CHECK(has(p, "id=\"home-date\"") && p.find("id=\"greet\"") < p.find("id=\"home-date\"") && has(p, "data-lang=\"en-GB\""), "r211-08a: the date after the greeting");
        CHECK(count(p, "id=\"home-todo\"") == 1 && count(p, "id=\"home-articles\"") == 1 && !has(p, "id=\"home-reading\""),
              "r211-08a: To do and New articles once, Read next is off");
        CHECK(p.find("id=\"home-todo\"") < p.find("id=\"home-articles\"") && p.find("id=\"home-articles\"") < p.find("id=\"home-setup\""),
              "r211-08a: they come before the other cards");
        CHECK(!has(p, "<script>alert('todo')") && !has(p, "<script>x</script>") && has(p, "Article 0 &lt;script&gt;"), "r211-08a: texts of users and websites are escaped");
        CHECK(has(p, "Article 4 ") && !has(p, "Article 5 ") && p.find("Article 0 ") < p.find("Article 4 "), "r211-08a: five articles in the given order");
        CHECK(has(p, "href=\"https://f.example/0\" rel=\"noreferrer\"") && has(p, "data-feed=\"https://f.example/feed\" data-id=\"id0\"") && has(p, "2 h ago"),
              "r211-08a: an article row");
        CHECK(has(p, "Last loaded 2 days ago."), "r211-08a: old articles say how old");
        for (const std::string& name : horeyeus::page_messages::posted_by(p)) {
            if (name.rfind("todo-", 0) != 0 && name.rfind("home-article-", 0) != 0) continue;
            bool listed = false;
            for (const auto& m : horeyeus::page_messages::all()) listed = listed || name == m.name;
            CHECK(listed, "r211-08a: a posted name that is not listed: " + name);
        }
        CHECK(has(p, "post('todo-list')") && has(p, "post('todo-add:'") && has(p, "post('home-article-read:'"), "r211-08a: the page posts its messages");

        UserConfig c = cfg;
        c.home_show_reading = true;
        const std::string with = page(c);
        CHECK(count(with, "id=\"home-reading\"") == 1 && has(with, "Saved &lt;b&gt;2") && !has(with, "Saved &lt;b&gt;3") && has(with, "7 min read") &&
                  with.find("id=\"home-articles\"") < with.find("id=\"home-reading\""),
              "r211-08a: Read next shows three entries with reading time");
        c.home_show_greeting = false;
        CHECK(!has(page(c), "id=\"home-date\"") && has(page(c), "id=\"home-todo\""), "r211-08a: the date belongs to Greeting");
        for (const auto& option : horeyeus::beta::options()) {
            if (std::string(option.key) != horeyeus::beta::kHome) continue;
            for (const auto& choice : option.choices) {
                UserConfig look = cfg;
                look.home_show_reading = true;
                look.beta.set(horeyeus::beta::kHome, choice.value);
                const std::string each = page(look);
                CHECK(count(each, "id=\"home-todo\"") == 1 && count(each, "id=\"home-articles\"") == 1 && count(each, "id=\"home-reading\"") == 1,
                      std::string("r211-08a: each card once in layout ") + choice.value);
                CHECK(has(each, "id=\"home-articles\" open>") != (std::string(choice.value) == "stage") && has(each, "id=\"home-todo\" open "),
                      std::string("r211-08a: closed cards only in the one column layout: ") + choice.value);
            }
        }
        UserConfig hidden = cfg;
        CHECK(hidden.hide_home_card("todo") && hidden.hide_home_card("articles"), "r211-08a: both cards can be hidden");
        CHECK(!has(page(hidden), "id=\"home-todo\"") && !has(page(hidden), "id=\"home-articles\""), "r211-08a: hidden cards are gone");
        CHECK(hidden.show_all_home_cards() && has(page(hidden), "id=\"home-todo\"") && !hidden.home_show_reading, "r211-08a: Show hidden cards brings them back");
    }
    {
        UserConfig c = cfg;
        c.home_show_reading = true;
        hd::Day other = day;
        other.is_private = true;
        {
            const Source source(other);
            const std::string p = page(c);
            CHECK(has(p, "id=\"home-date\"") && has(p, "id=\"home-todo\"") && !has(p, "id=\"home-articles\"") && !has(p, "id=\"home-reading\""),
                  "r211-08a: an isolated or Tor tab shows date and To do only");
        }
        other.is_private = false;
        other.follows = false;
        other.read.clear();
        {
            const Source source(other);
            const std::string p = page(c);
            CHECK(!has(p, "id=\"home-articles\"") && has(p, "Nothing saved for later."), "r211-08a: no feeds, no card; an empty reading list says so");
        }
        other.follows = true;
        other.articles.clear();
        other.loaded = now - 3600;
        const Source source(other);
        const std::string p = page(c);
        CHECK(has(p, "id=\"home-articles-none\">Nothing new.") && has(p, "All articles") && !has(p, "Last loaded"), "r211-08a: everything read");
    }
    CHECK(!has(page(cfg), "home-todo"), "r211-08a: the source is gone again");
    return 0;
}

static int r211_08a_settings() {
    using horeyeus::UserConfig;
    using namespace r211_08a;
    const fs::path dir = fresh("r211-08a-settings");
    horeyeus::keybinds::Keymap keys;
    horeyeus::site_modes::Rules rules;
    UserConfig c;
    CHECK(!c.home_show_reading, "r211-08a: Read next is off by default");
    const auto on = horeyeus::port::apply_setting("cfg_home_show:reading:1", c, keys, rules, dir.string());
    CHECK(on.handled && on.pages_changed && c.home_show_reading, "r211-08a: the switch");
    UserConfig back;
    back.import_config_text(c.export_config_text());
    CHECK(back.home_show_reading, "r211-08a: the switch survives saving");
    horeyeus::port::apply_setting("cfg_home_show:reading:0", c, keys, rules, dir.string());
    CHECK(!c.home_show_reading, "r211-08a: Hide this card switches it off");
    horeyeus::port::apply_setting("cfg_home_show:card-todo:0", c, keys, rules, dir.string());
    CHECK(c.is_home_card_hidden("todo"), "r211-08a: Hide this card on To do");
    const auto& live = horeyeus::page_actions::live_page_messages();
    CHECK(std::count(live.begin(), live.end(), "todo-") == 1 && std::count(live.begin(), live.end(), "home-article-") == 1,
          "r211-08a: the cards change in place");
#if defined(__linux__) && !defined(__APPLE__)
    const horeyeus::ExtensionsManager exts;
    const std::string settings = horeyeus::build_settings_page_html(c, exts, "advanced", nullptr, horeyeus::AccountSession(), true);
    CHECK(has(settings, "data-post=\"cfg_home_show:reading\"") && has(settings, "Show what to read next") &&
              settings.find("cfg_home_show:driftline") < settings.find("cfg_home_show:reading"),
          "r211-08a: the Settings row after Driftline");
#endif
    return 0;
}

static int run_r211_08a_tests() {
    return r211_08a_store() + r211_08a_messages() + r211_08a_newest() + r211_08a_page() + r211_08a_settings() ? 1 : 0;
}
