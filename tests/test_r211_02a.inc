// Tests of item r211_02a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
// The list under the download button (downloads_panel.hpp) and its setting. The widget header is included so that it
// compiles here; nothing of it is called.
#include "../src/changed_settings.hpp"
#include "../src/downloads_panel_api.hpp"
#if defined(__linux__) && !defined(__APPLE__)
#include "../src/gtk_downloads_panel_api.hpp"
#endif

static horeyeus::DownloadItemInfo r211_02a_item(uint64_t id, const std::string& name, const std::string& status,
                                                double progress = 0.0, uint64_t bytes = 0) {
    horeyeus::DownloadItemInfo d;
    d.id = id;
    d.filename = name;
    d.dest_path = "/downloads/" + name;
    d.url = "https://www.example.org/" + std::to_string(id);
    d.status = status;
    d.progress = progress;
    d.bytes = bytes;
    return d;
}

// "Open=download-open:3 | Show in folder=download-show:3"
static std::string r211_02a_buttons(const horeyeus::downloads_panel::Row& r) {
    std::string out;
    for (const auto& b : r.buttons) out += (out.empty() ? "" : " | ") + b.label + "=" + b.message;
    return out;
}

static horeyeus::downloads_panel::Row r211_02a_row(const horeyeus::DownloadItemInfo& d,
                                                   const horeyeus::DownloadLiveMap* live = nullptr) {
    const auto rows = horeyeus::downloads_panel::rows({d}, live);
    return rows.size() == 1 ? rows[0] : horeyeus::downloads_panel::Row{};
}

static int run_r211_02a_tests() {
    namespace dp = horeyeus::downloads_panel;
    namespace fs = std::filesystem;
    using horeyeus::DownloadItemInfo;

    // ---- which rows, in which order ----
    {
        CHECK(dp::rows({}, nullptr).empty(), "02a: no downloads, no rows");
        std::vector<DownloadItemInfo> list;
        for (uint64_t i = 1; i <= 5; ++i) list.push_back(r211_02a_item(i, "f.pdf", "completed", 1.0, 10));
        auto rows = dp::rows(list, nullptr);
        CHECK(rows.size() == 5 && rows.front().id == "5" && rows.back().id == "1", "02a: five downloads, newest first");
        list.push_back(r211_02a_item(6, "f.pdf", "completed", 1.0, 10));
        rows = dp::rows(list, nullptr);
        CHECK(rows.size() == 5 && rows.front().id == "6" && rows.back().id == "2", "02a: of six the newest five");
        list[0].status = "downloading";
        rows = dp::rows(list, nullptr);
        CHECK(rows.size() == 5 && rows.front().id == "1" && rows[1].id == "6" && rows.back().id == "3",
              "02a: with more than five, an old running one comes before the finished ones");
        list[0].status = "paused";
        CHECK(dp::rows(list, nullptr).front().id == "1", "02a: a held one does not drop out of the list");
        for (auto& d : list) d.status = "downloading";
        rows = dp::rows(list, nullptr);
        CHECK(rows.size() == 5 && rows.front().id == "6" && rows.back().id == "2", "02a: six running, the newest five");
        CHECK(dp::rows(list, nullptr, 2).size() == 2, "02a: max is kept");
    }

    // ---- what a row says and offers ----
    {
        horeyeus::DownloadLiveMap live;
        live[1] = {2000, 100.0, true, true};
        auto d = r211_02a_item(1, "big.bin", "downloading", 0.25, 500);
        auto r = r211_02a_row(d, &live);
        CHECK(r.running && r.percent == 25 && r.name == "big.bin", "02a: a running row with its percent");
        CHECK(r.line == horeyeus::download_rows::second_line(d, &live[1]), "02a: the second line of the page");
        CHECK(r211_02a_buttons(r) == "Pause=download-pause:1 | Cancel=dl_cancel:1", "02a: running, the server allows a pause");
        live[1].pausable = false;
        CHECK(r211_02a_buttons(r211_02a_row(d, &live)) == "Cancel=dl_cancel:1", "02a: running without pause");

        d.status = "paused";
        r = r211_02a_row(d, &live);
        CHECK(!r.running && r.percent == 25 && !dp::is_finished(r), "02a: a held row keeps its bar and is not finished");
        CHECK(r211_02a_buttons(r) == "Resume=download-resume:1 | Cancel=dl_cancel:1", "02a: held");
        CHECK(r.line.rfind("Paused, ", 0) == 0, "02a: held says its state and amount");
        live[1].resumable = false;
        CHECK(r211_02a_buttons(r211_02a_row(d, &live)) == "Start again=download-retry:1 | Remove=dl_cancel:1",
              "02a: held without resume, as on the page");
        d.status = "stopped";
        d.bytes = 0;
        r = r211_02a_row(d);
        CHECK(r.percent == dp::kHeldUnknown && !dp::is_finished(r), "02a: the part is gone: no bar, still not finished");

        d = r211_02a_item(2, "a.zip", "failed: Network error", 0.5, 10);
        r = r211_02a_row(d);
        CHECK(r.percent == -1 && !r.running && dp::is_finished(r), "02a: failed has no bar");
        CHECK(r211_02a_buttons(r) == "Try again=download-retry:2", "02a: failed");
        CHECK(r.line == "Failed: Network error. From example.org", "02a: reason and site");

        d.status = "canceled";
        r = r211_02a_row(d);
        CHECK(r.buttons.empty() && dp::is_finished(r) && r.line.rfind("Cancelled", 0) == 0, "02a: cancelled has no button");

        d = r211_02a_item(3, "doc.pdf", "completed", 1.0, 4096);
        r = r211_02a_row(d);
        CHECK(r211_02a_buttons(r) == "Open=download-open:3 | Show in folder=download-show:3" && !r.warn && r.percent == -1,
              "02a: finished");
        d = r211_02a_item(4, "tool.py", "completed", 1.0, 40);
        r = r211_02a_row(d);
        CHECK(r.warn && r211_02a_buttons(r) == "Open=download-open:4 | Show in folder=download-show:4",
              "02a: a file that can run is asked about");
        d = r211_02a_item(5, "setup.sh", "completed", 1.0, 40);
        CHECK(r211_02a_buttons(r211_02a_row(d)) == "Show in folder=download-show:5", "02a: a program is not opened");
        d = r211_02a_item(6, "a.zip", "finishing", 1.0, 40);
        r = r211_02a_row(d);
        CHECK(r.running && r.percent == 100 && r211_02a_buttons(r) == "Cancel=", "02a: finishing cannot be cancelled");
        d = r211_02a_item(7, "x", "downloading", 0.0, 300);
        r = r211_02a_row(d);
        CHECK(r.running && r.percent == -1, "02a: unknown size, no percent");
    }

    // ---- names and lines from websites ----
    {
        const std::string name = "<b>&amp;\"x\"</b>" + std::string(280, 'n') + ".tar.gz";
        CHECK(r211_02a_row(r211_02a_item(1, name, "completed", 1.0, 1)).name == name, "02a: markup and 300 characters stay text");
        const std::string cut = dp::label_text(std::string(2000, 'a') + ".pdf");
        CHECK(cut.size() <= dp::kMaxText && cut.size() > 500 && cut.compare(cut.size() - 4, 4, ".pdf") == 0,
              "02a: a very long name is cut in the middle");
        std::string wide;
        for (int i = 0; i < 400; ++i) wide += "\xD0\x96";
        const std::string short_wide = dp::label_text(wide, 101);
        CHECK(short_wide.size() <= 101 && dp::label_text(short_wide) == short_wide, "02a: never cut inside a letter");
        CHECK(dp::label_text("a\nb\x01") == "a b " && dp::label_text("a\xff") == "a\xEF\xBF\xBD", "02a: one line of UTF-8");
    }

    // ---- "Clear finished" ----
    {
        std::vector<DownloadItemInfo> list{r211_02a_item(1, "a", "downloading")};
        CHECK(!dp::can_clear(dp::rows(list, nullptr)), "02a: nothing finished");
        list.push_back(r211_02a_item(2, "b", "completed", 1.0, 1));
        CHECK(dp::can_clear(dp::rows(list, nullptr)), "02a: one finished");
        std::vector<DownloadItemInfo> busy;
        for (int i = 1; i <= 6; ++i) busy.push_back(r211_02a_item(i, "r" + std::to_string(i), "downloading"));
        CHECK(!dp::can_clear(dp::rows(busy, nullptr)), "02a: a full list with nothing finished anywhere");
        busy.insert(busy.begin(), r211_02a_item(7, "old", "completed", 1.0, 1));
        const auto shown = dp::rows(busy, nullptr);
        CHECK(shown.size() == 5 && std::none_of(shown.begin(), shown.end(), dp::is_finished) && dp::can_clear(shown),
              "02a: finished ones behind a full list of running ones can be cleared");
        busy.erase(busy.begin());
        CHECK(!dp::can_clear(dp::rows(busy, nullptr)), "02a: cleared: the button goes grey");
    }

    // ---- when it opens by itself ----
    {
        dp::When w;
        CHECK(dp::may_open_itself(w), "02a: opens by itself");
        for (bool dp::When::*flag : {&dp::When::app_window, &dp::When::full_screen, &dp::When::page_in_front, &dp::When::other_popover}) {
            dp::When no;
            no.*flag = true;
            CHECK(!dp::may_open_itself(no), "02a: not in this case");
        }
        w.setting = false;
        CHECK(!dp::may_open_itself(w), "02a: not when switched off");
    }

    // ---- the setting ----
    {
        const fs::path dir = test_tmp_path("r211-02a-settings");
        fs::create_directories(dir);
        std::error_code ec;
        const fs::path ini = horeyeus::UserConfig().config_path();
        const fs::path keep = dir / "config.before";
        const bool had = fs::copy_file(ini, keep, ec);
        fs::remove(ini, ec);
        horeyeus::keybinds::Keymap keys;
        horeyeus::site_modes::Rules rules;
        horeyeus::UserConfig s;
        CHECK(s.downloads_popup, "02a: the list is on by default");
        auto r = horeyeus::port::apply_setting("cfg_downloads_popup:0", s, keys, rules, dir.string());
        horeyeus::UserConfig off;
        off.load();
        CHECK(r.handled && !off.downloads_popup, "02a: the message switches it off and saves");
        r = horeyeus::port::apply_setting("cfg_downloads_popup:1", s, keys, rules, dir.string());
        horeyeus::UserConfig on;
        on.downloads_popup = false;
        on.load();
        CHECK(r.handled && on.downloads_popup, "02a: and on again");
        if (had) fs::copy_file(keep, ini, fs::copy_options::overwrite_existing, ec);
        else fs::remove(ini, ec);
        fs::remove_all(dir, ec);
        CHECK(horeyeus::page_messages::find("cfg_downloads_popup:") != nullptr, "02a: the message is on the list");
    }
    return 0;
}
