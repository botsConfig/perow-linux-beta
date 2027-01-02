// Your devices, the page (sync_page.hpp). Included by a tests/test_unit_*.cpp; kRunOrder in tests/test_suite.cpp says
// when it runs.
#include "../src/page_messages.hpp"
#include "../src/sync_page.hpp"

static int run_r12_02c_tests() {
    namespace sp = horeyeus::sync_page;
    namespace sv = horeyeus::sync_view;
    const auto has = [](const std::string& s, const char* part) { return s.find(part) != std::string::npos; };
    const std::string bad = "<img src=x onerror=1>\"'</script>";
    const int64_t now = 1800000000000;

    // ---- hostile names, titles and addresses in every place ----
    {
        sv::View v;
        v.now_ms = now;
        v.self_name = bad;
        v.self_platform = bad;
        v.devices.push_back({bad, bad, bad, now, "refused"});
        v.ask = v.many = v.joining = v.done = true;
        v.ask_name = v.many_name = v.forget_failed_name = v.join_error = bad;
        v.code = bad;
        v.code_until_ms = now + 1000;
        v.addresses = {bad};
        v.others.push_back({bad, bad, now, {{"https://a.test/" + bad, bad}, {"javascript:alert(1)", "no"}, {"file:///etc", "no"}}});
        const std::string body = sp::body_html(v, false), script = sp::update_script(v, false);
        CHECK(!has(body, "<img src=x") && !has(body, "</script>"), "r12-02c: everything in the body is escaped");
        CHECK(!has(script, "<") && has(script, "window.dvShow&&dvShow({body:"), "r12-02c: the update is safe inside a script");
        CHECK(!has(body, "javascript:") && !has(body, "file:///"), "r12-02c: only web addresses become links");
        CHECK(has(body, "rel=\"noreferrer noopener\"") && has(body, "data-other data-url=\"https://a.test/"), "r12-02c: links and rows");
        CHECK(has(body, "translate=\"no\""), "r12-02c: names are not translated");
        CHECK(!has(body, "tries left") && !has(sp::page_html(v), "tries left"), "r12-02c: no tries left anywhere");
    }

    // ---- each state shows its card and no other ----
    {
        sv::View v;
        v.now_ms = now;
        std::string body = sp::body_html(v, false);
        CHECK(has(body, "Use your bookmarks on two computers") && has(body, "Show a code") && has(body, "Type a code"),
              "r12-02c: no device yet");
        CHECK(!has(body, "What is synced") && !has(body, "Tabs on other devices"), "r12-02c: nothing else without a device");
        v.code = "K7QM2XPA9D";
        v.code_until_ms = now + 180000;
        body = sp::body_html(v, false);
        CHECK(has(body, "K7QM2-XPA9D") && has(body, "aria-label=\"K, 7, Q, M, 2, hyphen, X, P, A, 9, D\""), "r12-02c: the code");
        CHECK(has(body, "Valid for 3:00") && !has(body, "data-show>Show a code"), "r12-02c: the code replaces the buttons");
        v.code.clear();
        v.show_error = "expired";
        body = sp::body_html(v, false);
        CHECK(has(body, "This code is too old.") && has(body, "Show a new code"), "r12-02c: a code that is too old");

        v.show_error.clear();
        v.devices.push_back({"b", "Laptop", "linux", 0, ""});
        body = sp::body_html(v, false);
        CHECK(has(body, "What is synced") && has(body, "What stays on this device") && has(body, "This device") &&
              has(body, "Not synced yet") && !has(body, "Use your bookmarks"), "r12-02c: with a device");
        v.many = true;
        v.many_name = "Laptop";
        v.many_count = 96;
        v.ask = true;
        v.ask_name = "Laptop";
        v.ask_here = 214;
        v.ask_there = 180;
        v.forget_failed_name = "Laptop";
        body = sp::body_html(v, false);
        CHECK(has(body, "deleted 96 bookmarks. Delete them here too?") && body.find("Delete them here") < body.find("<h2>Devices"),
              "r12-02c: many deletions first");
        CHECK(has(body, "214 bookmarks here, 180 on") && has(body, "could not be removed. Check that the disk is not full"),
              "r12-02c: the question and the failed removal");
        v.done = true;
        CHECK(has(sp::body_html(v, false), "Everything was the same already."), "r12-02c: nothing changed");
        v.done_in = 3;
        v.done_out = 1;
        CHECK(has(sp::body_html(v, false), "Done: 3 bookmarks came in, 1 went out."), "r12-02c: the numbers of a sync");
        v.syncing = true;
        CHECK(has(sp::body_html(v, false), "Syncing"), "r12-02c: while it runs");

        const std::pair<sv::Off, const char*> offs[] = {{sv::Off::Tor, "Sync is off while the whole browser uses Tor"},
            {sv::Off::AppWindow, "Sync works in a normal window of PEROW."},
            {sv::Off::Elsewhere, "Your devices is open in another window"}, {sv::Off::Missing, "Sync is not available"}};
        for (const auto& off : offs) {
            v.off = off.first;
            body = sp::body_html(v, false);
            CHECK(has(body, off.second) && !has(body, "<h2>Devices") && !has(body, "Delete them here"), "r12-02c: one card when off");
            CHECK(has(body, "Use it here") == (off.first == sv::Off::Elsewhere), "r12-02c: Use it here");
        }
    }

    // ---- times ----
    {
        const int64_t noon = 1799971200000 + 0;  // 00:00 UTC of a day
        const int64_t t = noon + 12 * 3600000;
        CHECK(sp::synced_text(t, 0, 0) == "Not synced yet", "r12-02c: never");
        CHECK(sp::synced_text(t, t - 5000, 0) == "Synced just now", "r12-02c: just now");
        CHECK(sp::synced_text(t, t - 60000, 0) == "Last synced 1 minute ago", "r12-02c: one minute");
        CHECK(sp::synced_text(t, t - 300000, 0) == "Last synced 5 minutes ago", "r12-02c: minutes");
        CHECK(sp::synced_text(t, t - 2 * 3600000, 0) == "Last synced 2 hours ago", "r12-02c: hours");
        CHECK(sp::ago_text(t, noon - 9 * 3600000 - 40 * 60000, 0) == "yesterday at 14:20", "r12-02c: yesterday");
        CHECK(sp::ago_text(t, noon - 9 * 3600000 - 40 * 60000, 3600) == "yesterday at 15:20", "r12-02c: with the local offset");
        CHECK(sp::ago_text(t, t - 10 * 86400000LL, 0).size() == 10, "r12-02c: then the date");
    }

    // ---- the card of other tabs ----
    {
        CHECK(sp::others_html({}, now).empty(), "r12-02c: no card without a device");
        sv::OtherTabs d{"b", "Laptop", now, {}};
        CHECK(has(sp::others_html({d}, now), "No open tabs there."), "r12-02c: a device without tabs");
        for (int i = 0; i < 48; ++i) d.tabs.push_back({"https://a.test/" + std::to_string(i), "t"});
        const std::string html = sp::others_html({d}, now);
        CHECK(has(html, "Show all 48") && has(html, "row dv-tab dv-rest"), "r12-02c: more than 20");
    }

    // ---- every message the page posts is known ----
    {
        const std::string page = sp::page_html(sv::View{});
        for (const char* name : {"sync-show", "sync-join:", "sync-cancel", "sync-now", "sync-remove:", "sync-name:", "sync-what:",
                                 "sync-answer:", "sync-here"}) {
            CHECK(has(page, ("dvPost('" + std::string(name)).c_str()), std::string("r12-02c: the page posts ") + name);
            CHECK(horeyeus::page_messages::find(name) != nullptr, std::string("r12-02c: known message ") + name);
        }
        CHECK(has(page, "id=\"dv-type\" hidden") && page.find("id=\"dv-type\"") < page.find("id=\"dv-body\""),
              "r12-02c: the typed code is outside what is redrawn");
    }
    return 0;
}
