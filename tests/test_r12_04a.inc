// Workspaces (src/workspaces.hpp): names, colours, the current and previous one, saving by tab position, and the
// session file's larger limit. Included by tests/test_unit_3.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/port_common.hpp"
#include "../src/workspaces.hpp"

static int run_r12_04a_tests() {
    namespace ws = horeyeus::workspaces;
    using ws::Workspaces;

    // ---- names ----
    CHECK(ws::clean_name("  a\nb\tc\x01 ") == "a b c", "workspaces: control characters become spaces and ends are trimmed");
    CHECK(ws::clean_name("<b>x</b>") == "<b>x</b>", "workspaces: markup stays as typed");
    CHECK(ws::clean_name("a\xff\xc0\xaf\xed\xa0\x80\xe2\x82z") == "az", "workspaces: invalid UTF-8 is dropped");
    CHECK(ws::clean_name("a\xc2\x85" "b\xe2\x80\xa8" "c") == "a b c", "workspaces: other line breaks become spaces");
    std::string euro40;
    for (int i = 0; i < 40; ++i) euro40 += "\xe2\x82\xac";
    CHECK(ws::clean_name(euro40 + "x") == euro40 && ws::clean_name("   " + euro40) == euro40, "workspaces: 40 characters, not bytes");
    CHECK(ws::clean_name(" \n ").empty(), "workspaces: only blanks is empty");

    // ---- default, add, rename, colours, numbers ----
    {
        Workspaces w;
        CHECK(w.count() == 1 && w.current() == 1 && w.list()[0].id == 1 && w.list()[0].name.empty() && w.list()[0].colour == 0,
              "workspaces: one Main to start with");
        CHECK(!w.remove(1) && w.previous(1) == 0 && w.neighbour(1) == 1, "workspaces: the last one stays");
        CHECK(w.next_number() == 2, "workspaces: first number is 2");
        const int b = w.add("Workspace 2");
        CHECK(b == 2 && w.current() == 1 && w.find(b)->colour == 1 && w.next_number() == 3, "workspaces: add");
        CHECK(!w.rename(b, " \n") && w.find(b)->name == "Workspace 2" && !w.rename(99, "x"), "workspaces: empty rename is refused");
        CHECK(w.rename(b, "Trip\n7") && w.find(b)->name == "Trip 7" && w.next_number() == 2, "workspaces: rename is cleaned");
        CHECK(w.set_colour(b, 9) && w.find(b)->colour == 0 && w.set_colour(b, 4) && !w.set_colour(99, 1), "workspaces: colours");
        CHECK(w.find(w.add("c"))->colour == 1 && w.find(w.add("d"))->colour == 2 && w.find(w.add("e"))->colour == 3 &&
                  w.find(w.add("f"))->colour == 0,
              "workspaces: first unused colour, then the least used");
        while (w.can_add()) w.add("more");
        CHECK(w.count() == ws::kMax && w.add("no") == 0, "workspaces: at most twelve");
        CHECK(w.remove(12) && w.add("new") == 13, "workspaces: ids are never reused");
        CHECK(!w.remove(99) && w.find(99) == nullptr && w.index_of(99) == w.count(), "workspaces: unknown ids");
    }

    // ---- tabs, current, previous, neighbour, rank, remove and put back ----
    {
        Workspaces w;
        const int b = w.add("b"), c = w.add("c");
        CHECK(w.of(50) == 1, "workspaces: an unknown tab is in the current one");
        w.assign(10, 1);
        w.assign(20, b);
        w.assign(21, 99);
        CHECK(w.of(20) == b && w.tabs(b) == 1 && w.of(21) == 1 && w.tabs(1) == 1, "workspaces: assign");
        w.set_selected(b, 20);
        w.forget(20);
        CHECK(w.tabs(b) == 0 && w.find(b)->selected == 0, "workspaces: forget also clears the selection");
        w.assign(20, b);
        w.set_current(b);
        w.set_current(c);
        w.set_current(1);
        CHECK(w.find(1)->used > w.find(c)->used && w.find(c)->used > w.find(b)->used, "workspaces: used grows");
        CHECK(w.previous(1) == b, "workspaces: previous prefers one with tabs");
        w.forget(20);
        CHECK(w.previous(1) == c, "workspaces: else the one used last");
        CHECK(w.neighbour(1) == b && w.neighbour(-1) == c && w.neighbour(3) == 1 && w.neighbour(-4) == c, "workspaces: neighbour wraps");
        CHECK(w.rank(1) == 0 && w.rank(b) == 2 && w.rank(c) == 3, "workspaces: rank");
        const ws::Workspace gone = *w.find(b);
        CHECK(w.remove(b) && w.count() == 2 && w.current() == 1, "workspaces: remove another one");
        CHECK(w.put_back(gone, 1) && w.index_of(b) == 1 && w.find(b)->name == "b" && !w.put_back(gone, 1), "workspaces: put back");
        w.assign(30, c);
        w.set_current(c);
        CHECK(w.remove(c) && w.current() == 1 && w.of(30) == 1 && w.tabs(1) == 2, "workspaces: removing the current one goes back");
    }
    CHECK(ws::tab_to_select({5, 6, 7}, 7) == 2 && ws::tab_to_select({5, 6}, 9) == 0 && ws::tab_to_select({}, 1) == 0,
          "workspaces: tab to select");

    // ---- save and restore by position ----
    Workspaces full;
    full.rename(1, "<b>");
    full.add("line\nbreak");
    full.add(euro40);
    while (full.can_add()) full.add("w");
    full.assign(1, 2);
    full.assign(2, 3);
    full.assign(3, 1);
    full.assign(4, 2);  // a private tab: not in the order
    full.set_selected(2, 1);
    full.set_selected(1, 4);
    full.set_current(3);
    const std::vector<uint64_t> order = {3, 1, 2};  // pinned first
    const std::string text = full.serialize_by_position(order);
    {
        const Workspaces r = Workspaces::parse_by_position(text, {30, 10, 20});
        CHECK(r.count() == ws::kMax && r.current() == 3 && r.list()[0].name == "<b>" && r.list()[1].name == "line break" &&
                  r.list()[2].name == euro40 && r.tabs(12) == 0,
              "workspaces: round trip keeps names, empty ones and the current one");
        CHECK(r.of(30) == 1 && r.of(10) == 2 && r.of(20) == 3 && r.tabs(2) == 1 && r.find(2)->selected == 10 && r.find(1)->selected == 0,
              "workspaces: round trip keeps tabs and selection by position");
        CHECK(r.serialize_by_position({30, 10, 20}) == text, "workspaces: same text again");
        const Workspaces part = Workspaces::parse_by_position(text, {30, 0, 20});
        CHECK(part.count() == ws::kMax && part.tabs(2) == 0 && part.find(2)->selected == 0, "workspaces: a tab that did not open");
    }

    // ---- damage ----
    const auto is_default = [](const Workspaces& w) {
        return w.count() == 1 && w.current() == 1 && w.list()[0].name.empty() && w.tabs(1) == 2;
    };
    {
        const std::vector<uint64_t> two = {7, 8};
        CHECK(is_default(Workspaces::parse_by_position("WS1\n2\n1\n- 0 -1\n0\n0 0\n0 0\n", two)), "workspaces: duplicate position");
        CHECK(is_default(Workspaces::parse_by_position("WS1\n2\n1\n- 0 -1\n0\n0 0\n", two)), "workspaces: missing position");
        CHECK(is_default(Workspaces::parse_by_position("WS1\n2\n1\n- 0 -1\n0\n0 0\n1 1\n", two)), "workspaces: unknown index");
        CHECK(is_default(Workspaces::parse_by_position("WS1\n3\n1\n- 0 -1\n0\n0 0\n1 0\n2 0\n", two)), "workspaces: wrong count");
        CHECK(is_default(Workspaces::parse_by_position("WS1\n2\n13\n", two)), "workspaces: more than twelve");
        CHECK(is_default(Workspaces::parse_by_position(std::string(300000, 'x'), two)), "workspaces: too long");
        const Workspaces odd = Workspaces::parse_by_position("WS1\n2\n1\n410a42 77 -1\n0\n1 0\n0 0\n", two);
        CHECK(odd.list()[0].colour == 0 && odd.list()[0].name == "A B", "workspaces: unknown colour is 0, name is cleaned");
    }
    for (size_t len = 0; len < text.size(); ++len) {
        const Workspaces r = Workspaces::parse_by_position(text.substr(0, len), {30, 10, 20});
        CHECK(r.count() == 1 && r.tabs(1) == 3, "workspaces: a cut file gives the default");
    }
    {
        uint32_t seed = 12345;
        const auto next = [&seed] { seed = seed * 1103515245u + 12345u; return seed >> 16; };
        for (int round = 0; round < 3000; ++round) {
            std::string junk = round % 2 ? text : std::string(next() % 200, '\0');
            for (size_t k = 0, n = 1 + next() % 8; k < n && !junk.empty(); ++k) junk[next() % junk.size()] = static_cast<char>(next());
            const Workspaces r = Workspaces::parse_by_position(junk, {30, 10, 20});
            CHECK(r.count() >= 1 && r.count() <= ws::kMax && r.find(r.current()), "workspaces: damaged bytes stay in bounds");
        }
    }

    // ---- the session file holds 200 tabs ----
    {
        namespace port = horeyeus::port;
        const fs::path root = fs::path(horeyeus::platform::temp_root_dir()) / "perow-r12-04a";
        fs::create_directories(root);
        horeyeus::UserConfig c;
        c.restore_tabs = true;
        c.tor_whole_browser = false;
        std::vector<port::SavedTab> many;
        for (int i = 0; i < 205; ++i) many.push_back({"https://a.example/" + std::to_string(i), false, "T"});
        port::save_open_session(c, many, root.string());
        auto tabs = port::load_open_session(c, root.string());
        CHECK(horeyeus::uitabs::kSessionTabCap == 200 && tabs.size() == 200 && tabs.front().url == many.front().url &&
                  tabs.back().url == many[199].url,
              "workspaces: 200 tabs round-trip through the session file");
        std::ofstream(port::open_tabs_path(root.string()), std::ios::binary | std::ios::trunc) << "https://old.example/1\nhttps://old.example/2\n";
        tabs = port::load_open_session(c, root.string());
        CHECK(tabs.size() == 2 && tabs[0].url == "https://old.example/1" && !tabs[1].pinned && tabs[1].title.empty(),
              "workspaces: an old session file loads unchanged");
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    return 0;
}
