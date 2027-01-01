// Tests of what the side panel and the downloads list take from the browser on every port. Included by
// tests/test_unit_6.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/page_messages.hpp"
#include "../src/side_panel_data.hpp"
#include "../src/download_panel_rows.hpp"

static int run_w06_tests() {
    namespace sp = horeyeus::side_panel;
    std::error_code ec;
    const fs::path dir = test_tmp_path("horeyeus_test_w06");
    fs::create_directories(dir, ec);
    {
        horeyeus::BookmarkManager bookmarks;
        horeyeus::PrivacyManager privacy;
        horeyeus::ReadingList reading;
        reading.init(dir.string());
        auto title = [](const std::string&) { return std::string("T"); };
        reading.add("https://example.org/later", "Later", 1000);

        const auto rows = sp::rows_of("reading", bookmarks, privacy, reading, title);
        CHECK(rows.size() == 1 && rows[0].kind == "reading" && rows[0].url == "https://example.org/later" && rows[0].time == 1000,
              "w06: the reading list's rows");
        CHECK(sp::rows_of("downloads", bookmarks, privacy, reading, title).empty(), "w06: no rows for an unknown section");
        const std::string before = sp::list_stamp("reading", 5000, bookmarks, privacy, reading, 0);
        reading.add("https://example.org/more", "More", 2000);
        CHECK(sp::list_stamp("reading", 5000, bookmarks, privacy, reading, 0) != before, "w06: another list, another stamp");
        CHECK(sp::list_stamp("history", 5000, bookmarks, privacy, reading, 1) !=
                  sp::list_stamp("history", 5000, bookmarks, privacy, reading, 2),
              "w06: a title that came late changes the history stamp");
    }
    CHECK(sp::clamp_width(100) == 240 && sp::clamp_width(9000) == 480 && sp::clamp_width(300) == 300, "w06: the panel's width");
    horeyeus::UserConfig cfg;
    const std::string look = sp::look_key(cfg);
    cfg.ui_language = "de";
    CHECK(sp::look_key(cfg) != look, "w06: another language loads the page again");

    for (const char* name : {"side-list:", "side-open:", "side-read:", "side-remove:", "side-save-page", "side-close"}) {
        const auto* m = horeyeus::page_messages::find(name);
        CHECK(m && (m->ports & horeyeus::page_messages::kWindows), std::string("w06: handled on Windows: ") + name);
    }
    {
        std::vector<horeyeus::DownloadItemInfo> list(3);
        const char* names[] = {"setup.msi", "notes.txt", "macro.vbs"};
        for (size_t i = 0; i < list.size(); ++i) {
            list[i].id = i + 1;
            list[i].filename = names[i];
            list[i].dest_path = std::string("C:\\d\\") + names[i];
            list[i].status = "completed";
        }
        for (const auto& row : horeyeus::download_panel_rows::rows(list, nullptr)) {
            bool opens = false;
            for (const auto& b : row.buttons) opens = opens || b.message.rfind("download-open:", 0) == 0;
            CHECK(opens == (row.name == "notes.txt"), "w06: no Open for a file Windows can run: " + row.name);
        }
    }
    {
        namespace dr = horeyeus::download_panel_rows;
        for (const char* e : {".app", ".command", ".dmg", ".PKG", ".scpt"})
            CHECK(dr::mac_risky_download_extension(e), std::string("w06: macOS runs it: ") + e);
        CHECK(!dr::mac_risky_download_extension(".txt") && !dr::mac_risky_download_extension(""), "w06: a text file opens on macOS");
        CHECK(dr::risky_download_extension(".MSI") && dr::risky_download_extension(".command") && !dr::risky_download_extension(".pdf"),
              "w06: the common list");
    }
    const auto* popup = horeyeus::page_messages::find("cfg_downloads_popup:");
    CHECK(popup && (popup->ports & horeyeus::page_messages::kWindows), "w06: Windows takes the download list setting");
    fs::remove_all(dir, ec);
    return 0;
}
