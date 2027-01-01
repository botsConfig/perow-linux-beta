// Tests of item r211_04a. Included by tests/test_unit_2.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/playing_api.hpp"
#include "../src/video_tools.hpp"
#if defined(__linux__)
#include "../src/gtk_playing_api.hpp"  // the widgets are compiled here; they need a window to run
#include "../src/gtk_theme_css.hpp"
#endif

static int run_r211_04a_tests() {
    namespace pl = horeyeus::playing;
    namespace fs = std::filesystem;
    using horeyeus::UserConfig;
    const auto has = [](const std::string& s, const char* part) { return s.find(part) != std::string::npos; };

    // ---- what the page hands back ----
    {
        const pl::Info i = pl::parse_info(
            "{\"ok\":true,\"video\":true,\"paused\":true,\"ended\":false,\"foreign\":false,\"title\":\"Song\",\"artist\":\"Band\"}");
        CHECK(i.ok && i.video && i.paused && !i.ended && !i.foreign && i.title == "Song" && i.artist == "Band", "r211-04a: an answer is read");
        for (const char* bad : {"", "ok", "not json", "[true]", "\"ok\"", "{\"ok\":true", "{\"ok\":true}x"}) {
            const pl::Info n = pl::parse_info(bad);
            CHECK(!n.ok && !n.video && !n.paused && !n.foreign && n.title.empty(), std::string("r211-04a: not an answer: ") + bad);
        }
        const pl::Info wrong = pl::parse_info("{\"ok\":\"yes\",\"video\":1,\"paused\":\"true\",\"foreign\":[true],\"title\":7,\"artist\":{}}");
        CHECK(!wrong.ok && !wrong.video && !wrong.paused && !wrong.foreign && wrong.title.empty() && wrong.artist.empty(),
              "r211-04a: wrong types count as nothing");
        const pl::Info none = pl::parse_info("{\"ok\":false,\"video\":true,\"paused\":true,\"ended\":true,\"foreign\":true}");
        CHECK(!none.ok && !none.video && !none.paused && !none.ended && none.foreign, "r211-04a: without media only the frame is told");
        const pl::Info big = pl::parse_info("{\"ok\":true,\"title\":\"" + std::string(10000, 'a') + "\",\"artist\":\"" +
                                            std::string(10000, 'b') + "\"}");
        CHECK(big.ok && big.title == std::string(199, 'a') + "\xE2\x80\xA6" && big.artist == std::string(199, 'b') + "\xE2\x80\xA6",
              "r211-04a: 200 characters at most, the cut is shown");
        CHECK(!pl::parse_info("{\"ok\":true,\"title\":\"" + std::string(100000, 'a') + "\"}").ok, "r211-04a: an endless answer is dropped");
        const pl::Info odd = pl::parse_info("{\"ok\":true,\"title\":\"a\\u0007b\\nc\\td\\u202ee\"}");
        CHECK(odd.title == "ab c de", "r211-04a: no control or direction characters");
    }

    // ---- which tabs have a row ----
    {
        pl::Info playing;
        playing.ok = true;
        pl::Info paused = playing;
        paused.paused = true;
        pl::Info ended = paused;
        ended.ended = true;
        const pl::Info gone;
        pl::Info frame;
        frame.foreign = true;
        CHECK(!pl::listed({1000, 0, false}, playing, 2000), "r211-04a: 1 s of sound is not listed");
        CHECK(pl::listed({1000, 0, false}, playing, 3000), "r211-04a: 2 s of sound is listed");
        CHECK(!pl::listed({1000, 2000, false}, paused, 60000), "r211-04a: a short sound is never listed");
        CHECK(pl::listed({1000, 4000, false}, paused, 60000), "r211-04a: 3 s of sound, then paused, is listed");
        CHECK(!pl::listed({}, playing, 60000), "r211-04a: a page that was left has no row");
        CHECK(pl::listed({1000, 10000, true}, paused, 3600000), "r211-04a: a paused piece stays");
        CHECK(pl::listed({1000, 10000, true}, ended, 14000), "r211-04a: ended 4 s ago: still there");
        CHECK(!pl::listed({1000, 10000, true}, ended, 16000), "r211-04a: ended 6 s ago: gone");
        CHECK(pl::listed({1000, 10000, true}, gone, 14000) && !pl::listed({1000, 10000, true}, gone, 16000),
              "r211-04a: a removed piece goes the same way");
        CHECK(pl::listed({1000, 10000, true}, frame, 3600000), "r211-04a: a frame of another website stays");
        CHECK(pl::listed({1000, 0, true}, gone, 3600000), "r211-04a: sound keeps the row");
    }

    // ---- a paused tab is left alone ----
    {
        pl::Info playing;
        playing.ok = true;
        pl::Info paused = playing;
        paused.paused = true;
        pl::Info ended = paused;
        ended.ended = true;
        const pl::Info gone;
        pl::Info frame;
        frame.foreign = true;
        CHECK(!pl::ask_again({}, playing, 60000, true), "r211-04a: nothing heard, nothing to ask");
        CHECK(pl::ask_again({1000, 0, false}, gone, 1500, false) && pl::ask_again({1000, 0, true}, paused, 60000, false),
              "r211-04a: asked while sound is heard");
        CHECK(pl::ask_again({1000, 10000, true}, paused, 14000, false), "r211-04a: just paused: what follows is seen");
        CHECK(!pl::ask_again({1000, 10000, true}, paused, 16000, false), "r211-04a: paused, list closed: not asked");
        CHECK(pl::ask_again({1000, 10000, true}, paused, 3600000, true), "r211-04a: an open list asks");
        CHECK(!pl::ask_again({1000, 10000, true}, frame, 16000, false), "r211-04a: a silent frame of another website is not asked");
        CHECK(pl::ask_again({1000, 10000, true}, playing, 3600000, false), "r211-04a: a muted video that plays is asked");
        CHECK(pl::ask_again({1000, 10000, true}, ended, 16000, false) && pl::ask_again({1000, 10000, true}, gone, 16000, false),
              "r211-04a: an ended or removed piece until its row is gone");
    }

    // ---- the corner: the page took its video back ----
    CHECK(pl::parse_info("{\"ok\":true,\"filled\":false}").unfilled && pl::parse_info("{\"ok\":false,\"filled\":false}").unfilled,
          "r211-04a: the page says its video no longer fills the view");
    CHECK(!pl::parse_info("{\"ok\":true,\"filled\":true}").unfilled && !pl::parse_info("{\"ok\":true}").unfilled &&
          !pl::parse_info("").unfilled && !pl::parse_info("not json").unfilled, "r211-04a: no answer takes nothing back");
    CHECK(has(pl::info_script(), "filled: !!W.__perowVideo") && has(horeyeus::video_tools::fill_script(), "W.__perowVideo = { item"),
          "r211-04a: the question looks at what the fill script leaves");

    // ---- the box ----
    {
        const auto is = [](pl::Size s, int w, int h) { return s.w == w && s.h == h; };
        CHECK(is(pl::box_size(1280, 700, 1280), 400, 225), "r211-04a: the box in a wide window");
        CHECK(is(pl::box_size(1000, 700, 1000), 400, 225) && is(pl::box_size(999, 700, 999), 320, 180),
              "r211-04a: the small box under 1000 px");
        CHECK(is(pl::box_size(500, 350, 900), 320, 180), "r211-04a: 500 x 350 is enough");
        CHECK(is(pl::box_size(499, 700, 1280), 0, 0) && is(pl::box_size(1280, 349, 1280), 0, 0), "r211-04a: too small: no box");
    }

    // ---- texts of the rows ----
    CHECK(std::string(pl::play_label(true)) == "Play" && std::string(pl::play_label(false)) == "Pause" &&
          std::string(pl::mute_label(true)) == "Unmute tab" && std::string(pl::mute_label(false)) == "Mute tab" &&
          std::string(pl::corner_label(false)) == "Show in the corner" && std::string(pl::corner_label(true)) == "Back to the tab",
          "r211-04a: the words of a row");
    CHECK(pl::row_note(false, "Press Play on the page itself.") == "Only the page itself can pause this." &&
          pl::row_note(true, "Press Play on the page itself.") == "Press Play on the page itself." && pl::row_note(true, "").empty(),
          "r211-04a: the note of a row");
    CHECK(pl::named("Pause", "Song") == "Pause: Song" && pl::named("Pause", "") == "Pause", "r211-04a: names with the title behind");

    // ---- the scripts ----
    CHECK(has(pl::info_script(), "mediaSession") && has(pl::info_script(), "shadowRoot") && has(pl::info_script(), "contentDocument") &&
          has(pl::info_script(), "JSON.stringify"), "r211-04a: the script that asks");
    CHECK(has(pl::play_script(false), "m.pause()") && has(pl::play_script(false), "__perowPaused = now") &&
          !has(pl::play_script(false), "m.play()") && has(pl::play_script(true), "m.play()"),
          "r211-04a: pause remembers, play continues");

    // ---- setting, message, lists ----
    {
        const fs::path dir = test_tmp_path("r211-04a-settings");
        fs::create_directories(dir);
        std::error_code ec;
        const fs::path ini = UserConfig().config_path();
        const fs::path keep = dir / "config.before";
        const bool had = fs::copy_file(ini, keep, fs::copy_options::overwrite_existing, ec);
        horeyeus::keybinds::Keymap keys;
        horeyeus::site_modes::Rules rules;
        UserConfig s;
        CHECK(!s.video_corner, "r211-04a: off by default");
        const auto r = horeyeus::port::apply_setting("cfg_video_corner:1", s, keys, rules, dir.string());
        UserConfig loaded;
        loaded.load();
        CHECK(r.handled && s.video_corner && loaded.video_corner, "r211-04a: the message turns it on and saves");
        horeyeus::port::apply_setting("cfg_video_corner:0", s, keys, rules, dir.string());
        UserConfig again;
        again.video_corner = true;
        again.load();
        CHECK(!again.video_corner, "r211-04a: and off again");
        if (had) fs::copy_file(keep, ini, fs::copy_options::overwrite_existing, ec);
        else fs::remove(ini, ec);
    }
    CHECK(horeyeus::page_messages::find("cfg_video_corner:") != nullptr, "r211-04a: the message is on the list");
    CHECK(horeyeus::settings_follow::table().count("video_corner") == 1, "r211-04a: other windows know the setting");
    {
        bool listed = false;
        for (const auto& k : horeyeus::changed_settings::all_known())
#if defined(__APPLE__)
            listed = listed || (k.key == "video_corner" && !k.linux_only && k.message == "cfg_video_corner:");
#else
            listed = listed || (k.key == "video_corner" && k.linux_only && k.message == "cfg_video_corner:");
#endif
        CHECK(listed, "r211-04a: listed under settings you changed");
    }
#if defined(__linux__)
    {
        UserConfig c;
        horeyeus::ExtensionsManager exts;
        const std::string off = horeyeus::build_settings_page_html(c, exts, "tabs");
        CHECK(has(off, "data-post=\"cfg_video_corner\"") && !has(off, "data-post=\"cfg_video_corner\" checked") &&
              off.find("data-post=\"cfg_video_corner\"") > off.find("data-post=\"cfg_autofs\""),
              "r211-04a: the switch is in Settings after full screen");
        c.video_corner = true;
        CHECK(has(horeyeus::build_settings_page_html(c, exts, "tabs"), "data-post=\"cfg_video_corner\" checked"), "r211-04a: shown on");

        const auto* action = horeyeus::keybinds::find_action("video_corner");
        CHECK(action && action->defaults.empty(), "r211-04a: the action has no key of its own");
        CHECK(std::string(horeyeus::shortcut_groups::group_of("video_corner")) == "On the page", "r211-04a: stands with the video tools");

        const std::string css = horeyeus::build_theme_css(c);
        CHECK(has(css, "#playing-pop .menu-row:focus") && has(css, "#corner-box {") && has(css, "#corner-title"), "r211-04a: the look");
    }
    for (const char* icon : {"play", "pause", "music"}) {
        const auto* def = horeyeus::gtk_icons::find(icon);
        CHECK(def != nullptr, std::string("r211-04a: icon ") + icon);
    }
#endif
    return 0;
}
