// ==================== SETTINGS THAT ACT ON PAGES AND TABS (macOS): member functions ====================
// Included by browser_ui_macos.mm INSIDE `struct BrowserApp::Impl`, like win_settings_impl.hpp on Windows. The shared
// decisions are in page_settings.hpp, https_only.hpp, external_links.hpp, tab_order.hpp, startup_pages.hpp,
// permission_defaults.hpp and filter_hosts.hpp; what only WKWebView needs is in mac_page_rules.hpp (pure, tested).
// The includes are at the top of browser_ui_macos.mm. Everything here runs on the main thread.

    // What one tab remembers, by the tab's id (tab_extra).
    struct MsTab {
        page_settings::HttpsTab https;
        bool loading = false;           // between the start of a load and its commit or failure
        bool question_pending = false;  // the question page is being put into the tab
        bool question_shown = false;    // the page on screen is the question page
        std::string question_url;       // the https address the question page was put under
    };
    std::map<uint64_t, MsTab> ms_tabs;
    https_only::Hosts ms_https_session;  // "Continue without protection", until PEROW closes
    std::set<std::pair<std::string, std::string>> ms_named_refusals;  // the message comes once per site and kind
    std::map<uint64_t, uint64_t> ms_opener;  // tab id -> the tab its link was clicked in
    std::map<uint64_t, int64_t> ms_shown;    // tab id -> when it was last shown (a counter)
    int64_t ms_shown_count = 0;
    uint64_t ms_shown_id = 0;
    bool ms_shown_due = false;
    uint64_t ms_link_from = 0;  // set right before a link opens its tab

    static uint64_t ms_id(WKWebView* wv) { return wv ? tab_extra(wv).tab_id : 0; }
    static std::string ms_url(NSURL* url) { return url.absoluteString ? std::string(url.absoluteString.UTF8String ?: "") : std::string(); }
    // Isolated, Tor and Driftline tabs: nothing about them is remembered.
    bool ms_private(size_t i) const {
        return i >= tabs.size() || tab_isolated[i] || tab_tor[i] || config.tor_whole_browser || tab_goudp[i] != nil;
    }
    bool ms_tor(size_t i) const { return config.tor_whole_browser || (i < tabs.size() && tab_tor[i]); }

    // ----- page scripts: Global Privacy Control, cookie banners, the report of blocked elements -----
    // Brings the switched scripts of one content controller in step with the settings. The other scripts stay.
    void ms_sync(WKUserContentController* ucc) {
        if (!ucc) return;
        std::vector<std::string> want;
        if (config.gpc_enabled) want.push_back(mac_page_rules::managed_script("gpc", page_settings::gpc_on_script()));
        if (config.hide_cookie_banners)
            want.push_back(mac_page_rules::managed_script("cookies", page_settings::cookie_on_script(g_site_prefs.blocking_off_hosts())));
        if (g_filter) want.push_back(mac_page_rules::managed_script("blocked", blocked_report::script()));
        std::vector<std::string> have;
        NSMutableArray<WKUserScript*>* others = [NSMutableArray array];
        for (WKUserScript* s in ucc.userScripts) {
            const std::string source = s.source.UTF8String ?: "";
            if (mac_page_rules::is_managed(source)) have.push_back(source);
            else [others addObject:s];
        }
        if (have == want) return;
        [ucc removeAllUserScripts];
        for (WKUserScript* s in others) [ucc addUserScript:s];
        for (const std::string& source : want) {
            NSString* ns = [NSString stringWithUTF8String:source.c_str()];
            if (!ns) continue;
            [ucc addUserScript:[[WKUserScript alloc] initWithSource:ns injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                                   forMainFrameOnly:NO]];
        }
    }
    void ms_sync_all() {
        for (size_t i = 0; i < tabs.size(); ++i)
            if (tab_goudp[i] == nil) ms_sync(tabs[i].configuration.userContentController);
    }
    // A setting changed on the Settings page: every view follows, and the open pages too.
    void ms_after_setting(const std::string& msg) {
        const bool gpc = msg.rfind("cfg_gpc:", 0) == 0, cookies = msg.rfind("cfg_cookie_banners:", 0) == 0;
        if (!gpc && !cookies) return;
        ms_sync_all();
        const std::string js = gpc ? std::string(config.gpc_enabled ? page_settings::gpc_on_script() : page_settings::gpc_off_script())
                                   : config.hide_cookie_banners ? page_settings::cookie_on_script(g_site_prefs.blocking_off_hosts())
                                                                : page_settings::cookie_off_script();
        for (size_t i = 0; i < tabs.size(); ++i) {
            NSString* scheme = tabs[i].URL.scheme;
            if (tab_goudp[i] == nil && ([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"])) run_js(tabs[i], js);
        }
    }

    // ----- requests -----
    // Every load the browser starts itself carries the Global Privacy Control header while the setting is on.
    NSURLRequest* ms_request(NSURL* url) const {
        NSString* scheme = url.scheme.lowercaseString;
        if (!config.gpc_enabled || !([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"]))
            return [NSURLRequest requestWithURL:url];
        NSMutableURLRequest* r = [NSMutableURLRequest requestWithURL:url];
        [r setValue:@"1" forHTTPHeaderField:@"Sec-GPC"];
        return r;
    }
    // A load that replaces the navigation being decided: after WebKit has its answer, and only if the tab is still there.
    void ms_load_later(WKWebView* wv, NSURLRequest* request) {
        if (!request) return;
        __weak WKWebView* weak = wv;
        auto guard = alive;
        Impl* me = this;
        dispatch_async(dispatch_get_main_queue(), ^{
            WKWebView* view = weak;
            if (!view || !guard->load() || me->index_of(view) >= me->tabs.size()) return;
            [view loadRequest:request];
        });
    }

    // ----- navigation: links for other programs, secure connections only, the header on clicked links -----
    // Called for every navigation of a tab. True: this one ends here (refused, or replaced by another one).
    bool ms_navigation(WKWebView* wv, WKNavigationAction* action) {
        const size_t i = index_of(wv);
        NSURL* nurl = action.request.URL;
        if (i >= tabs.size() || !nurl || tab_goudp[i] != nil) return false;
        const std::string u = ms_url(nurl);
        const bool click = action.navigationType == WKNavigationTypeLinkActivated;
        if (external_links::kind_of(u) != external_links::Kind::NotExternal) {
            if (click) ms_external_link(wv, u);  // only the user's own click reaches another program
            return true;
        }
        ms_sync(wv.configuration.userContentController);
        if (!action.targetFrame || !action.targetFrame.mainFrame) return false;
        MsTab& tab = ms_tabs[ms_id(wv)];
        if (tab.question_pending && !click && page_settings::same_address(u, tab.question_url)) return false;  // our own page
        if (!ms_tor(i)) {
            const bool private_tab = ms_private(i);
            const bool own_page = tab.question_shown || [wv.URL.scheme isEqualToString:@"perow"];
            std::string host;
            switch (page_settings::on_navigation(tab.https, config, private_tab, ms_https_session, u,
                                                 mac_page_rules::is_redirect(tab.loading, click), click, own_page, &host)) {
                case page_settings::Step::Upgrade: {
                    NSURL* secure = [NSURL URLWithString:[NSString stringWithUTF8String:https_only::secure_form(u).c_str()]];
                    if (!secure) return false;
                    ms_load_later(wv, ms_request(secure));
                    return true;
                }
                case page_settings::Step::Question: {
                    __weak WKWebView* weak = wv;
                    auto guard = alive;
                    Impl* me = this;
                    const std::string asked = u;
                    dispatch_async(dispatch_get_main_queue(), ^{
                        WKWebView* view = weak;
                        if (view && guard->load()) me->ms_show_question(view, asked);
                    });
                    return true;
                }
                case page_settings::Step::Allowed:
                    ms_announce(host, private_tab);
                    break;
                default:
                    break;
            }
        }
        if (action.shouldPerformDownload) return false;
        const std::string method = action.request.HTTPMethod.UTF8String ?: "GET";
        const std::string shown = wv.backForwardList.currentItem ? ms_url(wv.URL) : std::string();
        const bool has_header = [action.request valueForHTTPHeaderField:@"Sec-GPC"] != nil;
        if (!mac_page_rules::reload_with_gpc(config.gpc_enabled, click, method, has_header, u, shown)) return false;
        NSMutableURLRequest* with = [action.request mutableCopy];  // keeps the Referer and the cookie rules of the click
        [with setValue:@"1" forHTTPHeaderField:@"Sec-GPC"];
        ms_load_later(wv, with);
        return true;
    }

    // The page that asks. It stands under the secure address, so Reload tries that one again.
    void ms_show_question(WKWebView* wv, const std::string& http_url) {
        if (index_of(wv) >= tabs.size()) return;
        const std::string secure = https_only::secure_form(http_url);
        NSURL* base = [NSURL URLWithString:[NSString stringWithUTF8String:secure.c_str()]];
        NSString* html = [NSString stringWithUTF8String:https_only::page_html(config, http_url).c_str()];
        if (!html) return;
        MsTab& tab = ms_tabs[ms_id(wv)];
        tab.question_pending = true;
        tab.question_url = secure;
        p3::mark_error_page(wv);
        [wv loadHTMLString:html baseURL:base];
        if (url_field && wv == active_view()) [url_field setStringValue:[NSString stringWithUTF8String:secure.c_str()] ?: @""];
    }
    void ms_announce(const std::string& host, bool private_tab) {
        const std::string text = https_only::unprotected_notice(host, private_tab);
        if (private_tab) { show_toast(text); return; }
        auto guard = alive;
        Impl* me = this;
        show_toast_action(text, "Always", [me, guard, host]() {
            if (!guard->load()) return;
            if (!https_only::remember(me->config, host)) { me->show_toast("Not saved: the list of sites without protection is full."); return; }
            me->config.save();
            me->ms_https_session.erase(host);  // the stored list counts now, so "Remove" in Settings does too
        }, 8000);
    }

    // ----- the course of a load (navigation delegate) -----
    void ms_started(WKWebView* wv) {
        if (index_of(wv) < tabs.size()) ms_tabs[ms_id(wv)].loading = true;
    }
    void ms_ended(WKWebView* wv) {
        const auto it = ms_tabs.find(ms_id(wv));
        if (it != ms_tabs.end()) it->second.loading = false;
    }
    void ms_committed(WKWebView* wv, bool error_page) {
        const auto it = ms_tabs.find(ms_id(wv));
        if (it == ms_tabs.end()) return;
        MsTab& tab = it->second;
        tab.loading = false;
        const std::string u = ms_url(wv.URL);
        if (tab.question_pending && page_settings::same_address(u, tab.question_url)) {
            tab.question_pending = false;
            tab.question_shown = true;
            return;
        }
        tab.question_pending = tab.question_shown = false;
        if (!error_page && is_web_uri(u)) page_settings::on_loaded(tab.https);
    }
    // A load failed. True: the question page takes the place of the error page. `chosen_https` is the https address the
    // browser chose itself for a typed name ("" otherwise).
    bool ms_https_failed(WKWebView* wv, const std::string& failing_url, long code, const std::string& chosen_https) {
        const size_t i = index_of(wv);
        if (i >= tabs.size() || !config.https_only || ms_tor(i)) return false;
        const mac_page_rules::Failure failure = mac_page_rules::failure_of(code);
        if (failure == mac_page_rules::Failure::Ignore) return false;
        const std::string asked = page_settings::question_after_failure(
            ms_tabs[ms_id(wv)].https, config, ms_private(i), ms_https_session, failing_url, chosen_https,
            failure == mac_page_rules::Failure::NoSecureVersion);
        if (asked.empty()) return false;
        ms_show_question(wv, asked);
        return true;
    }

    // ----- email, phone and program links (external_links.hpp) -----
    void ms_external_link(WKWebView* wv, const std::string& uri) {
        const size_t i = index_of(wv);
        if (i >= tabs.size()) return;
        const ui_life::TabMode mode = ui_life::inherited_tab_mode(tab_isolated[i], tab_tor[i], config.tor_whole_browser);
        const external_links::Step step = external_links::plan(uri, config.email_links, config.email_links_url, ms_tor(i));
        if (step.what == external_links::Step::WebMail) {
            auto guard = alive;
            Impl* me = this;
            const std::string url = step.url;
            dispatch_async(dispatch_get_main_queue(), ^{
                if (guard->load() && me->create_tab) me->create_tab(url, mode.isolated, mode.tor);
            });
        } else if (step.what == external_links::Step::Ask) {
            const std::string url = step.url;
            show_toast_action(step.text, "Open", [url]() {
                if (!external_links::safe_for_launch(url)) return;
                NSString* ns = [NSString stringWithUTF8String:url.c_str()];
                NSURL* target = ns ? [NSURL URLWithString:ns] : nil;
                if (target) [[NSWorkspace sharedWorkspace] openURL:target];
            }, 12000);
        } else {
            show_toast(step.text);
        }
    }
    // window.open() of such a link asks for a new view before any navigation: no empty tab is made for it.
    bool ms_popup_external(WKWebView* wv, WKNavigationAction* action) {
        const std::string u = ms_url(action.request.URL);
        if (external_links::kind_of(u) == external_links::Kind::NotExternal) return false;
        if (action.navigationType == WKNavigationTypeLinkActivated) ms_external_link(wv, u);
        return true;
    }

    // ----- what the filter list stopped (blocked_report.hpp) -----
    // Page content: only hosts that the loaded list names count; private tabs and sites with blocking off add nothing.
    void ms_blocked_hosts(WKWebView* wv, const std::string& msg) {
        const size_t i = index_of(wv);
        if (!g_filter || i >= tabs.size() || ms_private(i) || g_site_prefs.blocking_off(SitePrefs::host_of(ms_url(wv.URL)))) return;
        bool counted = false;
        for (const std::string& host : blocked_report::parse(msg))
            if (g_filter_hosts.covers(host)) {
                privacy.note_blocked(host);
                counted = true;
            }
        if (counted) update_toolbar_state();
    }

    // ----- "What sites may ask for" (permission_defaults.hpp) -----
    // True: refused by the setting, without a question. A site's own answer counts more.
    bool ms_refused_by_default(const std::string& host, const std::vector<std::string>& kinds, const std::string& what, bool store) {
        std::vector<Perm> answers;
        for (const auto& k : kinds) answers.push_back(store ? g_site_prefs.permission(host, k) : Perm::Ask);
        if (!permission_defaults::refuse(kinds, answers, config.permission_defaults)) return false;
        bool first = false;
        for (const auto& k : kinds) first = ms_named_refusals.insert({host, k}).second || first;
        if (!first) return true;
        auto guard = alive;
        Impl* me = this;
        show_toast_action(permission_defaults::notice_text(store ? host : std::string(), what), "Change", [me, guard]() {
            if (guard->load() && me->create_tab) me->create_tab("perow://settings/?tab=privacy#site-asks", false, false);
        }, 7000);
        return true;
    }

    // ----- where a link's tab stands and which tab follows a closed one (tab_order.hpp) -----
    std::vector<tab_order::Ref> ms_strip(WKWebView* without) {
        std::vector<tab_order::Ref> strip;
        for (size_t i = 0; i < tabs.size(); ++i) {
            if (tabs[i] == without) continue;
            const uint64_t id = ms_id(tabs[i]);
            const auto opener = ms_opener.find(id);
            const auto shown = ms_shown.find(id);
            strip.push_back({id, opener == ms_opener.end() ? 0 : opener->second, static_cast<bool>(tab_pinned[i]),
                             shown == ms_shown.end() ? 0 : shown->second, tab_groups_.group_of(id).value_or(0)});
        }
        return strip;
    }
    // A new tab, already at the end of `tabs`. Returns where it has to stand; only a tab opened from a link moves.
    size_t ms_place_new_tab(WKWebView* wv) {
        const uint64_t from = std::exchange(ms_link_from, 0);
        const size_t now = index_of(wv);
        if (!from || now >= tabs.size()) return now;
        const uint64_t id = ms_id(wv);
        ms_opener[id] = from;
        const std::vector<tab_order::Ref> strip = ms_strip(wv);
        if (const int group = tab_order::group_of(strip, from)) {
            tab_groups_.assign(id, group);
            tab_groups_.set_collapsed(group, false);  // the new tab must be seen
            tab_groups_save();
        }
        std::vector<bool> pinned;
        for (const auto& r : strip) pinned.push_back(r.pinned);
        const size_t at = chrome::new_tab_slot(pinned, tab_order::new_link_slot(strip, from, config.tab_links_open));
        return std::min(at, tabs.size() - 1);
    }
    // The shown tab is noted after the current event: opening a tab in the background shows it for a moment only.
    void ms_tab_shown_soon() {
        if (ms_shown_due) return;
        ms_shown_due = true;
        auto guard = alive;
        Impl* me = this;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!guard->load()) return;
            me->ms_shown_due = false;
            me->ms_tab_shown();
        });
    }
    // Going to a tab that has nothing to do with the one shown before ends the memory of who opened whom.
    void ms_tab_shown() {
        WKWebView* wv = active_view();
        if (!wv || index_of(wv) >= tabs.size()) return;
        const std::vector<tab_order::Ref> strip = ms_strip(nil);
        const uint64_t now = ms_id(wv);
        if (tab_order::leaves_family(strip, ms_shown_id, now) &&
            (!split_view || tab_order::leaves_family(strip, ms_id(split_view), now)))
            ms_opener.clear();
        ms_shown_id = now;
        ms_shown[now] = ++ms_shown_count;
    }
    // Closing the shown tab, asked before it leaves `tabs`: the index, in the strip without it, of the tab that follows.
    size_t ms_after_close(WKWebView* closed) {
        const auto opener = ms_opener.find(ms_id(closed));
        return tab_order::after_close(ms_strip(closed), index_of(closed), opener == ms_opener.end() ? 0 : opener->second,
                                      config.tab_after_close);
    }
    void ms_tab_removed(WKWebView* wv) {
        const uint64_t id = ms_id(wv);
        ms_tabs.erase(id);
        ms_opener.erase(id);
        ms_shown.erase(id);
    }

    // ----- Settings buttons and perow://about/ -----
    void ms_startup_from_tabs(WKWebView* self_view) {
        std::vector<startup_pages::OpenTab> open;
        for (size_t i = 0; i < tabs.size(); ++i)
            open.push_back({life_session_address(tabs[i]), tab_isolated[i] || tab_tor[i] || tab_goudp[i] != nil, tabs[i] == self_view});
        const startup_pages::FromTabs got = startup_pages::from_open_tabs(open, config.tor_whole_browser);
        show_toast(startup_pages::result_text(got.urls.size(), got.candidates));
        if (got.urls.empty()) return;  // the old list stays
        startup_pages::store(config, startup_pages::serialize(got.urls));
        config.save();
        [self_view reload];
    }
    // Developer builds only (HOREYEUS_DEV), as on Linux.
    void ms_beta_preset(const std::string& id) {
        const beta::Preset* p = beta::find_preset(id);
        if (!p) { show_toast("Unknown beta layout option."); return; }
        const std::string code = config.beta.apply_preset(id);
        if (!code.empty()) config.import_shared_theme(code, true);
        config.save();
        apply_layout();
        sync_theme_to_tabs();
        reload_reskin_pages();
        show_toast(std::string("BETA LAYOUT -> ") + p->name);
    }
    std::string ms_about_html() {
        int extensions_on = 0;
        for (const auto& e : extensions.all()) extensions_on += e.enabled ? 1 : 0;
        NSString* version = [[NSBundle bundleForClass:[WKWebView class]] objectForInfoDictionaryKey:@"CFBundleVersion"];
        const std::string engine = version.length ? "WebKit " + std::string(version.UTF8String ?: "") : std::string("WebKit");
        return about_page_html(collect(config, extensions_on, engine, "AppKit", ""), config);
    }
