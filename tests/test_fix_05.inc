// Tests of fix 05 of 2.9.0. Included by tests/test_suite.cpp after the CHECK macro.
static int run_fix_05_tests() {
    const auto has = [](const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; };
    using horeyeus::UserConfig;

#if defined(__linux__)
    // ---- 1: the list of sites is always written ----
    {
        namespace ho = horeyeus::https_only;
        UserConfig c;
        const std::string off = ho::sites_html(c);
        CHECK(has(off, "<div id=\"https-only-sites\" data-optional data-empty hidden>") && has(off, "None yet."),
              "fix05: written but hidden while off and empty");
        CHECK(has(off, "s.dataset.post!=='cfg_https_only'") && has(off, "l.hidden=!s.checked&&l.hasAttribute('data-empty')"),
              "fix05: the switch shows and hides it");
        c.https_only = true;
        CHECK(has(ho::sites_html(c), "<div id=\"https-only-sites\" data-optional data-empty><div"), "fix05: shown while on");
        c.https_only = false;
        c.https_only_sites = "a.test";
        CHECK(has(ho::sites_html(c), "<div id=\"https-only-sites\" data-optional><div"),
              "fix05: stored sites stay shown while off, also after the switch is used");

        horeyeus::ExtensionsManager em;
        const std::string page = horeyeus::build_settings_page_html(UserConfig(), em, "privacy");
        CHECK(has(page, "id=\"https-only-sites\""), "fix05: the settings page holds the list while the mode is off");
        CHECK(has(page, "const hit=!r.closest('[data-optional][hidden]')&&"), "fix05: the search leaves hidden rows out");
    }
#endif

    // ---- 2: Page info says when a choice counts ----
    {
        horeyeus::PageInfoData d;
        d.url = "https://a.test/";
        d.host = "a.test";
        d.kind = horeyeus::page_facts::PageKind::Https;
        const std::string html = horeyeus::page_info_html(d);
        CHECK(!has(html, "location and notifications count the next time the site asks."), "fix05: the old sentence is gone");
        CHECK(has(html, "Block counts at once for the camera, the microphone and notifications. Allow and Ask count the next "
                        "time the site asks. Location counts when the page is loaded again."),
              "fix05: what Block, Allow and location do");
        CHECK(has(html, "saved(s.dataset.kind,s.dataset.host,s.value);"), "fix05: the answer knows the value");
        CHECK(has(html, "(value==='block'&&(kind==='camera'||kind==='microphone'))||(kind==='notifications'&&value!=='allow'))"
                        "t='Saved. It counts at once.';"),
              "fix05: at once for a blocked camera or microphone, and for notifications that are not allowed");
        CHECK(has(html, "else if(kind==='location')t='Saved. It counts when the page is loaded again.';"), "fix05: location");
    }

    // ---- 3 and 4: long words ----
    {
        const std::string css = horeyeus::settings_page_css();
        CHECK(has(css, ".theme-tile-foot{display:flex;flex-wrap:wrap;") && has(css, ".theme-tile-foot .btn{max-width:100%;"),
              "fix05: the foot of a theme card wraps");
        CHECK(has(css, "select.ctl-mid{width:auto;min-width:min(180px,60vw)}") && has(css, "text-overflow:ellipsis"),
              "fix05: drop-downs are as wide as their words");
        CHECK(has(css, "html[lang=fr] .side .input{") && has(css, "#cfg-search{min-width:"), "fix05: the two search fields show their words");
        horeyeus::ExtensionsManager em;
        const std::string page = horeyeus::build_settings_page_html(UserConfig(), em, "general");
        CHECK(!has(page, "<select style=\"width:") && !has(page, "style=\"width:280px;max-width:100%\""),
              "fix05: no drop-down has a fixed width");
    }
    return 0;
}
