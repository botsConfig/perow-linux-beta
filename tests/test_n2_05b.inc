// Tests of item n2_05b. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/suggest_scope.hpp"

#include <chrono>

static int run_n2_05b_tests() {
    namespace sc = horeyeus::suggest_scope;
    using horeyeus::Suggestion;
    using horeyeus::SuggestKind;
    const std::string none;  // no search keyword of the user

    // Recognising a scope.
    {
        CHECK(!sc::recognise("@history", none), "scope: the word alone is not a scope yet");
        const auto h = sc::recognise("@history x", none);
        CHECK(h && h->scope == sc::Scope::History && h->rest == "x", "scope: @history x");
        const auto up = sc::recognise("@HISTORY x ", none);
        CHECK(up && up->scope == sc::Scope::History && up->rest == "x", "scope: letter case does not count");
        CHECK(!sc::recognise("@historyx", none) && !sc::recognise("@historyx y", none), "scope: @historyx is no scope");
        CHECK(!sc::recognise(" @tabs", none), "scope: a leading space alone makes no scope");
        const auto sp = sc::recognise(" @tabs secret", none);
        CHECK(sp && sp->scope == sc::Scope::Tabs && sp->rest == "secret", "scope: a pasted leading space keeps the text here");
        const auto b = sc::recognise("@bookmarks #dinner", none);
        CHECK(b && b->scope == sc::Scope::Bookmarks && b->rest == "#dinner", "scope: found before tags");
        CHECK(!sc::recognise("@someone else", none) && !sc::recognise("history x", none), "scope: other texts stay as they are");
        const std::string own = "@history|Mine|https://example.org/?q=%s";
        CHECK(!sc::recognise("@history x", own) && sc::recognise("@tabs x", own), "scope: a keyword of the same name wins");
        CHECK(sc::offers("@h", own).empty() && sc::offers("@", own).size() == 2, "scope: a taken name is not offered");
    }
    // Offers.
    {
        CHECK(sc::offers("@", none).size() == 3, "offers: all three for @");
        const auto b = sc::offers("@b", none);
        CHECK(b.size() == 1 && b[0] == sc::Scope::Bookmarks, "offers: @b");
        CHECK(sc::offers("@History", none).size() == 1, "offers: the whole word, any case");
        CHECK(sc::offers("@x", none).empty() && sc::offers("@history ", none).empty() && sc::offers("a@", none).empty(),
              "offers: nothing for other texts");
        const std::vector<Suggestion> normal = {{SuggestKind::Recommended, "weather today", "weather today"},
                                                {SuggestKind::Page, "https://a.org/@h", "https://a.org/@h"}};
        const auto list = sc::with_offers("@h", none, normal);
        CHECK(list && list->rows.size() == 2 && list->types.size() == 2 && list->rows[0].label == "@history" &&
                  list->rows[0].value == "@history " && list->types[0] == sc::RowType::OfferHistory &&
                  list->rows[1].kind == SuggestKind::Page && list->types[1] == sc::RowType::Normal,
              "offers: in front of the normal rows, without the recommended searches");
        CHECK(!sc::with_offers("@someone", none, normal), "offers: @someone behaves as before");
    }
    // Ranking.
    {
        const std::vector<std::string> history = {
            "https://example.org/oldrust",        "https://rust-lang.org/",        "http://www.rust-lang.org",
            "http://www.rust-lang.org",           "https://rust-lang.org/",        "http://www.rust-lang.org",
            "https://duckduckgo.com/?q=rust",     "https://duckduckgo.com/?q=Rust", "https://example.org/learn/rust",
            "file:///home/rust"};
        const auto rows = sc::history_matches(history, "rust");
        CHECK(rows.size() == 4, "history: one row per page and per search");
        CHECK(rows.size() == 4 && rows[0].kind == SuggestKind::Past && rows[0].value == "Rust",
              "history: a search that is exactly the text is listed, newest spelling");
        CHECK(rows.size() == 4 && rows[1].value == "http://www.rust-lang.org", "history: the spelling visited most");
        CHECK(rows.size() == 4 && rows[2].value == "https://example.org/learn/rust" && rows[3].value == "https://example.org/oldrust",
              "history: start of a word before the middle of one");
        const auto all = sc::history_matches(history, "");
        CHECK(all.size() == 4 && all[0].value == "https://example.org/learn/rust" && all[1].value == "Rust",
              "history: without a text the newest first");
        std::vector<std::string> many;
        for (int i = 0; i < 40; ++i) many.push_back("https://a.org/p" + std::to_string(i));
        CHECK(sc::history_matches(many, "a.org").size() == 12 && sc::history_matches(many, "").size() == 12,
              "history: at most 12 rows");

        std::vector<horeyeus::SuggestBookmark> marks;
        marks.push_back({"https://cook.example/pancakes", "Pancakes #dinner #kids"});
        for (int i = 0; i < 150; ++i) marks.push_back({"https://b.example/" + std::to_string(i), "Page " + std::to_string(i)});
        const auto tagged = sc::bookmark_matches(marks, "#dinner");
        CHECK(tagged.size() == 1 && tagged[0].kind == SuggestKind::Bookmark && tagged[0].value == "https://cook.example/pancakes",
              "bookmarks: found by a tag, also beyond the newest hundred");
        CHECK(sc::bookmark_matches(marks, "").size() == 12 && sc::bookmark_matches(marks, "")[0].value == "https://b.example/149",
              "bookmarks: newest saved first");
    }
    // Tabs without private ones, and the row for no match.
    {
        const std::vector<sc::OpenTab> tabs = {{"https://a.org/", "Alpha news", false},
                                               {"https://secret.org/", "Alpha secret", true},
                                               {"perow://settings/", "Settings", false}};
        const auto a = sc::rows_for({sc::Scope::Tabs, "alpha"}, {}, {}, tabs);
        CHECK(a.rows.size() == 1 && a.rows[0].value == "https://a.org/" && a.types[0] == sc::RowType::Tab,
              "tabs: a hidden tab is never listed");
        const auto all = sc::rows_for({sc::Scope::Tabs, ""}, {}, {}, tabs);
        CHECK(all.rows.size() == 2 && all.rows[0].value == "perow://settings/", "tabs: browser pages are tabs too");
        const auto no = sc::rows_for({sc::Scope::History, "zzzz"}, {"https://a.org/"}, {}, {});
        CHECK(no.rows.size() == 1 && no.types[0] == sc::RowType::Nothing && no.rows[0].label == "Nothing found in history" &&
                  no.rows[0].value.empty(),
              "scope: one row says that nothing was found");
        CHECK(sc::rows_for({sc::Scope::Bookmarks, "q"}, {}, {}, {}).rows[0].label == "Nothing found in bookmarks" &&
                  sc::rows_for({sc::Scope::Tabs, "q"}, {}, {}, {}).rows[0].label == "Nothing found in open tabs",
              "scope: the words per place");
    }
    // What may be forgotten.
    {
        CHECK(sc::may_forget(SuggestKind::Page, false) == sc::Forget::Visit &&
                  sc::may_forget(SuggestKind::Past, false) == sc::Forget::Search,
              "forget: pages and past searches");
        CHECK(!sc::refusal(sc::Forget::Visit) && !sc::refusal(sc::Forget::Search), "forget: both may be removed");
        CHECK(std::string(sc::refusal(sc::may_forget(SuggestKind::Bookmark, false))) == "This is a bookmark. Delete it in Bookmarks.",
              "forget: not a bookmark");
        CHECK(std::string(sc::refusal(sc::may_forget(SuggestKind::Page, true))) == "This tab is open. Close it first.",
              "forget: not an open tab");
        CHECK(std::string(sc::refusal(sc::may_forget(SuggestKind::Recommended, false))) ==
                  "This is only a suggestion. It is not stored.",
              "forget: not a suggestion");
        const std::vector<std::string> history = {
            "https://duckduckgo.com/?q=rust+tips", "https://a.org/x",       "https://www.bing.com/search?q=Rust%20Tips",
            "http://www.a.org/x/",                 "https://a.org/xy",      "https://duckduckgo.com/?q=rust",
            "https://duckduckgo.com/?q=rust+tips", "https://a.org/x?q=rust+tips"};
        const auto search = sc::visits_to_forget(history, sc::Forget::Search, "Rust Tips");
        CHECK(search == std::vector<std::string>({history[0], history[2]}), "forget: all visits of one past search, each once");
        const auto page = sc::visits_to_forget(history, sc::Forget::Visit, "https://a.org/x");
        CHECK(page == std::vector<std::string>({"https://a.org/x", "http://www.a.org/x/"}), "forget: every spelling of the page");
        CHECK(sc::visits_to_forget(history, sc::Forget::Bookmark, "https://a.org/x").empty() &&
                  sc::visits_to_forget(history, sc::Forget::Search, "").empty(),
              "forget: nothing for other rows");
    }
    // Two windows: what is forgotten is gone from the file at once, also what only the other window visited.
    {
        const fs::path dir = test_tmp_path("perow-n2-05b");
        fs::create_directories(dir / "saved");
        { std::ofstream(dir / "config.ini") << "history_keep=max\n"; }
        const std::string saved = (dir / "saved").string();
        horeyeus::PrivacyManager one, two;
        one.init_directories(saved);
        two.init_directories(saved);
        one.record_history("https://a.org/x");
        one.record_history("https://keep.example/");
        two.record_history("http://www.a.org/x/");
        const auto known = sc::known_visits(one.history(), one.saved_dir());
        const auto urls = sc::visits_to_forget(known, sc::Forget::Visit, "https://a.org/x");
        CHECK(urls.size() == 2, "two windows: the other spelling is found in the file");
        CHECK(one.remove_history_entries({urls.begin(), urls.end()}), "two windows: removed");
        CHECK(horeyeus::history_keep::read(one.saved_dir()).size() == 1, "two windows: gone from the file at once");
        two.record_history("https://later.example/");
        const auto file = horeyeus::history_keep::read(one.saved_dir());
        CHECK(file.size() == 2 && file[0].url == "https://keep.example/" && file[1].url == "https://later.example/",
              "two windows: the other one does not bring it back");
        one.shutdown_and_delete_cache();
        two.shutdown_and_delete_cache();
    }
    // Many addresses at once: one pass, one write, and nothing happens when the write fails.
    {
        const fs::path dir = test_tmp_path("perow-n2-05b-many");
        const fs::path saved = dir / "saved";
        fs::create_directories(saved);
        { std::ofstream(dir / "config.ini") << "history_keep=max\n"; }
        const auto address = [](int i) { return "https://site" + std::to_string(i % 40) + ".example/page-" + std::to_string(i); };
        std::vector<horeyeus::history_keep::Entry> seed;
        for (int i = 0; i < 5000; ++i) seed.push_back({address(i), 1700000000 + i});
        horeyeus::history_keep::rewrite(saved, [&](std::vector<horeyeus::history_keep::Entry>) { return seed; });
        horeyeus::PrivacyManager pm;
        pm.init_directories(saved.string());
        CHECK(pm.history().size() == 5000, "many: the history is loaded");
        std::set<std::string> gone;
        for (int i = 0; i < 5000; i += 10) gone.insert(address(i));
        std::vector<std::string> left;
        std::vector<int64_t> left_times;
        for (int i = 0; i < 5000; ++i)
            if (i % 10 != 0) { left.push_back(address(i)); left_times.push_back(1700000000 + i); }
        const auto in_file = [&] {
            std::vector<std::string> urls;
            for (const auto& e : horeyeus::history_keep::read(saved)) urls.push_back(e.url);
            return urls;
        };
        const auto before = in_file();

        // A folder with something in it, where the new file would be written, makes the write fail.
        fs::create_directories(saved / "history.txt.tmp" / "in-the-way");
        CHECK(!pm.remove_history_entries(gone), "many: a failed write is told");
        CHECK(pm.history().size() == 5000 && in_file() == before, "many: then nothing is removed, here or in the file");
        fs::remove_all(saved / "history.txt.tmp");

        CHECK(pm.remove_history_entries({}) && pm.history().size() == 5000 && in_file() == before, "many: an empty list");
        CHECK(pm.remove_history_entries({"https://never.example/"}) && pm.history().size() == 5000 && in_file() == before,
              "many: an unknown address");
        const auto start = std::chrono::steady_clock::now();
        const bool done = pm.remove_history_entries(gone);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::cout << "  (500 of 5000 history entries removed in " << ms << " ms)\n";
        CHECK(done && gone.size() == 500, "many: 500 of 5000 removed");
        CHECK(pm.history() == left && pm.history_times() == left_times, "many: the others stay, in their order, with their times");
        CHECK(in_file() == left, "many: the file holds the same");
        pm.shutdown_and_delete_cache();
    }
    return 0;
}
