// Your devices, part d: the driver with a helper that only records what it is sent. Included by a
// tests/test_unit_*.cpp; kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/sync_driver.hpp"

namespace r12_02d {

namespace sd = horeyeus::sync_driver;
namespace sv = horeyeus::sync_view;
using horeyeus::PageBookmark;

struct Fake {
    std::vector<std::string> sent, toasts;
    sd::Bookmarks marks{sd::Bookmarks::State::Ok, {}};
    std::map<std::string, std::string> settings{{"theme", "ink"}, {"show_tips", "1"}}, defaults = settings;
    std::set<std::string> listed_settings;
    std::vector<std::pair<std::string, std::string>> applied_settings;
    std::string tabs = "[{\"url\":\"https://open.example/\",\"title\":\"Open\"}]";
    int backups = 0, applies = 0, stores = 0;
    int64_t now = 1000000;

    sd::Host host() {
        sd::Host h;
        h.send = [this](const std::string& s) { sent.push_back(s); };
        h.bookmarks = [this] { return marks; };
        h.apply_bookmarks = [this](const std::vector<PageBookmark>& put, const std::vector<std::string>& gone) {
            ++applies;
            auto& l = marks.list;
            for (const auto& url : gone)
                l.erase(std::remove_if(l.begin(), l.end(), [&](const PageBookmark& b) { return b.url == url; }), l.end());
            for (const auto& p : put) {
                auto it = std::find_if(l.begin(), l.end(), [&](const PageBookmark& b) { return b.url == p.url; });
                if (it == l.end()) l.push_back(p);
                else *it = p;
            }
            marks.state = sd::Bookmarks::State::Ok;
            return true;
        };
        h.backup = [this] { ++backups; };
        h.tabs = [this] { return tabs; };
        h.settings = [this] { return settings; };
        h.setting_defaults = [this] { return defaults; };
        h.apply_settings = [this](const std::vector<std::pair<std::string, std::string>>& v) {
            applied_settings = v;
            for (const auto& kv : v) settings[kv.first] = kv.second;
        };
        h.load_listed = [this] { return listed_settings; };
        h.store_listed = [this](const std::set<std::string>& s) { listed_settings = s; };
        h.store_switches = [this](bool, bool, bool, bool) { ++stores; };
        h.changed = [] {};
        h.toast = [this](const std::string& text, bool) { toasts.push_back(text); };
        h.now_ms = [this] { return now; };
        h.app = "2.12.0";
        return h;
    }

    size_t count(const std::string& part) const {
        size_t n = 0;
        for (const auto& s : sent) n += s.find(part) != std::string::npos;
        return n;
    }
    size_t at(const std::string& part) const {
        for (size_t i = 0; i < sent.size(); ++i)
            if (sent[i].find(part) != std::string::npos) return i;
        return sent.size();
    }
};

inline std::string url(int i) { return "https://a.example/" + std::to_string(i); }

inline std::vector<PageBookmark> marks(int n) {
    std::vector<PageBookmark> out;
    for (int i = 0; i < n; ++i) {
        PageBookmark b;
        b.url = url(i);
        b.title = "T" + std::to_string(i);
        out.push_back(b);
    }
    return out;
}

inline std::string deletions(int n) {
    std::string out = "{\"event\":\"pending\",\"kind\":\"bookmark\",\"records\":[";
    for (int i = 0; i < n; ++i)
        out += std::string(i ? "," : "") + "{\"id\":\"" + url(i) + "\",\"deleted\":true,\"time\":5,\"device\":\"D1\"}";
    return out + "]}";
}

inline const char* kReady = "{\"event\":\"ready\",\"id\":\"ME\",\"name\":\"PEROW on Linux\",\"platform\":\"linux\",\"port\":4}";
inline const char* kDevices =
    "{\"event\":\"devices\",\"self\":{\"id\":\"ME\",\"name\":\"PEROW on Linux\",\"platform\":\"linux\"},"
    "\"devices\":[{\"id\":\"D1\",\"name\":\"Laptop\",\"platform\":\"linux\",\"synced\":0,\"ask\":false}]}";
inline const char* kNoDevices = "{\"event\":\"devices\",\"devices\":[]}";

inline std::string synced(int in, bool ask = false) {
    return "{\"event\":\"synced\",\"id\":\"D1\",\"bookmarks\":180,\"in\":" + std::to_string(in) +
           ",\"out\":1,\"ask\":" + (ask ? "true" : "false") + "}";
}

inline std::string listed(int changed) {
    return "{\"event\":\"listed\",\"kind\":\"bookmark\",\"added\":0,\"changed\":" + std::to_string(changed) +
           ",\"deleted\":0}";
}

// Ready, one device, the first sync done, every list answered.
inline void start(sd::Driver& d, Fake& f, int bookmarks) {
    f.marks.list = marks(bookmarks);
    d.line(kReady);
    d.line(kDevices);
    d.line(synced(0));
    for (size_t i = 0, n = f.count("\"cmd\":\"list\"") + f.count("\"cmd\":\"tabs\""); i < n; ++i) d.line(listed(0));
    f.sent.clear();
    f.toasts.clear();
}

}  // namespace r12_02d

static int run_r12_02d_tests() {
    using namespace r12_02d;

    // ready: set, lists, pending, then a sync; nothing for a broken line
    {
        Fake f;
        sd::Driver d(f.host());
        f.marks.list = marks(2);
        d.line("nonsense");
        d.line("[1]");
        CHECK(f.sent.empty() && !d.alive(), "r12-02d: what is no JSON object is ignored");
        d.line(kReady);
        d.line(kDevices);
        CHECK(d.alive() && d.needed(), "r12-02d: ready, a device: needed");
        CHECK(f.at("\"kinds\":[\"bookmark\",\"tabs\"]") == 0, "r12-02d: set comes first");
        CHECK(f.at("\"kind\":\"bookmark\",\"items\"") < f.at("\"cmd\":\"pending\""), "r12-02d: lists before pending");
        CHECK(f.count("\"cmd\":\"pending\"") == 2 && f.count("\"cmd\":\"sync\"") == 1, "r12-02d: pending and one sync");
        CHECK(d.view().syncing, "r12-02d: syncing");
        d.line(synced(3));
        CHECK(!d.view().syncing && !d.view().done && f.toasts.empty(), "r12-02d: a sync by itself is silent");
    }

    // a file that cannot be read sends and takes nothing
    {
        Fake f;
        sd::Driver d(f.host());
        f.marks.state = sd::Bookmarks::State::Bad;
        d.line(kReady);
        d.line(kDevices);
        d.line(deletions(3));
        CHECK(f.count("\"kind\":\"bookmark\",\"items\"") == 0 && f.applies == 0, "r12-02d: bad file, nothing");
        Fake g;
        sd::Driver e(g.host());
        start(e, g, 3);
        g.marks.state = sd::Bookmarks::State::Missing;
        e.line("{\"event\":\"pending\",\"kind\":\"bookmark\",\"records\":[{\"id\":\"https://n.example/\","
               "\"data\":{\"title\":\"N\"}}]}");
        CHECK(g.applies == 0 && g.sent.empty(), "r12-02d: a file that went missing is a bad one");
    }

    // many deletions: 20 go, 21 wait; 20 % is not more than 20 %
    {
        Fake f;
        sd::Driver d(f.host());
        start(d, f, 60);
        d.line(deletions(20));
        CHECK(!d.view().many && f.marks.list.size() == 40, "r12-02d: 20 deletions are taken over");
        Fake g;
        sd::Driver e(g.host());
        start(e, g, 105);
        e.line(deletions(21));
        CHECK(!e.view().many && g.marks.list.size() == 84, "r12-02d: 21 of 105 is not more than 20 %");
    }
    {
        Fake f;
        sd::Driver d(f.host());
        start(d, f, 60);
        d.line(deletions(21));
        d.line(deletions(21));
        CHECK(d.view().many && d.view().many_count == 21 && d.view().many_name == "Laptop", "r12-02d: 21 are held");
        CHECK(f.marks.list.size() == 60 && f.sent.empty(), "r12-02d: held: nothing applied, nothing sent");
        CHECK(f.toasts.size() == 1 && f.toasts[0] == "Laptop deleted many bookmarks.", "r12-02d: one toast");

        d.action("sync-answer:delete");
        CHECK(f.backups == 1 && !d.view().many && f.at("\"cmd\":\"pending\"") == 0 && f.applies == 0,
              "r12-02d: delete: backup, a new pending");
        d.line(deletions(21));
        CHECK(f.marks.list.size() == 39 && f.at("\"cmd\":\"list\"") < f.at("\"cmd\":\"sync\"") &&
                  f.count("\"cmd\":\"sync\"") == 1,
              "r12-02d: taken over, listed, synced");
    }
    {
        Fake f;
        sd::Driver d(f.host());
        start(d, f, 60);
        d.line(deletions(30));
        d.action("sync-answer:bring");
        CHECK(d.view().many && f.sent.empty(), "r12-02d: an answer to a question that is not shown does nothing");
        d.action("sync-answer:keep");
        CHECK(f.at("\"cmd\":\"restore\"") == 0 && f.sent[0].find(url(29)) != std::string::npos &&
                  f.sent[0].find(url(30)) == std::string::npos,
              "r12-02d: keep restores the held ones only");
        CHECK(f.at("\"cmd\":\"restore\"") < f.at("\"cmd\":\"sync\"") && f.marks.list.size() == 60 && f.applies == 0,
              "r12-02d: keep: restore, then sync, nothing goes");
    }

    // no endless exchange
    {
        Fake f;
        sd::Driver d(f.host());
        start(d, f, 2);
        d.line("{\"event\":\"pending\",\"kind\":\"bookmark\",\"records\":[{\"id\":\"https://n.example/\","
               "\"data\":{\"title\":\"N\"}}]}");
        d.line(listed(1));
        CHECK(f.applies == 1 && f.count("\"cmd\":\"sync\"") == 0, "r12-02d: no sync after a take-over");
        d.files_changed();
        d.line(listed(0));
        CHECK(f.count("\"cmd\":\"sync\"") == 0, "r12-02d: nothing changed, no sync");
        f.marks.list[0].title = "new";
        d.files_changed();
        d.line(listed(1));
        CHECK(f.count("\"cmd\":\"sync\"") == 1, "r12-02d: a change of ours is synced once");
        d.line(synced(0));
        d.action("sync-what:auto=0");
        f.sent.clear();
        d.files_changed();
        d.line(listed(1));
        d.tick();
        CHECK(f.count("\"cmd\":\"sync\"") == 0, "r12-02d: by itself off");
    }

    // the first question, "Sync now" and the late device
    {
        Fake f;
        sd::Driver d(f.host());
        start(d, f, 2);
        d.action("sync-now");
        d.line(synced(0, true));
        CHECK(d.view().ask && d.view().ask_here == 2 && d.view().ask_there == 180 && !d.view().done,
              "r12-02d: the question with both numbers");
        f.sent.clear();
        d.action("sync-answer:bring");
        CHECK(f.backups == 1 && f.at("\"cmd\":\"bring\"") < f.at("\"cmd\":\"sync\"") && !d.view().ask,
              "r12-02d: bring: backup, bring, sync");
        d.line(synced(1));
        CHECK(d.view().done && d.view().done_in == 1 && !f.toasts.empty() &&
                  f.toasts.back() == "1 bookmark came from \xe2\x80\x9cLaptop\xe2\x80\x9d.",
              "r12-02d: numbers and toast");
        d.line(synced(0, true));
        f.sent.clear();
        d.action("sync-answer:later");
        CHECK(!d.view().bookmarks && !d.view().ask && f.stores == 1 && f.count("\"kinds\":[\"tabs\"]") == 1,
              "r12-02d: later switches bookmarks off");
        d.action("sync-now");
        f.now += sd::Driver::kSyncWaitMs;
        d.action("sync-cancel");
        CHECK(d.view().devices[0].error == "not-found", "r12-02d: no answer in 40 s");
    }

    // switches: tabs leave with an empty list, then the kind
    {
        Fake f;
        sd::Driver d(f.host());
        start(d, f, 1);
        d.line("{\"event\":\"pending\",\"kind\":\"tabs\",\"records\":[{\"id\":\"D1\",\"time\":7,\"data\":{\"tabs\":"
               "[{\"url\":\"https://t.example/\",\"title\":\"T\"}]}},{\"id\":\"XX\",\"data\":{\"tabs\":[]}}]}");
        CHECK(d.view().others.size() == 1 && d.view().others[0].name == "Laptop", "r12-02d: tabs of paired only");
        d.action("sync-what:tabs=0");
        CHECK(d.view().others.empty() && f.at("\"tabs\":[]}") < f.at("\"cmd\":\"sync\"") &&
                  f.count("\"cmd\":\"set\"") == 0,
              "r12-02d: the empty tab list goes first");
        d.line(synced(0));
        CHECK(f.count("\"kinds\":[\"bookmark\"]") == 1, "r12-02d: then the kind leaves");
        f.sent.clear();
        d.action("sync-what:tabs=1");
        CHECK(f.count("\"cmd\":\"set\"") == 1 && f.count("open.example") == 1 && f.count("\"cmd\":\"sync\"") == 1,
              "r12-02d: on again: list and sync");
        f.sent.clear();
        d.refresh_tabs();
        CHECK(f.sent.empty(), "r12-02d: unchanged tabs are not sent again");
        f.tabs = "[{\"url\":\"https://next.example/\",\"title\":\"Next\"}]";
        d.refresh_tabs();
        CHECK(f.sent.size() == 1 && f.count("next.example") == 1, "r12-02d: changed tabs go to the helper, without a sync");
        d.action("sync-what:nothing=1");
        d.action("sync-what:tabs=2");
        CHECK(f.stores == 2, "r12-02d: malformed switches do nothing");
    }

    // settings are listed only after what came was taken over
    {
        Fake f;
        sd::Driver d(f.host());
        d.view().settings = true;
        d.line(kReady);
        d.line(kDevices);
        CHECK(f.count("\"kind\":\"setting\",\"items\"") == 0 && f.count("\"cmd\":\"sync\"") == 0,
              "r12-02d: no settings list and no sync before pending");
        d.line("{\"event\":\"pending\",\"kind\":\"setting\",\"records\":[{\"id\":\"theme\",\"data\":"
               "{\"value\":\"ink-day\"}},{\"id\":\"homepage\",\"data\":{\"value\":\"https://x.example/\"}}]}");
        CHECK(f.applied_settings.size() == 1 && f.settings["theme"] == "ink-day", "r12-02d: allowed settings only");
        CHECK(f.at("ink-day") < f.at("\"cmd\":\"sync\"") && f.count("\"cmd\":\"sync\"") == 1 &&
                  f.listed_settings.count("theme") == 1,
              "r12-02d: listed again, then the first sync");
    }

    // pairing, waiting for ready, errors, the end
    {
        Fake f;
        sd::Driver d(f.host());
        d.action("sync-show");
        d.action("sync-join:{\"code\":\"ABCDE-FGHJK\",\"address\":\"\"}");
        CHECK(f.sent.empty() && d.needed() && d.view().joining, "r12-02d: waits for ready");
        d.line(kReady);
        d.line(kNoDevices);
        CHECK(f.at("\"cmd\":\"set\"") == 0 && f.at("\"cmd\":\"pair-join\"") == 1 && f.count("pair-show") == 0,
              "r12-02d: the last attempt goes out after set");
        d.line("{\"event\":\"error\",\"cmd\":\"pair-join\",\"code\":\"wrong-code\"}");
        CHECK(!d.view().joining && d.view().join_error == "wrong-code" && !d.needed(), "r12-02d: join error");
        d.action("sync-show");
        CHECK(d.view().join_error.empty(), "r12-02d: a new attempt clears the error");
        d.line("{\"event\":\"code\",\"code\":\"ABCDE-FGHJK\",\"seconds\":180,\"addresses\":[\"10.0.0.1:4\"]}");
        CHECK(d.view().code_until_ms == f.now + 180000, "r12-02d: the code and its time");
        f.sent.clear();
        d.line("{\"event\":\"paired\",\"id\":\"D1\",\"name\":\"Laptop\"}");
        CHECK(d.view().code.empty() && f.toasts.back() == "Connected with \xe2\x80\x9cLaptop\xe2\x80\x9d." &&
                  f.count("\"cmd\":\"sync\",\"id\":\"D1\"") == 1,
              "r12-02d: paired: toast and sync");
        d.line(kDevices);
        f.sent.clear();
        d.action("sync-remove:nobody");
        d.action("sync-name:{\"id\":\"nobody\",\"name\":\"x\"}");
        d.action("sync-name:{broken");
        CHECK(f.sent.empty(), "r12-02d: unknown ids do nothing");
        d.action("sync-name:{\"id\":\"\",\"name\":\"" + std::string(60, 'n') + "\"}");
        CHECK(f.sent.back() == "{\"cmd\":\"name\",\"name\":\"" + std::string(40, 'n') + "\"}", "r12-02d: 40 characters");
        d.action("sync-remove:D1");
        d.line("{\"event\":\"error\",\"cmd\":\"forget\",\"id\":\"D1\",\"code\":\"failed\"}");
        CHECK(d.view().forget_failed_name == "Laptop", "r12-02d: forget failed");
        d.ended();
        CHECK(!d.alive() && !d.view().syncing && d.view().code.empty() && d.view().off == sv::Off::No,
              "r12-02d: the helper is gone");

        Fake g;
        sd::Driver e(g.host());
        e.line("{\"event\":\"error\",\"cmd\":\"\",\"code\":\"busy\"}");
        e.ended();
        CHECK(e.view().off == sv::Off::Elsewhere, "r12-02d: another window");
        Fake h;
        sd::Driver i(h.host());
        i.ended();
        CHECK(i.view().off == sv::Off::Missing, "r12-02d: no helper");
    }
    return 0;
}
