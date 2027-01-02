// Tests of fix 04 of 2.9.0. Included by tests/test_suite.cpp after the CHECK macro.
#include "../src/clear_data_form.hpp"
#include "../src/cookie_banners.hpp"
#include "../src/filter_hosts.hpp"
#include "../src/gtk_site_blocking.hpp"

static std::string fix_04_source(const char* name) {
    std::ifstream in(std::filesystem::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static int run_fix_04_tests() {
    auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };

    // ---- 1: a host counts only when WebKit got its rule ----
    const std::string list =
        "! a comment\n"
        "/banner[0-9]/\n"   // a regex rule: no block rule
        "##.advert\n"       // a hide rule: no block rule
        "||a.test^\n"
        "||b.test/path\n"   // a block rule that is not a plain host rule: it takes a place too
        "@@||x.test^\n"
        "||c.test^\n"
        "||d.test^\n"
        "@@||free.a.test^\n";
    size_t skipped = 0, blocks = 0;
    const std::string rules = horeyeus::abp_to_content_rules_json(list, 5, &skipped, &blocks);  // 2 exceptions, 3 places
    CHECK(blocks == 3 && horeyeus::count_rules(rules) == 5 && has(rules, "c\\\\.test") && !has(rules, "d\\\\.test"),
          "fix 04: the converter says how many block rules it took");
    const horeyeus::HostIndex hosts = horeyeus::HostIndex::from_list(list, blocks);
    CHECK(hosts.covers("a.test") && hosts.covers("c.test"), "fix 04: a host up to the cap counts");
    CHECK(!hosts.covers("d.test"), "fix 04: a host past the cap does not count");
    CHECK(!hosts.covers("free.a.test"), "fix 04: an exception counts wherever it stands");
    CHECK(!horeyeus::HostIndex::from_list(list, 0).covers("a.test"), "fix 04: no block rule taken, no host");
    const std::string ui = fix_04_source("browser_ui.cpp");
    const std::string maker = fix_04_source("make_filter.hpp");  // the filter and its hosts are made there together
    CHECK(horeyeus::kMaxContentRules == 50000 && horeyeus::kWebKitMaxRules == 150000 &&
              has(maker, "abp_to_content_rules_json(text, kWebKitMaxRules, &skipped, &blocks_taken, &result.left_out)") &&
              has(maker, "HostIndex::from_list(text, blocks_taken)"),
          "fix 04: the filter process uses the one cap for both");

    // ---- 2: the list of trackers seen goes with the history only ----
    namespace f = horeyeus::clear_data_form;
    CHECK(f::clears_tracker_log({"history"}) && f::clears_tracker_log({"cache", "history"}), "fix 04: history takes the trackers seen");
    CHECK(!f::clears_tracker_log({"cache"}) && !f::clears_tracker_log({"cookies", "downloads", "closed_tabs"}) &&
              !f::clears_tracker_log({}),
          "fix 04: nothing else takes them");
    CHECK(std::string(f::things()[0].sentence) == "Pages you visited. Suggestions in the address bar and the list of trackers seen go too.",
          "fix 04: the page says so");
    CHECK(has(ui, "if (clear_data_form::clears_tracker_log(what)) app->privacy_.clear_trackers();"), "fix 04: the window asks that rule");

    // ---- 3: the page in the tab decides about the sheet ----
#if defined(__linux__)  // the decision lives with the GTK code
    using horeyeus::gtk_blocking::wants_sheet;
    CHECK(wants_sheet(true, false, false), "fix 04: the sheet is on an ordinary page");
    CHECK(!wants_sheet(true, false, true), "fix 04: not on a page with blocking off, so not in its frames either");
    CHECK(wants_sheet(true, true, true), "fix 04: isolated and Tor tabs ignore stored choices");
    CHECK(!wants_sheet(false, false, false) && !wants_sheet(false, true, true), "fix 04: no sheet with the setting off");
#endif
    const std::string blocking = fix_04_source("gtk_site_blocking.hpp");
    CHECK(has(blocking, "cookie_banners::apply(s.manager, wants_sheet(*s.hide_banners, s.private_tab, off));"),
          "fix 04: the view's state puts the sheet on or takes it off");
    CHECK(has(ui, "if (!page_decides) cookie_banners::apply(manager, config_.hide_cookie_banners);") &&
              has(ui, "&app->config_.hide_cookie_banners,"),
          "fix 04: the window leaves a shown page's sheet to the page");
    const std::string banners = fix_04_source("cookie_banners.hpp");
    CHECK(has(banners, "if (on == (old != nullptr)) return;") && !has(banners, "block_list"),
          "fix 04: no change, no restyle, and no frame is left out by its own address");

    // ---- 4: the selectors ----
    namespace cb = horeyeus::cookie_banners;
    const auto listed = [&](const char* s) { return std::find(cb::selectors().begin(), cb::selectors().end(), s) != cb::selectors().end(); };
    for (const char* s : {".qc-cmp2-container", "#moove_gdpr_cookie_info_bar", "#cookie-notice.cookie-notice-visible",
                          ".truste_overlay:not(body):not(html)", ".truste_box_overlay:not(body):not(html)"})
        CHECK(listed(s), std::string("fix 04: the list holds ") + s);
    const std::string css = cb::sheet();
    CHECK(!has(css, "#cc-main") && !has(css, "ot-overflow-hidden"), "fix 04: the two names without proof are gone");
    CHECK(has(css, "html.tarteaucitron-modal-open-noscroll,body.tarteaucitron-modal-open-noscroll{overflow:visible !important}\n"),
          "fix 04: tarteaucitron's own class");
    for (const char* tag : {"html", "body"})
        CHECK(has(css, std::string("\n") + tag +
                           "[style*=\"overflow\"]:has(#onetrust-banner-sdk:not([style*=\"display: none\"]):not([style*=\"display:none\"]))"
                           "{overflow:visible !important}\n"),
              std::string("fix 04: OneTrust's scroll lock opens only under its shown banner: ") + tag);

    // ---- 5: the AI companion's hidden view sends the privacy signal ----
    CHECK(has(fix_04_source("gtk_hidden_jobs.hpp"), "engine_switch(st, \"GlobalPrivacyControl\", job->gpc);") &&
              has(ui, "st->job->gpc = st->app->config_.gpc_enabled;"),
          "fix 04: the hidden view follows the user's choice");
    return 0;
}
