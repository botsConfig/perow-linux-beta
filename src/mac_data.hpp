// Saved data and history on macOS (by roman a. s. arco): "Stay signed in", a saved session's cookies, the remembered
// downloads and what the history and passwords pages ask to remove. Included inside BrowserApp::Impl
// (browser_ui_macos.mm); the rules without Apple classes are in mac_data_rules.hpp, the Windows twin is win_kept.hpp.
// Tabs keep their cookies in memory only, so what the user chose is written by this code and put back at the next
// start. Only the shared data store takes part: isolated, Tor and goudp tabs have stores of their own, and with Tor for
// the whole browser nothing is read or stored. Everything runs on the main thread.

    kept_cookies::Store md_base;  // per site, the cookies this window last read or wrote
    enum class MdKept { Idle, Loading, Done };
    MdKept md_state = MdKept::Idle;
    NSMutableArray<dispatch_block_t>* md_waiting = nil;  // pages that load once the kept cookies are back
    std::set<std::string> md_pages;                      // hosts whose stored page storage is not put back yet
    download_log::Window md_downloads_log;

    bool md_shared(WKWebView* wv) const { return wv && wv.configuration.websiteDataStore == shared_store; }
    // The host of the website in a view, "" for a built-in page, an unloaded tab or none.
    static std::string md_host(WKWebView* wv) {
        NSString* url = wv.URL.absoluteString;
        return url ? PrivacyManager::extract_site_host(std::string(url.UTF8String ?: "")) : std::string();
    }
    void md_toast(const std::string& text) { show_toast(ui_i18n::say(text)); }

    // ==================== THE STORE'S COOKIES AS PLAIN VALUES ====================
    static kept_cookies::Cookie md_plain(NSHTTPCookie* ck) {
        kept_cookies::Cookie c;
        c.name = ck.name.UTF8String ?: "";
        c.value = ck.value.UTF8String ?: "";
        c.domain = ck.domain.UTF8String ?: "";
        c.path = ck.path.length ? ck.path.UTF8String ?: "/" : "/";
        if (!ck.isSessionOnly && ck.expiresDate)
            c.expires = std::max<int64_t>(1, static_cast<int64_t>(ck.expiresDate.timeIntervalSince1970));
        c.secure = ck.isSecure;
        c.http_only = ck.isHTTPOnly;
        NSString* same = ck.sameSitePolicy;
        c.same_site = [same isEqualToString:NSHTTPCookieSameSiteStrict] ? 2 : [same isEqualToString:NSHTTPCookieSameSiteLax] ? 1 : 0;
        return c;
    }
    static std::vector<kept_cookies::Cookie> md_plain_all(NSArray<NSHTTPCookie*>* cookies) {
        std::vector<kept_cookies::Cookie> out;
        for (NSHTTPCookie* ck in cookies) out.push_back(md_plain(ck));
        return out;
    }
    // nil when WebKit's cookie cannot be made exactly as stored.
    static NSHTTPCookie* md_native(const kept_cookies::Cookie& c) {
        NSString* name = [NSString stringWithUTF8String:c.name.c_str()];
        NSString* value = [NSString stringWithUTF8String:c.value.c_str()];
        NSString* domain = [NSString stringWithUTF8String:c.domain.c_str()];
        NSString* path = [NSString stringWithUTF8String:c.path.c_str()];
        if (!name || !value || !domain || !path) return nil;
        NSMutableDictionary<NSHTTPCookiePropertyKey, id>* p = [NSMutableDictionary dictionary];
        p[NSHTTPCookieName] = name;
        p[NSHTTPCookieValue] = value;
        p[NSHTTPCookieDomain] = domain;  // without a leading dot it stays a cookie of that host alone
        p[NSHTTPCookiePath] = path;
        if (c.expires > 0)
            p[NSHTTPCookieExpires] =
                [NSDate dateWithTimeIntervalSince1970:static_cast<NSTimeInterval>(std::min<int64_t>(c.expires, 253402300799))];
        if (c.secure) p[NSHTTPCookieSecure] = @"TRUE";
        if (c.http_only) p[@"HttpOnly"] = @"TRUE";  // Foundation has no constant for this key
        if (c.same_site == 2) p[NSHTTPCookieSameSitePolicy] = NSHTTPCookieSameSiteStrict;
        else if (c.same_site == 1) p[NSHTTPCookieSameSitePolicy] = NSHTTPCookieSameSiteLax;
        NSHTTPCookie* ck = [NSHTTPCookie cookieWithProperties:p];
        // Never weaker than it was: a cookie that page scripts could now read is left out.
        return ck && (!c.http_only || ck.isHTTPOnly) ? ck : nil;
    }
    // `then` runs once the returned block was called `n` times (n > 0).
    static dispatch_block_t md_after(size_t n, dispatch_block_t then) {
        auto left = std::make_shared<size_t>(n);
        return ^{ if (--*left == 0 && then) then(); };
    }
    static void md_add(WKHTTPCookieStore* store, const std::vector<kept_cookies::Cookie>& cookies, dispatch_block_t then) {
        NSMutableArray<NSHTTPCookie*>* made = [NSMutableArray array];
        for (const kept_cookies::Cookie& c : cookies)
            if (NSHTTPCookie* ck = md_native(c)) [made addObject:ck];
        if (!made.count) { then(); return; }
        dispatch_block_t one = md_after(made.count, then);
        for (NSHTTPCookie* ck in made) [store setCookie:ck completionHandler:one];
    }

    // ==================== AT THE START ====================
    // A website of the shared store waits until the kept sign-ins are back. True: held, `go` runs later (once).
    bool md_hold(WKWebView* wv, NSURL* url, dispatch_block_t go) {
        NSString* scheme = url.scheme.lowercaseString;
        const bool web = [scheme isEqualToString:@"https"] || [scheme isEqualToString:@"http"];
        if (md_state == MdKept::Done || !web || !md_shared(wv)) return false;
        if (md_state == MdKept::Idle) md_load();
        if (md_state == MdKept::Done) return false;  // there was nothing to bring back
        if (!md_waiting) md_waiting = [NSMutableArray array];
        [md_waiting addObject:[go copy]];
        return true;
    }
    void md_done() {
        if (md_state == MdKept::Done) return;
        md_state = MdKept::Done;
        NSArray<dispatch_block_t>* waiting = md_waiting;
        md_waiting = nil;
        for (dispatch_block_t go in waiting) go();
    }
    void md_load() {
        md_state = MdKept::Loading;
        const std::string dir = privacy.saved_dir();
        if (dir.empty() || config.tor_whole_browser) { md_done(); return; }
        const auto list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        if (!list) { md_done(); return; }
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        const auto session = kept_storage::read_session_cookies(dir, now);  // "Save all session data"
        const auto text = kept_cookies::read_text(kept_cookies::file_in(dir));
        if (!text || (list->empty() && session.empty())) { md_done(); return; }

        privacy.refresh_saved_sites();
        for (const std::string& host : privacy.saved_sites())
            if (!kept_cookies::site_for(host, *list).empty() && !kept_storage::read_storage(dir, host).empty()) md_pages.insert(host);
        md_attach_all();

        const kept_cookies::Store file = kept_cookies::without_expired(kept_cookies::parse(*text), now);
        kept_cookies::StartFacts facts;
        facts.tabs_file = kept_storage::copy_kind(dir) == kept_storage::Copy::Session;
        const std::vector<std::string> sites = *list;
        auto guard = alive;
        // The pages load even when the store does not answer.
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            if (guard->load()) md_done();
        });
        WKHTTPCookieStore* store = shared_store.httpCookieStore;
        md_add(store, session, ^{
            if (!guard->load()) return;
            [store getAllCookies:^(NSArray<NSHTTPCookie*>* live) {
                if (!guard->load()) return;
                const kept_cookies::StartPlan plan = kept_cookies::plan_start(file, md_plain_all(live), sites, facts);
                NSMutableArray<NSHTTPCookie*>* gone = [NSMutableArray array];
                for (NSHTTPCookie* ck in live)
                    for (const kept_cookies::Cookie& c : plan.remove)
                        if (kept_cookies::same_cookie(md_plain(ck), c)) { [gone addObject:ck]; break; }
                const std::vector<kept_cookies::Cookie> add = plan.add;
                dispatch_block_t removed = ^{
                    if (!guard->load()) return;
                    md_add(store, add, ^{
                        if (!guard->load()) return;
                        // Read again: once this answers, the changes are in the store and the pages may load.
                        [store getAllCookies:^(NSArray<NSHTTPCookie*>* after) {
                            if (!guard->load()) return;
                            const int64_t then = static_cast<int64_t>(std::time(nullptr));
                            const kept_cookies::Store mine = kept_cookies::by_site(md_plain_all(after), sites, then);
                            for (const std::string& site : sites)
                                if (file.sites.count(site)) md_base.sites[site] = kept_cookies::cookies_of(mine, site);
                            md_done();
                        }];
                    });
                };
                if (!gone.count) { removed(); return; }
                dispatch_block_t one = md_after(gone.count, removed);
                for (NSHTTPCookie* ck in gone) [store deleteCookie:ck completionHandler:one];
            }];
        });
    }

    // The stored page storage goes into its own site's pages until that site has loaded once in this run: after that,
    // what the site says counts (a sign-out stays one). A view's scripts cannot be removed one by one.
    void md_attach(WKUserContentController* ucc) {
        NSMutableArray<WKUserScript*>* others = [NSMutableArray array];
        bool had = false;
        for (WKUserScript* script in ucc.userScripts) {
            if ([script.source hasPrefix:[NSString stringWithUTF8String:mac_data::kScriptMark]]) had = true;
            else [others addObject:script];
        }
        if (had) {
            [ucc removeAllUserScripts];
            for (WKUserScript* script in others) [ucc addUserScript:script];
        }
        const std::string js = mac_data::restore_script(privacy, md_pages);
        NSString* source = js.empty() ? nil : [NSString stringWithUTF8String:js.c_str()];
        if (!source) return;
        [ucc addUserScript:[[WKUserScript alloc] initWithSource:source
                                                  injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                               forMainFrameOnly:NO]];
    }
    void md_attach_all() {
        for (WKWebView* wv : tabs)
            if (md_shared(wv)) md_attach(wv.configuration.userContentController);
    }
    void md_page_loaded(WKWebView* wv) {
        if (md_shared(wv) && !p3::view_shows_error_page(wv) && md_pages.erase(md_host(wv))) md_attach_all();
    }
    void md_forget_pages(const std::string& site) {  // "": every site
        if (mac_data::forget_pending(md_pages, site)) md_attach_all();
    }

    // ==================== STORING ====================
    static void md_read_page(WKWebView* wv, const std::string& host, std::function<void(const std::string&)> done) {
        const std::string js = mac_data::read_storage_script(host);
        WKWebView* held = wv;  // until it has answered
        [wv evaluateJavaScript:[NSString stringWithUTF8String:js.c_str()]
             completionHandler:^(id result, NSError* error) {
                 (void)held;
                 (void)error;
                 done([result isKindOfClass:[NSString class]] ? std::string(((NSString*)result).UTF8String ?: "") : std::string());
             }];
    }
    // The cookies and page storage of the chosen sites go to disk. True: still reading, `then` runs when it is over.
    bool md_store(dispatch_block_t then = nil) {
        const std::string dir = privacy.saved_dir();
        std::optional<std::vector<std::string>> list;
        if (!dir.empty() && !config.tor_whole_browser && md_state == MdKept::Done)
            list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        std::error_code ec;
        if (!list || (list->empty() && !std::filesystem::exists(kept_cookies::file_in(dir), ec))) return false;
        privacy.refresh_saved_sites();
        std::vector<std::pair<WKWebView*, std::string>> pages;
        for (WKWebView* wv : tabs) {
            const std::string host = md_host(wv);
            if (md_shared(wv) && !host.empty() && !md_pages.count(host) && privacy.is_site_saved(host) &&
                !kept_cookies::site_for(host, *list).empty())
                pages.emplace_back(wv, host);
        }
        dispatch_block_t answered = md_after(1 + pages.size(), then);
        const unsigned generation = kept_cookies::generation();
        auto guard = alive;
        [shared_store.httpCookieStore getAllCookies:^(NSArray<NSHTTPCookie*>* cookies) {
            if (guard->load() && generation == kept_cookies::generation())
                kept_cookies::store_now(dir, config.config_path(), config.cookie_keep_sites, md_plain_all(cookies), md_base,
                                        static_cast<int64_t>(std::time(nullptr)));
            answered();
        }];
        for (const auto& page : pages) {
            const std::string host = page.second;
            md_read_page(page.first, host, [guard, dir, host, generation, answered](const std::string& json) {
                if (guard->load() && generation == kept_cookies::generation()) kept_storage::update_storage(dir, host, json);
                answered();
            });
        }
        return true;
    }
    // A tab is about to close. The last ordinary one takes its page's storage with it, so that is read now.
    void md_tab_closing(WKWebView* wv) {
        const std::string host = md_host(wv), dir = privacy.saved_dir();
        if (!md_shared(wv) || host.empty() || dir.empty() || config.tor_whole_browser || md_state != MdKept::Done ||
            md_pages.count(host))
            return;
        for (WKWebView* other : tabs)
            if (other != wv && md_shared(other) && !md_host(other).empty()) return;
        const auto list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        privacy.refresh_saved_sites();
        if (!list || !privacy.is_site_saved(host) || kept_cookies::site_for(host, *list).empty()) return;
        const unsigned generation = kept_cookies::generation();
        auto guard = alive;
        md_read_page(wv, host, [guard, dir, host, generation](const std::string& json) {
            if (guard->load() && generation == kept_cookies::generation()) kept_storage::update_storage(dir, host, json);
        });
    }
    // At quit. True: still reading, `done` is called once when it is over, after at most 2 seconds.
    bool md_quit(dispatch_block_t done) {
        save_later::run();  // the list of sites may still wait to be written
        const std::string dir = privacy.saved_dir();
        const bool erase = config.clear_cookies_on_exit;  // the cookie files of a saved session
        auto answered = std::make_shared<bool>(false);
        dispatch_block_t finish = ^{
            if (*answered) return;
            *answered = true;
            if (erase) kept_cookies::remove_saved_cookie_files(dir);
            done();
        };
        if (!md_store(finish)) {
            if (erase) kept_cookies::remove_saved_cookie_files(dir);
            return false;
        }
        // A common-modes timer: it also fires in the run loop mode AppKit waits in.
        NSTimer* limit = [NSTimer timerWithTimeInterval:2.0 repeats:NO block:^(NSTimer* timer) { finish(); }];
        [[NSRunLoop currentRunLoop] addTimer:limit forMode:NSRunLoopCommonModes];
        return true;
    }

    // ==================== THE CHOICE ====================
    // Switches one site (a base domain) and returns the message for the user.
    std::string md_set_site(const std::string& site, bool on) {
        if (!kept_cookies::set_site(config, privacy, config.config_path(), site, on)) return kept_cookies::kListNotSaved;
        md_base.sites.erase(site);
        if (!on) {
            kept_storage::remove_storage(privacy.saved_dir(), site);
            md_forget_pages(site);
            return kept_cookies::forgets_message(site);
        }
        auto guard = alive;
        for (WKWebView* wv : tabs) {  // switched on: the open pages' storage is copied too
            const std::string host = md_host(wv);
            if (!md_shared(wv) || config.tor_whole_browser || host.empty() || kept_cookies::site_for(host, {site}).empty()) continue;
            md_read_page(wv, host, [this, guard, host, site](const std::string& json) {
                if (guard->load() && !json.empty() && kept_cookies::is_on(config, privacy, config.config_path(), site))
                    privacy.save_site_data(host, json);
            });
        }
        md_store();
        return kept_cookies::stays_message(site);
    }
    bool md_tor_tab(WKWebView* wv) const {
        const size_t i = index_of(wv);
        return config.tor_whole_browser || (i < tabs.size() && tab_tor[i]);
    }
    bool md_site_on(const std::string& host) {
        return kept_cookies::is_on(config, privacy, config.config_path(), site_modes::base_domain(host));
    }
    // The menu's switch for the website in `wv`.
    void md_toggle(WKWebView* wv) {
        if (!wv) return;
        const std::string host = md_host(wv);
        const std::string why = mac_data::refusal(md_tor_tab(wv), !md_shared(wv), host);
        if (!why.empty()) { md_toast(why); return; }
        md_toast(md_set_site(site_modes::base_domain(host), !md_site_on(host)));
    }
    // The main menu's row of that switch.
    void md_menu_row(WKWebView* wv, NSMenuItem* item) {
        const std::string host = md_host(wv);
        const mac_data::MenuRow row = mac_data::menu_row(md_tor_tab(wv), wv && !md_shared(wv), host);
        item.title = hy_mac_say(row.label);
        item.enabled = row.enabled ? YES : NO;
        item.state = row.enabled && md_site_on(host) ? NSControlStateValueOn : NSControlStateValueOff;
    }
    // The tab menu's row: "" where the switch cannot be used.
    std::string md_tab_row(WKWebView* wv) {
        const std::string host = md_host(wv);
        if (!md_shared(wv) || md_tor_tab(wv) || host.empty()) return {};
        const std::string site = site_modes::base_domain(host);
        return ui_i18n::say(md_site_on(host) ? "Forget sign-in on " + site + " when closing" : "Stay signed in on " + site);
    }
    // Settings -> Privacy: "site_save:", "site_remove:" and "site_clear_all:".
    void md_page_message(const std::string& msg) {
        if (msg == "site_clear_all:") {
            if (!kept_cookies::clear_list(config, privacy, config.config_path())) { md_toast(kept_cookies::kListNotSaved); return; }
            md_base.sites.clear();
            kept_storage::remove_storage(privacy.saved_dir(), "");
            md_forget_pages("");
            md_toast(kept_cookies::kListEmptied);
            return;
        }
        if (const auto choice = mac_data::site_choice(msg)) md_toast(md_set_site(choice->site, choice->on));
    }
    // A whole new list at once ("cfg_cookie_keep:").
    void md_replace_list(const std::string& raw) {
        kept_cookies::adopt_list(config, config.config_path());
        privacy.refresh_saved_sites();
        const auto before = kept_cookies::sites(config.cookie_keep_sites, privacy.saved_sites());
        const auto after = kept_cookies::sites(UserConfig::sanitize_cookie_keep_sites(raw), {});
        for (const std::string& site : before)
            if (!kept_cookies::listed(after, site)) md_set_site(site, false);
        for (const std::string& site : after)
            if (!kept_cookies::listed(before, site)) md_set_site(site, true);
    }

    // ==================== DELETING ====================
    // The stored sign-ins go from the disk at once; the sites stay on the list. `session_storage`: also what a saved
    // session's pages stored ("Delete browsing data").
    void md_forget_all(bool session_storage) {
        const std::string dir = privacy.saved_dir();
        const auto list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        if (!list || list->empty()) kept_cookies::remove_file(dir);
        else kept_cookies::drop_cookies(dir, *list, true);
        md_base.sites.clear();
        kept_storage::remove_storage(dir, "");
        md_forget_pages("");
        kept_storage::clear_session(dir, session_storage);
    }
    // The same for one site.
    void md_forget_site(const std::string& site) {
        const std::string dir = privacy.saved_dir();
        ++kept_cookies::generation();  // a store that waits is dropped
        const auto list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        if (list && kept_cookies::listed(*list, site)) kept_cookies::drop_cookies(dir, {site}, true);
        md_base.sites.erase(site);
        kept_storage::remove_storage(dir, site);
        md_forget_pages(site);
        kept_storage::forget_in_session(dir, site);
    }
    // "Forget this site".
    void md_forget_this_site(const std::string& host) {
        const std::string site = site_modes::base_domain(host);
        privacy.remove_saved_site(host);
        privacy.remove_saved_domain(site);
        md_forget_site(site);  // while the site is still on the list, where it is looked up
        forget_lists::forget(config, privacy, config.config_path(), site);
    }
    // "Save all session data": the cookies are in memory only, so they are written from the store.
    void md_save_session() {
        if (config.tor_whole_browser) return;
        const std::string dir = privacy.saved_dir();
        [shared_store.httpCookieStore getAllCookies:^(NSArray<NSHTTPCookie*>* cookies) {
            kept_storage::write_session_cookies(dir, md_plain_all(cookies));
        }];
    }

    // ==================== REMEMBERED DOWNLOADS ====================
    void md_start() {
        download_log::open(md_downloads_log, config, UserConfig::data_root_dir(), downloads, next_download_id);
        auto guard = alive;
        download_log::on_switched() = [this, guard](bool on) {
            if (!guard->load()) return;
            download_log::switched(md_downloads_log, on, UserConfig::data_root_dir());
            if (on) md_downloads_saved();
        };
    }
    // After every change of the download list's state.
    void md_downloads_saved() {
        download_log::changed(md_downloads_log, config, UserConfig::data_root_dir(), downloads, p2::g_download_private);
    }

    // ==================== HISTORY AND PASSWORDS PAGES ====================
    // The page takes the rows out itself; it is loaded again only when the history could not be changed.
    void md_history_remove(WKWebView* from, const std::string& msg) {
        const auto done = mac_data::remove_history(privacy, msg);
        if (!done) return;
        p3::history_cleared(this);
        if (!*done) {
            md_toast("The history could not be changed.");
            navigate_in(from, "perow://history/");
        }
    }
    // "Ask again" under "Sites PEROW does not ask about".
    void md_ask_again(WKWebView* from, const std::string& msg) {
        if (msg.size() <= 1024 && save_login::ask_again(config, page_actions::url_decode(msg.substr(19)))) config.save();
        navigate_in(from, "perow://passwords/");
    }
