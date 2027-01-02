// "Your devices": the config keys, the messages of the page, the ways to it and the section of "All open tabs".
// Included by tests/test_unit_4.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/did_you_mean.hpp"
#include "../src/help_page.hpp"
#include "../src/tabs_page.hpp"

static int run_r12_02b_tests() {
    using horeyeus::UserConfig;
    namespace hp = horeyeus::help_page;
    namespace tp = horeyeus::tabs_page;
    auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };

    // ---- the keys: defaults, written, read, refused ----
    {
        const UserConfig fresh;
        CHECK(fresh.sync_bookmarks && fresh.sync_tabs && !fresh.sync_settings && fresh.sync_auto, "r12-02b: defaults");
        const std::string text = fresh.export_config_text();
        CHECK(has(text, "sync_bookmarks=1\n") && has(text, "sync_tabs=1\n") && has(text, "sync_settings=0\n") &&
                  has(text, "sync_auto=1\n"), "r12-02b: written");
        UserConfig other;
        other.import_config_text("sync_bookmarks=0\nsync_tabs=0\nsync_settings=1\nsync_auto=0\n");
        CHECK(!other.sync_bookmarks && !other.sync_tabs && other.sync_settings && !other.sync_auto, "r12-02b: read");
        other.import_config_text("sync_settings=maybe\nsync_auto=2\n");
        CHECK(!other.sync_settings && !other.sync_auto, "r12-02b: anything else is off");
    }

    // ---- the messages of the page ----
    {
        for (const char* m : {"sync-show", "sync-join:{}", "sync-cancel", "sync-now", "sync-remove:a", "sync-name:{}",
                              "sync-what:tabs=0", "sync-answer:later", "sync-here"}) {
            bool known = false;
            for (const auto& e : horeyeus::page_messages::all()) {
                const std::string name = e.name;
                known = known || (e.ports == horeyeus::page_messages::kLinux &&
                                  (name.back() == ':' ? std::string(m).rfind(name, 0) == 0 : name == m));
            }
            CHECK(known, std::string("r12-02b: message known: ") + m);
        }
        bool live = false;
        for (const auto& p : horeyeus::page_actions::live_page_messages()) live = live || p == "sync-";
        CHECK(live, "r12-02b: the page changes in place");
    }

    // ---- the ways in ----
    {
        bool listed = false;
        for (const auto& p : horeyeus::internal_pages()) listed = listed || std::string(p.host) == "devices";
        const hp::Entry* row = nullptr;
        for (const auto& e : hp::entries())
            if (std::string(e.theirs) == "Sync, Chrome sync, Firefox account") row = &e;
        CHECK(row != nullptr, "r12-02b: the help row");
#if defined(__linux__)
        CHECK(listed, "r12-02b: the page is listed");
        CHECK(row && std::string(row->ours) == "Your devices" && std::string(row->href) == "perow://devices/" &&
                  std::string(row->group) != hp::kMissing, "r12-02b: a normal help row");
        for (const char* u : {"perow://device/", "perow://sync/", "perow://your-devices/"}) {
            const auto got = horeyeus::suggest_internal(u);
            CHECK(!got.empty() && std::string(got[0]->host) == "devices", std::string("r12-02b: offered for ") + u);
        }
#else
        CHECK(!listed, "r12-02b: no page here");
        CHECK(row && std::string(row->ours) == "Export and import", "r12-02b: still missing here");
#endif
        CHECK(tp::page_name("perow://devices/") == "Your devices", "r12-02b: the name of the page");
    }

    // ---- "All open tabs" with and without the section ----
    {
        const std::string plain = tp::tabs_page_html({});
        const std::string card = "<section class=\"card\" id=\"far\"><div data-other data-url=\"https://a.example/\">A</div></section>";
        const std::string page = tp::tabs_page_html({}, nullptr, card);
        CHECK(!has(plain, "id=\"far\"") && has(page, "Clear search</a></div></section>" + card), "r12-02b: after the list");
        CHECK(has(plain, "id=\"tb-search\" hidden") && !has(page, "id=\"tb-search\" hidden"),
              "r12-02b: the search stays for the other devices");
        CHECK(has(page, "querySelectorAll('[data-other]')"), "r12-02b: the search filters them");
    }
    return 0;
}
