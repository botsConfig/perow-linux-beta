// Tests of fix fix2_11 (feeds: no way into the home network, Tor means Tor). Included by tests/test_suite.cpp after the
// CHECK macro. The stand-ins for the look-up and for curl are those of test_shared.hpp.
#include "../src/feed_fetch.hpp"
#include "../src/feeds_page.hpp"
#include "test_shared.hpp"
#if !defined(_WIN32)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace fix2_11 {

static std::string read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static size_t count(const std::string& text, const std::string& part) {
    size_t n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}

static std::string root(const std::string& name) {
    const fs::path dir = test_tmp_path("fix2_11_" + name);
    fs::create_directories(dir);
    return dir.string();
}

static horeyeus::feeds::Parsed one_entry(const std::string& id, int64_t time) {
    horeyeus::feeds::Parsed p;
    p.ok = true;
    horeyeus::feeds::Entry e;
    e.id = id;
    e.title = id;
    e.time = time;
    p.entries.push_back(e);
    return p;
}

static const char* kOk = "<rss version=\"2.0\"><channel><title>T</title></channel></rss>\n__HXF__200 ";

}  // namespace fix2_11

// Three classes from one look-up, and what the page did not get typed.
static int fix2_11_addresses() {
    namespace ff = horeyeus::feeds::fetch;
    namespace fd = horeyeus::feeds;
    const std::string pub = "93.184.215.14", ok = fix2_11::kOk;
    fix2_02::Names names;
    names.answers["pub.test"] = {{pub}};
    names.answers["lan.test"] = {{"192.168.1.5", "fd00::5"}};
    names.answers["mixed.test"] = {{pub, "192.168.1.5"}};
    names.answers["localhost"] = {{"127.0.0.1", "::1"}};
    fix2_02::Curl curl;
    ff::Policy policy;
    policy.user_agent = "UA";
    const auto to = [](const std::string& url) { return "\n__HXF__302 " + url; };
    // How many requests a typed address makes when it redirects into the home network.
    const auto leads = [&](const std::string& from) {
        curl.reset({to("http://192.168.1.6/x"), ok});
        const ff::Answer a = ff::get(from, policy, curl.run);
        return std::to_string(curl.calls.size()) + (a.error.empty() ? " ok" : "");
    };
    CHECK(leads("http://mixed.test/f") == "0", "fix2_11: a name with public and private addresses is not requested");
    CHECK(leads("http://lan.test/f") == "2 ok" && leads("http://localhost:81/f") == "2 ok" && leads("http://192.168.1.2/f") == "2 ok" &&
              leads("http://pub.test/f") == "1" && leads("http://gone.test/f") == "0" && leads("http://mixed.test/f") == "0",
          "fix2_11: only a feed in the home network is redirected to a private address");
    curl.reset({to("https://mixed.test/g"), ok});
    const ff::Answer a = ff::get("http://lan.test/f", policy, curl.run);
    const bool stays = !a.error.empty() && curl.calls.size() == 1;
    std::string pin;
    names.asked.clear();
    const bool tor = ff::reach("http://nas/", true, pin) == ff::Reach::Private && ff::reach("http://localhost/", true, pin) == ff::Reach::Private &&
                     ff::reach("http://10.0.0.1/", true, pin) == ff::Reach::Private && ff::reach("http://lan.test/", true, pin) == ff::Reach::Public &&
                     pin.empty() && names.asked.empty() && !ff::redirect_allowed("http://lan.test/", "http://nas/", false);
    CHECK(stays && tor, "fix2_11: a mixed answer is refused after a private step too; with Tor a name counts as public, unasked");

    // An address from "?add=" or a choice.
    {
        const std::string root = fix2_11::root("mark");
        const auto add = [&](const std::string& url, std::vector<std::string> with, bool marked) {
            curl.reset(std::move(with));
            return ff::add_address(root, url, policy, 1000, curl.run, marked);
        };
        ff::Added r = add("http://192.168.1.2/f", {ok}, true);
        CHECK(r.error == ff::kTypeIt && curl.calls.empty() && fd::feeds(root).empty(), "fix2_11: a marked private address is not requested");
        r = add("http://lan.test/f", {ok}, true);
        const bool name = r.error == ff::kTypeIt && curl.calls.empty();
        r = add("http://mixed.test/f", {ok}, true);
        const bool mixed = r.error == ff::kNotReachable && curl.calls.empty();
        r = add("http://pub.test/f", {to("http://192.168.1.6/x"), ok}, true);
        CHECK(name && mixed && !r.error.empty() && curl.calls.size() == 1 && fd::feeds(root).empty(),
              "fix2_11: a marked address leads into the home network by no way");
        std::string value = "?http://a.test/";
        std::string typed = "http://a.test/";
        CHECK(ff::take_mark(value) && value == "http://a.test/" && !ff::take_mark(typed) && typed == "http://a.test/", "fix2_11: the mark");

        // The user typed a page of his own network with two feeds: choosing one of them is allowed, another private one is not.
        const std::string two = "<html><link rel=\"alternate\" type=\"application/rss+xml\" href=\"http://192.168.1.7/a\">"
                                "<link rel=\"alternate\" type=\"application/atom+xml\" href=\"http://192.168.1.7/b\"></html>\n__HXF__200 ";
        r = add("http://192.168.1.7/", {two}, false);
        CHECK(r.error.empty() && r.choices.size() == 2 && r.choices[0].second.empty() && r.choices[1].second.empty(),
              "fix2_11: a feed link without a title has none");
        const std::string page = fd::page_html(horeyeus::UserConfig(), fd::result_address("http://192.168.1.7/", "", r.choices), root, 1000);
        CHECK(fix2_11::count(page, ">http://192.168.1.7/a<") == 1 && fix2_11::count(page, ">http://192.168.1.7/b<") == 1,
              "fix2_11: an address without a title stands once in the choice");
        r = add("http://192.168.1.7/a", {ok}, true);
        const bool chosen = r.error.empty() && fd::feeds(root).size() == 1;
        r = add("http://192.168.1.7/other", {ok}, true);
        CHECK(chosen && r.error == ff::kTypeIt && curl.calls.empty(), "fix2_11: only what that page named may be chosen");
        r = add("http://192.168.1.8/f", {ok}, false);
        CHECK(r.error.empty() && fd::feeds(root).size() == 2 && !ff::offered("http://192.168.1.8/f"), "fix2_11: a typed private address works");
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    // The page sends the mark and shows the sentences.
    {
        const std::string root = fix2_11::root("page");
        const horeyeus::UserConfig cfg;
        std::string page = fd::page_html(cfg, fd::result_address("http://192.168.1.1/", ff::kTypeIt), root, 1000);
        CHECK(page.find("role=\"alert\">Type the address of a feed in your own network yourself.</p>") != std::string::npos,
              "fix2_11: the page says why");
        CHECK(page.find("post('feed-add:'+(marked?'?':'')+t)") != std::string::npos &&
                  page.find("if(given){q.value=given;fdMarked=true;}") != std::string::npos &&
                  page.find("fdAdd(t.dataset.url,true)") != std::string::npos && page.find("fdAdd(q.value,fdMarked)") != std::string::npos &&
                  page.find("fdMarked=false;fdError('')") != std::string::npos,
              "fix2_11: an address the page filled in is marked until it is changed by hand");
        page = fd::page_html(cfg, fd::result_address("", ff::kNormalTab), root, 1000);
        CHECK(page.find("role=\"status\">Open Feeds in a normal tab to add or refresh feeds.</p>") != std::string::npos &&
                  page.find("role=\"alert\" hidden></p>") != std::string::npos,
              "fix2_11: the sentence for a Tor or isolated tab");
        CHECK(page.find("post('feed-read-all:'+(sel?sel.value:''))") != std::string::npos &&
                  page.find("return !s||!s.value||r.dataset.feed===s.value;") != std::string::npos,
              "fix2_11: Mark all as read follows the chosen feed");
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    return 0;
}

// Tor switched on for the whole browser ends what runs.
static int fix2_11_stop() {
    namespace ff = horeyeus::feeds::fetch;
    namespace fd = horeyeus::feeds;
    ff::Policy policy;
    policy.user_agent = "UA";

    CHECK(ff::tab_may_load(false, false, false) && !ff::tab_may_load(false, true, false) && !ff::tab_may_load(false, false, true) &&
              ff::tab_may_load(true, true, false) && ff::tab_may_load(true, true, true),
          "fix2_11: a Tor or isolated tab loads nothing, unless Tor is on for the whole browser");

    // No redirect step after the switch.
    {
        int calls = 0;
        policy.stop = ff::stop_flag();
        const ff::Answer a = ff::get("http://93.184.215.14/a", policy, [&](const std::vector<std::string>&, std::string& out, int& code) {
            ++calls;
            ff::stop_all();
            out = "\n__HXF__302 http://93.184.215.14/b";
            code = 0;
        });
        CHECK(a.stopped && calls == 1 && policy.stopped() && !ff::stop_flag()->load(), "fix2_11: no redirect is followed after the switch");
    }

    // A refresh of six feeds, the first four running.
    {
        const std::string root = fix2_11::root("stop");
        std::vector<std::string> urls;
        for (int i = 0; i < 6; ++i) {
            urls.push_back("http://93.184.215.14/" + std::to_string(i));
            fd::add(root, urls.back(), "F");
        }
        policy.stop = ff::stop_flag();
        std::atomic<int> calls{0};
        const ff::Runner blocks = [&](const std::vector<std::string>&, std::string& out, int& code) {
            ++calls;
            for (int i = 0; i < 1000 && !policy.stopped(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            out.clear();
            code = 1;
        };
        std::vector<std::string> left;
        std::thread worker([&] { left = ff::refresh(root, urls, policy, blocks); });
        for (int i = 0; i < 1000 && calls < 4; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        ff::stop_all();
        worker.join();
        bool clean = fd::feeds(root).size() == 6;
        for (const fd::Feed& f : fd::feeds(root)) clean = clean && f.error.empty() && f.tried == 0;
        CHECK(calls == 4 && left.size() == 6 && clean, "fix2_11: a stopped refresh asks no more and stores no failure");

        // An address being added.
        policy.stop = ff::stop_flag();
        const ff::Added r = ff::add_address(root, "http://93.184.215.14/new", policy, 1000,
                                            [&](const std::vector<std::string>&, std::string& out, int& code) {
            ff::stop_all();
            out = fix2_11::kOk;
            code = 0;
        });
        CHECK(r.stopped && fd::feeds(root).size() == 6, "fix2_11: an address being added is not stored after the switch");
        std::error_code ec;
        fs::remove_all(root, ec);
    }

#if !defined(_WIN32)
    // The running curl is killed: a server that takes the connection and never answers.
    {
        const int server = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in at{};
        at.sin_family = AF_INET;
        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof(at);
        const bool listening = server >= 0 && ::bind(server, reinterpret_cast<sockaddr*>(&at), size) == 0 && ::listen(server, 4) == 0 &&
                               ::getsockname(server, reinterpret_cast<sockaddr*>(&at), &size) == 0;
        policy.stop = ff::stop_flag();
        const auto start = std::chrono::steady_clock::now();
        std::thread off([] {
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            ff::stop_all();
        });
        const ff::Answer a = ff::get("http://127.0.0.1:" + std::to_string(ntohs(at.sin_port)) + "/f", policy);
        const auto took = std::chrono::steady_clock::now() - start;
        off.join();
        if (server >= 0) ::close(server);
        CHECK(listening && a.stopped && took >= std::chrono::milliseconds(350) && took < std::chrono::seconds(5),
              "fix2_11: the running curl is killed");
        std::atomic<bool> stop{false};
        std::thread later([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            stop = true;
        });
        int code = -1;
        const auto again = std::chrono::steady_clock::now();
        const bool ran = horeyeus::updater::detail::run_argv({"sleep", "20"}, nullptr, &code, &stop);
        later.join();
        CHECK(!ran && std::chrono::steady_clock::now() - again < std::chrono::seconds(5), "fix2_11: also a program without output");
    }
#endif

    // The two places in the browser.
    {
        const std::string ui = fix2_11::read(fs::path(__FILE__).parent_path().parent_path() / "src" / "browser_ui.cpp");
        const size_t at = ui.find("void BrowserApp::toggle_tor_whole_browser()");
        const size_t stop = ui.find("feeds::fetch::stop_all();", at), proxy = ui.find("apply_tor_proxy_to_wdm(", at);
        CHECK(at != std::string::npos && stop != std::string::npos && proxy != std::string::npos && stop < proxy,
              "fix2_11: the switch stops the loads before the proxy changes");
        CHECK(ui.find("fd::fetch::take_mark(value)") != std::string::npos && ui.find("fd::fetch::tab_may_load(") != std::string::npos &&
                  ui.find("policy.stop = fd::fetch::stop_flag();") != std::string::npos &&
                  ui.find("add_address(root, value, policy, now, {}, marked)") != std::string::npos,
              "fix2_11: the browser uses the mark, the tab rule and the stop flag");
    }
    return 0;
}

// Dates, long pages, file names, titles.
static int fix2_11_small() {
    namespace ff = horeyeus::feeds::fetch;
    namespace fd = horeyeus::feeds;
    const int64_t now = 2000000000;

    {
        const std::string root = fix2_11::root("dates"), url = "https://d.example/f";
        fd::add(root, url, "D");
        fd::Parsed got = fix2_11::one_entry("far", now + 90000);
        got.entries.push_back(fix2_11::one_entry("soon", now + 3600).entries[0]);
        fd::store(root, url, fix2_11::one_entry("old", now - 500), "", now - 400);
        fd::store(root, url, got, "", now - 100);
        const auto list = fd::saved_entries(root, url);
        bool right = list.size() == 3 && list[0].entry.id == "soon" && list[0].entry.time == now + 3600;
        for (const fd::Saved& s : list) right = right && (s.entry.id != "far" || s.entry.time == 0);
        CHECK(right, "fix2_11: a date more than one day ahead is unknown");
        // An older file that already holds one, for an entry the feed no longer lists.
        std::ofstream(fd::store_detail::entries_file(root, url), std::ios::trunc) << "gone\t" << now + 900000 << "\t10\t0\t\tg\t\n";
        fd::store(root, url, fix2_11::one_entry("new", now - 1), "", now);
        const auto after = fd::saved_entries(root, url);
        CHECK(after.size() == 2 && after[0].entry.id == "new" && after[1].entry.time == 0, "fix2_11: also one that was stored before");
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    // 100 000 "<link" with the only ">" at the very end, and without one.
    {
        std::string page;
        for (int i = 0; i < 100000; ++i) page += "<link";
        const auto start = std::chrono::steady_clock::now();
        const size_t without = ff::link_tags(page).size();
        const size_t with = ff::link_tags(page + ">").size();
        const auto took = std::chrono::steady_clock::now() - start;
        CHECK(without == 0 && with > 0 && with <= 200 && took < std::chrono::milliseconds(100),
              "fix2_11: the feed links of a hostile page are found in one pass");
    }

    // Another address with the same hash.
    {
        const std::string root = fix2_11::root("names"), url = "https://two.example/feed";
        fd::add(root, url, "Two");
        const fs::path dir = fs::path(root) / "feeds", taken = dir / (horeyeus::favicon_cache::hash_name(url) + ".tsv");
        const std::string other = "@feed\thttps://other.example/\nx\t5\t5\t0\t\tsecret\t\n";
        std::ofstream(taken, std::ios::binary) << other;  // compared byte for byte below
        CHECK(fd::saved_entries(root, url).empty(), "fix2_11: a file of another address is not read");
        fd::store(root, url, fix2_11::one_entry("mine", 100), "", 200);
        fd::mark_read(root, url, "");
        const fs::path second = dir / (horeyeus::favicon_cache::hash_name(url) + "-2.tsv");
        const auto mine = fd::saved_entries(root, url);
        CHECK(fix2_11::read(taken) == other && fd::store_detail::entries_file(root, url) == second && mine.size() == 1 &&
                  mine[0].entry.id == "mine" && mine[0].entry.read && fix2_11::read(second).rfind("@feed\t" + url + "\n", 0) == 0,
              "fix2_11: it is not written over; the feed gets the next name");
        fd::remove(root, url);
        CHECK(fix2_11::read(taken) == other && !fs::exists(second), "fix2_11: removing a feed leaves the other file");

        const std::string old = "https://old.example/feed";
        fd::add(root, old, "Old");
        const fs::path file = dir / (horeyeus::favicon_cache::hash_name(old) + ".tsv");
        std::ofstream(file) << "kept\t100\t100\t1\t\tkept\t\n";
        const bool taken_once = fd::saved_entries(root, old).size() == 1;
        fd::store(root, old, fix2_11::one_entry("kept", 100), "", 300);
        CHECK(taken_once && fix2_11::read(file).rfind("@feed\t" + old + "\n", 0) == 0 && fd::saved_entries(root, old).size() == 1 &&
                  fd::saved_entries(root, old)[0].entry.read,
              "fix2_11: a file of an older version is taken and written anew");
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    // Titles are decoded once.
    {
        const std::string base = "https://t.example/";
        const fd::Parsed rss = fd::parse("<rss version=\"2.0\"><channel><title>&amp;lt;b&amp;gt;</title><item><title>&amp;lt;b&amp;gt;</title>"
                                         "</item><item><title><![CDATA[Tom&#8217;s]]></title></item></channel></rss>", base);
        const fd::Parsed atom = fd::parse("<feed><title>&amp;lt;b&amp;gt;</title><entry><title type=\"text\">&amp;lt;b&amp;gt;</title></entry>"
                                          "<entry><title type=\"html\">&amp;lt;i&amp;gt; &lt;b&gt;x&lt;/b&gt;</title></entry></feed>", base);
        CHECK(rss.ok && rss.title == "&lt;b&gt;" && rss.entries.size() == 2 && rss.entries[0].title == "&lt;b&gt;" &&
                  rss.entries[1].title == "Tom\xE2\x80\x99s",
              "fix2_11: an RSS title is decoded once, also the one of the feed");
        CHECK(atom.ok && atom.title == "&lt;b&gt;" && atom.entries.size() == 2 && atom.entries[0].title == "&lt;b&gt;" &&
                  atom.entries[1].title == "<i> x" && rss.title == atom.title,
              "fix2_11: Atom titles the same");
    }
    return 0;
}

static int run_fix2_11_tests() {
    if (fix2_11_addresses() != 0) return 1;
    if (fix2_11_stop() != 0) return 1;
    return fix2_11_small();
}
