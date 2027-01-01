// Tests of the Windows menu's scrolling, the HTTP offer after a failed load, and what "Where is it?" and "What is new"
// say per system. Included by tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/help_page.hpp"
#include "../src/menu_scroll.hpp"
#include "../src/whats_new.hpp"
#include "../src/page_settings.hpp"

static int run_w10_tests() {
    // ---- a menu taller than its window ----
    namespace ms = horeyeus::menu_scroll;
    {
        ms::View v;
        v.set(300, 400, 20);
        CHECK(v.offset == 0 && !v.more_above() && !v.more_below() && v.band_at(5) == 0 && v.band_at(395) == 0 && !v.by(50),
              "w10: a menu that fits neither scrolls nor shows a strip");
        v.set(1000, 400, 20);
        CHECK(!v.more_above() && v.more_below() && v.band_at(5) == 0 && v.band_at(390) == 1, "w10: more below at the start");
        CHECK(!v.reveal(50, 80), "w10: a row in view does not move the menu");
        CHECK(v.reveal(390, 420) && v.offset == 40, "w10: a row below comes clear of the lower strip");
        CHECK(v.reveal(970, 1000) && v.offset == 600 && !v.more_below() && v.band_at(5) == -1, "w10: the last row goes to the end");
        CHECK(v.reveal(600, 630) && v.offset == 580, "w10: a row above comes clear of the upper strip");
        CHECK(v.reveal(36, 66) && v.offset == 0, "w10: a row of the first screen goes to the start");
        CHECK(v.by(5000) && v.offset == 600 && v.by(-5000) && v.offset == 0, "w10: the ends hold");
        v.by(600);
        v.set(1000, 700, 20);
        CHECK(v.offset == 300, "w10: a taller window takes the offset back");

        const std::vector<ms::Row> rows = {{0, 0, false}, {0, 28, true}, {0, 58, true}, {1, 0, false}, {1, 28, true}, {1, 200, true}};
        CHECK(ms::step(rows, -1, ms::Key::Down) == 1 && ms::step(rows, -1, ms::Key::Up) == 5, "w10: the first arrow key");
        CHECK(ms::step(rows, 2, ms::Key::Down) == 4 && ms::step(rows, 4, ms::Key::Up) == 2, "w10: headings are passed over");
        CHECK(ms::step(rows, 5, ms::Key::Down) == 1 && ms::step(rows, 1, ms::Key::Up) == 5, "w10: around the ends");
        CHECK(ms::step(rows, 4, ms::Key::Home) == 1 && ms::step(rows, 1, ms::Key::End) == 5, "w10: Home and End");
        CHECK(ms::step(rows, 2, ms::Key::Right) == 4 && ms::step(rows, 5, ms::Key::Left) == 2 && ms::step(rows, 4, ms::Key::Right) == 4,
              "w10: the other column, the row nearest in height");
        CHECK(ms::step({}, -1, ms::Key::Down) == -1 && ms::step({{0, 0, false}}, 0, ms::Key::End) == -1, "w10: nothing to choose");
    }

    // ---- HTTP is offered for a connection that was never made, not after TLS ----
    {
        namespace ws = horeyeus::page_settings;
        CHECK(ws::never_connected("\"This site can\\u2019t be reached\\nERR_CONNECTION_REFUSED\"") &&
                  ws::never_connected("ERR_CONNECTION_TIMED_OUT") && ws::never_connected("ERR_ADDRESS_UNREACHABLE"),
              "w10: refused, timed out, unreachable");
        CHECK(!ws::never_connected("ERR_SSL_PROTOCOL_ERROR") && !ws::never_connected("ERR_CERT_AUTHORITY_INVALID") &&
                  !ws::never_connected("ERR_SSL_VERSION_OR_CIPHER_MISMATCH"),
              "w10: no offer after a TLS error");
        CHECK(!ws::never_connected("") && !ws::never_connected("null") && !ws::never_connected("ERR_EMPTY_RESPONSE") &&
                  !ws::never_connected("ERR_CONNECTION_CLOSED"),
              "w10: in doubt, no offer");
    }

    // ---- "What is new" on a system that lacks a part of the release ----
    {
        namespace wn = horeyeus::whats_new;
        CHECK(wn::without_entries("New\n- A: one.\n- B: two.\nFixed\n- C: three.\n", {"A", "C"}) == "New\n- B: two.\nFixed\n",
              "w10: entries are left out by title");
        CHECK(wn::parse_notes("New\n- B: two.\nFixed\n").size() == 1, "w10: a group left empty is not shown");
        const std::string all = horeyeus::kReleaseNotes;
        for (const std::string& title : wn::missing_on_windows())
            CHECK(wn::without_entries(all, {title}) != wn::without_entries(all, {}) || std::string(horeyeus::kBetaRelease) != "2.11.0-1",
                  "w10: the left out title is one of the notes: " + title);
#if defined(__APPLE__)
        CHECK(wn::notes_here() == wn::notes_for_mac(all), "w10: macOS is promised only what it has");
#elif !defined(_WIN32)
        CHECK(wn::notes_here() == all, "w10: nothing is left out here");
#else
        CHECK(wn::notes_here().find("A clearer address bar") == std::string::npos &&
                  wn::notes_here().find("- Side panel:") != std::string::npos,
              "w10: Windows is promised only what it has");
#endif
    }

    // ---- "Where is it?" ----
    {
        const auto row = [](const std::string& ours) -> const horeyeus::help_page::Entry* {
            for (const auto& e : horeyeus::help_page::entries())
                if (ours == e.ours) return &e;
            return nullptr;
        };
        CHECK(row("Isolated tab") && row("Downloads"), "w10: rows of every build");
#if defined(__linux__) || defined(_WIN32)
        for (const char* name : {"Tab groups", "Search open tabs", "Tor tab", "Tools for the selected text", "View page source",
                                 "Page info", "Side panel", "Reading list", "Site settings", "Cookies", "Passwords",
                                 "Sign in with a saved password", "Import from another browser", "Profiles", "Website apps", "Feeds",
                                 "Pause a download", "Select pages in History", "User scripts", "Reading aids for websites",
                                 "Reading line", "Preview a link"}) {
            CHECK(row(name) != nullptr, std::string("w10: Linux and Windows have the row ") + name);
        }
        CHECK(!row("Profiles, people, guest window, containers"), "w10: no second row about profiles");
#endif
#if defined(_WIN32)
        for (const char* name : {"Reload by itself", "Remove from suggestions", "Search one place only", "Search with another engine",
                                 "Tags"}) {
            CHECK(!row(name), std::string("w10: not offered on Windows: ") + name);
        }
        CHECK(std::string(row("Page info")->text).find("Click") == std::string::npos, "w10: no click that does nothing");
#endif
    }
    return 0;
}
