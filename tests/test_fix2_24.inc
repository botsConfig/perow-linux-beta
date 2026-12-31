// Tests of fix fix2_24. Included by tests/test_suite.cpp after the CHECK macro.
// "Start again" and "Try again" of a download ask for the whole file by the rules of a Continue.
#include "test_shared.hpp"
#if defined(__linux__)
#include "../src/gtk_download_resume.hpp"

namespace horeyeus {
struct DownloadAgainProbe {
    using Item = DownloadResume::Item;
    static std::map<uint64_t, Item>& items(DownloadResume& e) { return e.items_; }
    static std::map<uint64_t, Item>& again(DownloadResume& e) { return e.again_; }
    static std::set<uint64_t>& tor_rows(DownloadResume& e) { return e.tor_rows_; }
    static bool may_follow(DownloadResume& e, Item& it, const std::string& next) { return e.may_follow(it, next); }
    static bool take_over(DownloadResume& e, const WebKitWebView* view, Item& begun) { return e.take_over(view, begun); }
    static void timed_out(DownloadResume& e, uint64_t id) { e.timed_out(id); }
};
}  // namespace horeyeus

// A window of the browser with failed downloads in its list; the hidden views are only counted.
struct Fix224Window {
    std::vector<horeyeus::DownloadItemInfo> rows;
    uint64_t next_id = 100;
    std::set<uint64_t> private_ids;
    horeyeus::UserConfig config;
    std::vector<std::string> said;
    std::vector<std::pair<WebKitWebContext*, std::string>> asked;  // what a hidden view was made for
    int shared_token = 0, private_token = 0, held = 0;
    bool tor = false;
    horeyeus::DownloadResume engine;

    WebKitWebContext* shared() { return reinterpret_cast<WebKitWebContext*>(&shared_token); }
    WebKitWebContext* private_session() { return reinterpret_cast<WebKitWebContext*>(&private_token); }

    Fix224Window() {
        horeyeus::DownloadResumeHost host;
        host.rows = &rows;
        host.next_id = &next_id;
        host.private_ids = &private_ids;
        host.config = &config;
        host.toast = [this](const std::string& text) { said.push_back(text); };
        host.shared = [this]() { return shared(); };
        host.tor_whole = [this]() { return tor; };
        host.blocked = [](const std::string& url, const std::string&, bool) { return url.rfind("https://ads.example/", 0) == 0; };
        host.hidden_view = [this](WebKitWebContext* ctx, const std::string& url) {
            asked.push_back({ctx, url});
            return static_cast<WebKitWebView*>(nullptr);
        };
        engine.start(std::move(host));
    }
    ~Fix224Window() { engine.shutdown(); }
    void failed(uint64_t id, const std::string& url, const char* status = "failed: The website did not send the file.") {
        horeyeus::DownloadItemInfo row;
        row.id = id;
        row.url = url;
        row.status = status;
        rows.push_back(row);
    }
};
#endif

static int run_fix2_24_tests() {
#if defined(__linux__)
    using namespace horeyeus;
    using Probe = DownloadAgainProbe;
    auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    const std::vector<std::string> refused_words = {"The download could not be continued."};

    // The first address: nothing is asked, the row stays as it was, one sentence says so.
    auto refused = [&](const char* url, bool secure_only) {
        Fix224Window w;
        w.config.https_only = secure_only;
        w.failed(1, url);
        w.engine.try_again(1);
        return w.asked.empty() && w.said == refused_words && w.rows.size() == 1 &&
               w.rows[0].status == "failed: The website did not send the file." && Probe::again(w.engine).empty();
    };
    CHECK(refused("http://plain.example/f", true), "fix2_24: http with Only secure connections is not asked");
    CHECK(refused("https://ads.example/f", false), "fix2_24: an address the filter list stops is not asked");
    CHECK(refused("file:///etc/passwd", false), "fix2_24: a file address is not asked");

    {   // An address that may be asked: once, through the hidden view; and then every redirect by the same rules
        Fix224Window w;
        w.failed(1, "https://example.org/f");
        w.engine.try_again(1);
        w.engine.try_again(1);
        CHECK(w.asked == (std::vector<std::pair<WebKitWebContext*, std::string>>{{w.shared(), "https://example.org/f"}}) &&
                  w.rows.size() == 1 && w.said.empty() && Probe::again(w.engine).count(1),
              "fix2_24: one hidden view asks, a second press does nothing, the row stays");
        Probe::Item& it = Probe::again(w.engine)[1];
        CHECK(it.whole && Probe::may_follow(w.engine, it, "https://example.org/moved") &&
                  !Probe::may_follow(w.engine, it, "http://example.org/moved"),
              "fix2_24: a redirect from https to http is not followed");
        CHECK(!Probe::may_follow(w.engine, it, "https://ads.example/f"), "fix2_24: a redirect to a filtered host is not followed");
        CHECK(!Probe::may_follow(w.engine, it, "file:///etc/passwd"), "fix2_24: a redirect to a file is not followed");
        it.hops = 0;
        int followed = 0;
        while (followed < 100 && Probe::may_follow(w.engine, it, "https://example.org/again")) ++followed;
        CHECK(followed == dl_pause::kMaxHops, "fix2_24: too many redirects end it");
    }

    {   // "Start again" on a row that has an item: the old row and item stay until the new download begins
        Fix224Window w;
        w.failed(2, "https://example.org/g", "stopped");
        Probe::Item it;
        it.state = {dl_pause::Phase::Stopped, false};
        it.url = "https://example.org/g";
        Probe::items(w.engine)[2] = it;
        w.engine.handle_message("download-retry:2");
        w.engine.handle_message("download-retry:2");
        CHECK(w.asked.size() == 1 && w.asked[0].second == "https://example.org/g" && w.rows.size() == 1 && w.rows[0].status == "stopped" &&
                  Probe::items(w.engine).count(2),
              "fix2_24: Start again asks through the hidden view and keeps the row");
        Fix224Window strict;
        strict.config.https_only = true;
        strict.failed(2, "http://example.org/g", "stopped");
        it.url = "http://example.org/g";
        Probe::items(strict.engine)[2] = it;
        strict.engine.handle_message("download-retry:2");
        CHECK(strict.asked.empty() && strict.said == refused_words && strict.rows.size() == 1 && strict.rows[0].status == "stopped",
              "fix2_24: a refused Start again leaves the row");
    }

    {   // A private download: asked in its own session, which lives as long as that; closing the tab ends it
        Fix224Window w;
        w.engine.view_opened(w.private_session());
        w.failed(3, "https://secret.example/s", "stopped");
        int held = 0;
        {
            Probe::Item it;
            it.state = {dl_pause::Phase::Stopped, false};
            it.url = "https://secret.example/s";
            it.private_ = true;
            held = 1;
            it.own_ctx = std::shared_ptr<void>(static_cast<void*>(w.private_session()), [&held](void*) { held = 0; });
            Probe::items(w.engine)[3] = it;
        }
        w.engine.handle_message("download-retry:3");
        const bool own = w.asked.size() == 1 && w.asked[0].first == w.private_session() && Probe::again(w.engine).count(3) && held == 1;
        w.engine.view_closed(w.private_session());
        CHECK(own && Probe::again(w.engine).empty() && held == 0 && w.rows.size() == 1,
              "fix2_24: asked in the private session, never the shared one; closing the tab ends it and lets the session go");
    }

    {   // What else ends the asking
        Fix224Window w;
        for (uint64_t id = 1; id <= 3; ++id) w.failed(id, "https://example.org/" + std::to_string(id));
        for (uint64_t id = 1; id <= 3; ++id) w.engine.try_again(id);
        w.engine.discard("1");  // Remove
        const bool removed = !Probe::again(w.engine).count(1) && Probe::again(w.engine).size() == 2;
        w.rows.erase(w.rows.begin() + 1);  // Clear list and Delete browsing data take the row first
        w.engine.forget_removed();
        const bool cleared = !Probe::again(w.engine).count(2);
        Probe::timed_out(w.engine, 3);
        const bool late = Probe::again(w.engine).empty() && w.said == refused_words && w.rows.size() == 2;
        w.engine.try_again(3);
        w.engine.shutdown();
        CHECK(removed && cleared && late && Probe::again(w.engine).empty(),
              "fix2_24: Remove, a cleared row, the 30 seconds and the closing window end the asking");
    }

    {   // The old row goes when the new download begins, and only then
        Fix224Window w;
        w.failed(4, "https://example.org/n");
        w.engine.try_again(4);
        int token = 0;
        WebKitWebView* view = reinterpret_cast<WebKitWebView*>(&token);
        Probe::again(w.engine)[4].view = view;
        Probe::again(w.engine)[4].site = "news.example";
        Probe::Item begun;
        const bool early = Probe::take_over(w.engine, view, begun);
        const bool kept = w.rows.size() == 1;
        Probe::again(w.engine)[4].answered = true;
        w.engine.discard("4");  // Remove, after the server answered and before the download began
        const bool waits = Probe::again(w.engine).count(4) && Probe::again(w.engine)[4].cancel_wanted;
        CHECK(!early && kept && waits && Probe::take_over(w.engine, view, begun) && w.rows.empty() && Probe::again(w.engine).empty() &&
                  begun.site == "news.example" && begun.cancel_wanted,
              "fix2_24: the old row is taken over by the download that begins; a removed one is cancelled then");
    }

    {   // Loaded through Tor for the whole browser: never loaded directly
        Fix224Window w;
        w.failed(5, "https://example.org/t");
        Probe::tor_rows(w.engine).insert(5);
        w.engine.try_again(5);
        const bool stays = w.asked.empty() && w.said == refused_words && w.rows.size() == 1;
        w.tor = true;
        w.engine.try_again(5);
        CHECK(stays && w.asked.size() == 1, "fix2_24: a Tor download is only tried again while Tor is on");
    }

    CHECK(dl_pause::becomes_download(200) && dl_pause::becomes_download(206) && dl_pause::becomes_download(299) &&
              !dl_pause::becomes_download(199) && !dl_pause::becomes_download(302) && !dl_pause::becomes_download(404) &&
              !dl_pause::becomes_download(500) && !dl_pause::becomes_download(0),
          "fix2_24: only an answer of success becomes a download");

    const std::string engine = fix_01_source("gtk_download_resume.hpp"), window = fix_01_source("browser_ui.cpp");
    CHECK(!has(engine, "webkit_web_context_download_uri") && has(engine, "if (!may_follow(it, next)) {") &&
              has(engine, "if (!it.whole) soup_message_headers_replace(h, \"Range\"") &&
              has(engine, "const bool again = take_over(webkit_download_get_web_view(dl), begun);"),
          "fix2_24: the engine asks every address itself and sends no range for a whole file");
    CHECK(has(window, "DownloadResume::instance().try_again(old.id);") &&
              !has(window, "webkit_web_context_download_uri(app->web_ctx_, old.url.c_str());"),
          "fix2_24: Try again goes the same way");
#endif
    return 0;
}
