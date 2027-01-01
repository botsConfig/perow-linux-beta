// What a port keeps about a tab's sound (playing_state.hpp, used by the macOS window).
#include "../src/playing_state.hpp"

static int run_m07_tests() {
    namespace pl = horeyeus::playing;

    pl::SoundFrames frames;
    CHECK(!frames.audible(), "m07: silent at first");
    CHECK(frames.note("abc123:1") && frames.audible(), "m07: a frame is heard");
    CHECK(frames.note("xyz:1") && frames.note("abc123:0") && frames.audible(), "m07: another frame keeps the tab heard");
    CHECK(frames.note("xyz:0") && !frames.audible(), "m07: the last one went silent");
    CHECK(frames.note("never:0") && !frames.audible(), "m07: silence from an unknown frame changes nothing");
    for (const char* bad : {"", ":1", "abc", "abc:", "abc:2", "abc:10", "AB:1", "a b:1", "audio:1:1", "aaaaaaaaaaaaaaaaa:1"})
        CHECK(!frames.note(bad) && !frames.audible(), std::string("m07: refused: ") + bad);
    for (int i = 0; i < 500; ++i) frames.note("f" + std::to_string(i) + ":1");
    CHECK(frames.heard.size() == pl::kMaxSoundFrames, "m07: a page cannot grow the list without end");

    pl::Info info;
    info.ok = true;
    pl::Since since;
    pl::sound_changed(since, true, 1000);
    CHECK(!pl::settle(since, info, 1500) && !since.heard && !pl::listed(since, info, 1500), "m07: not listed before two seconds");
    pl::sound_changed(since, false, 2000);
    CHECK(since.started == 0 && since.silent == 0, "m07: a short sound counts anew");
    pl::sound_changed(since, true, 3000);
    CHECK(!pl::settle(since, info, 5000) && since.heard && pl::listed(since, info, 5000), "m07: listed after two seconds");
    info.paused = true;
    pl::sound_changed(since, false, 6000);
    pl::sound_changed(since, false, 7000);
    CHECK(since.silent == 6000, "m07: silent since the first stop");
    CHECK(!pl::settle(since, info, 60000), "m07: a paused piece stays");
    info.ended = true;
    CHECK(!pl::settle(since, info, 6000 + pl::kGoneAfter - 1), "m07: an ended piece stays a moment");
    CHECK(pl::settle(since, info, 6000 + pl::kGoneAfter), "m07: then its row goes");
    pl::sound_changed(since, true, 20000);
    CHECK(since.silent == 0 && since.started == 3000, "m07: heard again");

    const std::string script = pl::sound_watch_script("perowSound");
    CHECK(script.find("messageHandlers.perowSound.postMessage") != std::string::npos, "m07: the watcher posts to its handler");
    return 0;
}
