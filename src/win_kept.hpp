// "Stay signed in" on Windows (by roman a. s. arco): the cookies of the chosen sites go through the engine's cookie
// manager, by the rules of kept_cookies.hpp; their page storage is the copy PrivacyManager keeps. Included inside
// BrowserApp::Impl (browser_ui_windows.cpp). Only the shared profile takes part: isolated, Tor and app-sandbox tabs
// never do, and with Tor for the whole browser nothing is read or stored.

    kept_cookies::Store ks_base;  // per site, the cookies this window last read or wrote
    enum class KsState { Idle, Loading, Done };
    KsState ks_state = KsState::Idle;
    std::vector<std::function<void()>> ks_waiting;  // tabs that load once the kept cookies are in the engine
    std::map<std::string, std::string> ks_pages;    // host -> stored page storage not put back yet
    std::map<int, std::wstring> ks_scripts;         // tab -> the script that puts it back
    ComPtr<ICoreWebView2CookieManager> ks_jar;
    bool ks_closed = false;

    static bool ks_shared(const WinTab* t) { return t && !t->isolated && !t->tor && !t->tor_view && !t->goudp_view; }

    ComPtr<ICoreWebView2CookieManager> ks_manager() {
        for (const auto& t : tabs) {
            ComPtr<ICoreWebView2_2> view;
            ComPtr<ICoreWebView2CookieManager> jar;
            if (ks_shared(t.get()) && t->webview && SUCCEEDED(t->webview.As(&view)) && view &&
                SUCCEEDED(view->get_CookieManager(&jar)) && jar) {
                ks_jar = jar;
                break;
            }
        }
        return ks_jar;  // also after the last ordinary tab was closed
    }

    // ==================== THE ENGINE'S COOKIES AS PLAIN VALUES ====================
    struct KsLive {
        std::vector<kept_cookies::Cookie> cookies;
        std::vector<ComPtr<ICoreWebView2Cookie>> raw;  // same order
    };
    static std::string ks_take(LPWSTR text) {
        std::string out = text ? to_utf8(text) : std::string();
        CoTaskMemFree(text);
        return out;
    }
    static void ks_read(ICoreWebView2CookieManager* jar, std::function<void(bool, const KsLive&)> done) {
        const HRESULT asked = jar->GetCookies(L"", Callback<ICoreWebView2GetCookiesCompletedHandler>(
            [done](HRESULT hr, ICoreWebView2CookieList* list) -> HRESULT {
                KsLive live;
                UINT n = 0;
                const bool ok = SUCCEEDED(hr) && list && SUCCEEDED(list->get_Count(&n));
                for (UINT i = 0; ok && i < n; ++i) {
                    ComPtr<ICoreWebView2Cookie> ck;
                    if (FAILED(list->GetValueAtIndex(i, &ck)) || !ck) continue;
                    kept_cookies::Cookie c;
                    LPWSTR text = nullptr;
                    ck->get_Name(&text); c.name = ks_take(text); text = nullptr;
                    ck->get_Value(&text); c.value = ks_take(text); text = nullptr;
                    ck->get_Domain(&text); c.domain = ks_take(text); text = nullptr;
                    ck->get_Path(&text); c.path = ks_take(text);
                    BOOL session = FALSE, secure = FALSE, http_only = FALSE;
                    double expires = 0;
                    ck->get_IsSession(&session);
                    ck->get_Expires(&expires);
                    ck->get_IsSecure(&secure);
                    ck->get_IsHttpOnly(&http_only);
                    COREWEBVIEW2_COOKIE_SAME_SITE_KIND same = COREWEBVIEW2_COOKIE_SAME_SITE_KIND_LAX;
                    ck->get_SameSite(&same);
                    if (!session) c.expires = expires > 1 ? static_cast<int64_t>(expires) : 1;
                    c.secure = secure == TRUE;
                    c.http_only = http_only == TRUE;
                    c.same_site = same == COREWEBVIEW2_COOKIE_SAME_SITE_KIND_NONE ? 0
                                  : same == COREWEBVIEW2_COOKIE_SAME_SITE_KIND_STRICT ? 2 : 1;
                    live.cookies.push_back(std::move(c));
                    live.raw.push_back(ck);
                }
                done(ok, live);
                return S_OK;
            }).Get());
        if (FAILED(asked)) done(false, KsLive{});
    }
    static void ks_add(ICoreWebView2CookieManager* jar, const kept_cookies::Cookie& c) {
        ComPtr<ICoreWebView2Cookie> ck;
        if (FAILED(jar->CreateCookie(to_wide(c.name).c_str(), to_wide(c.value).c_str(), to_wide(c.domain).c_str(),
                                     to_wide(c.path).c_str(), &ck)) || !ck)
            return;
        ck->put_IsSecure(c.secure ? TRUE : FALSE);
        ck->put_IsHttpOnly(c.http_only ? TRUE : FALSE);
        // "SameSite=None" is refused on a cookie that is not Secure.
        ck->put_SameSite(c.same_site == 2 ? COREWEBVIEW2_COOKIE_SAME_SITE_KIND_STRICT
                         : c.same_site == 0 && c.secure ? COREWEBVIEW2_COOKIE_SAME_SITE_KIND_NONE
                                                        : COREWEBVIEW2_COOKIE_SAME_SITE_KIND_LAX);
        if (c.expires > 0) ck->put_Expires(static_cast<double>(std::min<int64_t>(c.expires, 253402300799)));
        jar->AddOrUpdateCookie(ck.Get());
    }

    // ==================== AT THE START ====================
    // `go` loads the tab's page. The first ordinary tab brings the kept cookies back first; the others wait for that.
    void ks_gate(WinTab* t, std::function<void()> go) {
        if (ks_state == KsState::Done || !ks_shared(t)) { go(); return; }
        ks_waiting.push_back(std::move(go));
        if (ks_state == KsState::Idle) ks_load();
    }
    void ks_done() {
        if (ks_state == KsState::Done) return;
        ks_state = KsState::Done;
        KillTimer(hwnd, kKeptTimer);
        std::vector<std::function<void()>> waiting;
        waiting.swap(ks_waiting);
        for (const auto& go : waiting) go();
    }
    // The copy an earlier version made of the whole engine profile goes. Said once, only when a sign-in goes with it.
    void ks_drop_old_copy(const std::vector<std::string>& list, bool taken_over) {
        const std::string dir = privacy.saved_dir();
        const bool lost = !taken_over && kept_storage::copy_holds_storage_of(dir, list);
        if (kept_storage::remove_copy(dir) && lost) set_toast("You will be signed out of all websites.");
    }
    void ks_load() {
        ks_state = KsState::Loading;
        const ComPtr<ICoreWebView2CookieManager> jar = ks_manager();
        const std::string dir = privacy.saved_dir();
        if (!jar || dir.empty() || config.tor_whole_browser) { ks_done(); return; }
        const auto list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        if (!list) { ks_done(); return; }
        const kept_storage::Copy kind = kept_storage::copy_kind(dir);
        const bool old = kind == kept_storage::Copy::Old;
        bool old_cookies = false;  // the copy's cookies are in this run's profile (PrivacyManager::init_directories)
        std::error_code ec;
        for (const auto& name : kept_storage::engine_cookie_files())
            if (old && std::filesystem::is_regular_file(kept_storage::copy_dir(dir) / name, ec)) old_cookies = true;
        if (old && (list->empty() || !old_cookies)) ks_drop_old_copy(*list, false);
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        const auto session = kept_storage::read_session_cookies(dir, now);
        const auto text = kept_cookies::read_text(kept_cookies::file_in(dir));
        if (!text || (list->empty() && session.empty())) { ks_done(); return; }

        privacy.refresh_saved_sites();
        for (const std::string& host : privacy.saved_sites()) {
            if (kept_cookies::site_for(host, *list).empty()) continue;
            const std::string json = kept_storage::read_storage(dir, host);
            if (!json.empty()) ks_pages[host] = json;
        }

        SetTimer(hwnd, kKeptTimer, 3000, nullptr);  // the pages load even when the engine does not answer
        for (const auto& c : session) ks_add(jar.Get(), c);  // a session saved with "Save all session data"
        const kept_cookies::Store file = kept_cookies::without_expired(kept_cookies::parse(*text), now);
        kept_cookies::StartFacts facts;
        facts.cookie_copy = old && old_cookies && !list->empty();
        facts.tabs_file = kind == kept_storage::Copy::Session;
        std::shared_ptr<bool> ia = alive;
        const std::vector<std::string> sites = *list;
        ks_read(jar.Get(), [this, ia, jar, dir, sites, file, facts](bool ok, const KsLive& live) {
            if (!*ia) return;
            if (!ok) { ks_done(); return; }
            const kept_cookies::StartPlan plan = kept_cookies::plan_start(file, live.cookies, sites, facts);
            for (const kept_cookies::Cookie& gone : plan.remove)
                for (size_t i = 0; i < live.cookies.size(); ++i)
                    if (kept_cookies::same_cookie(live.cookies[i], gone)) jar->DeleteCookie(live.raw[i].Get());
            for (const kept_cookies::Cookie& c : plan.add) ks_add(jar.Get(), c);
            // Read again: once this answers, the changes above are in the store and the pages may load.
            const bool take_over = plan.old_copy;
            ks_read(jar.Get(), [this, ia, dir, sites, file, take_over](bool read, const KsLive& after) {
                if (!*ia) return;
                if (read) {
                    const int64_t then = static_cast<int64_t>(std::time(nullptr));
                    const kept_cookies::Store mine = kept_cookies::by_site(after.cookies, sites, then);
                    for (const std::string& site : sites)
                        if (file.sites.count(site)) ks_base.sites[site] = kept_cookies::cookies_of(mine, site);
                    // The older copy goes once what belonged to the chosen sites is stored; else the next start tries again.
                    if (take_over && kept_cookies::store_now(dir, config.config_path(), config.cookie_keep_sites, after.cookies,
                                                             ks_base, then))
                        ks_drop_old_copy(sites, true);
                }
                ks_done();
            });
        });
    }

    // The stored page storage goes into its own site's pages until that site has loaded once in this run: after
    // that, what the site says counts (a sign-out stays one).
    void ks_attach(WinTab* t) {
        if (!ks_shared(t) || !t->webview || ks_pages.empty()) return;
        std::string js;
        for (const auto& entry : ks_pages) js += privacy.build_site_storage_restore_script(entry.first);
        if (js.empty()) return;
        const int id = t->id;
        std::shared_ptr<bool> ta = t->alive, ia = alive;
        t->webview->AddScriptToExecuteOnDocumentCreated(
            to_wide(js).c_str(), Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                [this, id, ta, ia](HRESULT hr, LPCWSTR script) -> HRESULT {
                    if (*ia && *ta && SUCCEEDED(hr) && script) ks_scripts[id] = script;
                    return S_OK;
                }).Get());
    }
    void ks_detach() {
        for (const auto& [id, script] : ks_scripts)
            if (WinTab* x = find_tab_id(id); x && x->webview) x->webview->RemoveScriptToExecuteOnDocumentCreated(script.c_str());
        ks_scripts.clear();
        for (const auto& t : tabs) ks_attach(t.get());
    }
    void ks_loaded(WinTab* t) {
        if (ks_shared(t) && ks_pages.erase(PrivacyManager::extract_site_host(t->url))) ks_detach();
    }
    void ks_forget_pages(const std::string& site) {  // "": every site
        bool gone = false;
        for (auto it = ks_pages.begin(); it != ks_pages.end();) {
            if (site.empty() || !kept_cookies::site_for(it->first, {site}).empty()) { it = ks_pages.erase(it); gone = true; }
            else ++it;
        }
        if (gone) ks_detach();
    }

    // ==================== STORING ====================
    // What the page of an ordinary tab holds, "" when it is not that host's page (an error page, another address).
    void ks_page_storage(WinTab* t, const std::string& host, std::function<void(const std::string&)> done) {
        const std::string js = "(function(){try{return location.hostname==='" + host +
                               "'?JSON.stringify(localStorage||{}):'';}catch(_){return '';}})()";
        t->webview->ExecuteScript(to_wide(js).c_str(), Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [done](HRESULT hr, LPCWSTR result) -> HRESULT {
                std::string out;
                passkeys::Json v;
                if (SUCCEEDED(hr) && result && passkeys::json_parse(to_utf8(result), v) && v.is_string()) out = v.string;
                done(out);
                return S_OK;
            }).Get());
    }
    // The cookies and page storage of the chosen sites go to disk. `wait` holds the caller until then (at closing),
    // at most 2 seconds, with messages flowing. `then` runs once everything is read.
    void ks_store(bool wait, std::function<void()> then = {}) {
        const std::string dir = privacy.saved_dir();
        std::optional<std::vector<std::string>> list;
        if (!dir.empty() && !config.tor_whole_browser && ks_state == KsState::Done)
            list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        std::error_code ec;
        if (!list || (list->empty() && !std::filesystem::exists(kept_cookies::file_in(dir), ec))) {
            if (then) then();
            return;
        }
        auto pending = std::make_shared<int>(0);
        const auto answered = [pending, then]() { if (--*pending == 0 && then) then(); };
        std::shared_ptr<bool> ia = alive;
        const unsigned generation = kept_cookies::generation();
        if (const ComPtr<ICoreWebView2CookieManager> jar = ks_manager()) {
            ++*pending;
            ks_read(jar.Get(), [this, ia, dir, generation, answered](bool ok, const KsLive& live) {
                if (ok && *ia && generation == kept_cookies::generation())
                    kept_cookies::store_now(dir, config.config_path(), config.cookie_keep_sites, live.cookies, ks_base,
                                            static_cast<int64_t>(std::time(nullptr)));
                answered();
            });
        }
        privacy.refresh_saved_sites();
        for (const auto& t : tabs) {
            if (!ks_shared(t.get()) || !t->webview || t->internal_doc) continue;
            const std::string host = PrivacyManager::extract_site_host(t->url);
            if (host.empty() || ks_pages.count(host) || !privacy.is_site_saved(host) ||
                kept_cookies::site_for(host, *list).empty())
                continue;
            ++*pending;
            ks_page_storage(t.get(), host, [ia, dir, host, generation, answered](const std::string& json) {
                if (*ia && generation == kept_cookies::generation()) kept_storage::update_storage(dir, host, json);
                answered();
            });
        }
        if (*pending == 0 && then) then();
        if (!wait) return;
        const ULONGLONG deadline = GetTickCount64() + 2000;
        while (*pending > 0 && GetTickCount64() < deadline) {
            MSG msg;
            if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
            else MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
        }
    }
    // Closes a tab's engine view. The last ordinary one is the only way to the cookies and its page's storage (the
    // cookie manager of a closed view answers no more), so it goes after what the chosen sites hold was read.
    void ks_close_view(WinTab* t) {
        const ComPtr<ICoreWebView2Controller> view = t->controller;
        if (!view) return;
        bool last = ks_shared(t) && !ks_closed;
        for (const auto& o : tabs)
            if (o.get() != t && ks_shared(o.get()) && o->webview) last = false;
        if (!last) { view->Close(); return; }
        view->put_IsVisible(FALSE);
        // Closed from the message loop: closing a view inside one of its own answers crashes the engine's loader.
        ks_store(false, [this, view]() { post_ui([view]() { view->Close(); }); });
    }
    // The window is closing, while its tabs are still there.
    void ks_close() {
        if (ks_closed) return;
        ks_closed = true;
        save_later::run();  // the list of sites may still wait to be written
        ks_store(true);
        if (config.clear_cookies_on_exit) kept_cookies::remove_saved_cookie_files(privacy.saved_dir());
    }

    // ==================== THE CHOICE ====================
    // Switches one site (a base domain) and returns the message for the user.
    std::string ks_set_site(const std::string& site, bool on) {
        if (!kept_cookies::set_site(config, privacy, config.config_path(), site, on)) return kept_cookies::kListNotSaved;
        ks_base.sites.erase(site);
        if (!on) {
            kept_storage::remove_storage(privacy.saved_dir(), site);
            ks_forget_pages(site);
            return kept_cookies::forgets_message(site);
        }
        std::shared_ptr<bool> ia = alive;
        for (const auto& t : tabs) {  // switched on: the open pages' storage is copied too
            if (!ks_shared(t.get()) || !t->webview || t->internal_doc || config.tor_whole_browser) continue;
            const std::string host = PrivacyManager::extract_site_host(t->url);
            if (host.empty() || kept_cookies::site_for(host, {site}).empty()) continue;
            ks_page_storage(t.get(), host, [this, ia, host, site](const std::string& json) {
                if (*ia && !json.empty() && kept_cookies::is_on(config, privacy, config.config_path(), site))
                    privacy.save_site_data(host, json);
            });
        }
        ks_store(false);
        return kept_cookies::stays_message(site);
    }
    // The menu's switch for the website in `t`.
    void ks_toggle(WinTab* t) {
        if (!t) return;
        if (t->tor || config.tor_whole_browser) { set_toast("Nothing is kept while Tor is on."); return; }
        if (t->isolated) { set_toast("Isolated tabs always forget your sign-ins."); return; }
        const std::string host = t->internal_doc ? std::string() : PrivacyManager::extract_site_host(t->url);
        if (host.empty()) { set_toast("Open a website first, then choose Stay signed in."); return; }
        const std::string site = site_modes::base_domain(host);
        set_toast(ks_set_site(site, !kept_cookies::is_on(config, privacy, config.config_path(), site)));
    }
    // The menu row of that switch.
    std::pair<std::string, bool> ks_menu_row() {
        if (config.tor_whole_browser || (cur && cur->tor)) return {"Stay signed in (not while Tor is on)", false};
        if (cur && cur->isolated) return {"Stay signed in (not in isolated tabs)", false};
        const std::string host = cur && !cur->internal_doc ? PrivacyManager::extract_site_host(cur->url) : std::string();
        if (host.empty()) return {"Stay signed in (open a website first)", false};
        const std::string site = site_modes::base_domain(host);
        return {"Stay signed in on " + site, kept_cookies::is_on(config, privacy, config.config_path(), site)};
    }
    // The tab menu's row, only where the switch can be used.
    void ks_tab_menu_row(WinTab* t) {
        if (!ks_shared(t) || config.tor_whole_browser || t->internal_doc) return;
        const std::string host = PrivacyManager::extract_site_host(t->url);
        if (host.empty()) return;
        const std::string site = site_modes::base_domain(host);
        const bool on = kept_cookies::is_on(config, privacy, config.config_path(), site);
        ctx_add(to_wide(on ? "Forget sign-in on " + site + " when closing" : "Stay signed in on " + site),
                [this, site, on]() { set_toast(ks_set_site(site, !on)); });
    }
    // Settings -> Privacy: "site_save:", "site_remove:" and "site_clear_all:".
    void ks_page_message(const std::string& msg) {
        if (msg == "site_clear_all:") {
            if (!kept_cookies::clear_list(config, privacy, config.config_path())) { set_toast(kept_cookies::kListNotSaved); return; }
            ks_base.sites.clear();
            kept_storage::remove_storage(privacy.saved_dir(), "");
            ks_forget_pages("");
            set_toast(kept_cookies::kListEmptied);
            return;
        }
        const bool on = msg.rfind("site_save:", 0) == 0;
        std::string host = msg.substr(on ? 10 : 12);
        host.erase(0, host.find_first_not_of(" \t\r\n"));
        host.erase(host.find_last_not_of(" \t\r\n") + 1);
        if (!host.empty()) set_toast(ks_set_site(site_modes::base_domain(host), on));
    }
    // A whole new list at once ("cfg_cookie_keep:").
    void ks_replace_list(const std::string& raw) {
        kept_cookies::adopt_list(config, config.config_path());
        privacy.refresh_saved_sites();
        const auto before = kept_cookies::sites(config.cookie_keep_sites, privacy.saved_sites());
        const auto after = kept_cookies::sites(UserConfig::sanitize_cookie_keep_sites(raw), {});
        for (const std::string& site : before)
            if (!kept_cookies::listed(after, site)) ks_set_site(site, false);
        for (const std::string& site : after)
            if (!kept_cookies::listed(before, site)) ks_set_site(site, true);
    }

    // ==================== DELETING ====================
    // The stored sign-ins go from the disk at once; the sites stay on the list. `session_storage`: also what a saved
    // session's pages stored ("Delete browsing data").
    void ks_forget_all(bool session_storage) {
        const std::string dir = privacy.saved_dir();
        const auto list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        if (!list || list->empty()) kept_cookies::remove_file(dir);
        else kept_cookies::drop_cookies(dir, *list, true);
        ks_base.sites.clear();
        kept_storage::remove_storage(dir, "");
        ks_forget_pages("");
        kept_storage::clear_session(dir, session_storage);
    }
    // The same for one site.
    void ks_forget_site(const std::string& site) {
        const std::string dir = privacy.saved_dir();
        ++kept_cookies::generation();  // a store that waits is dropped
        const auto list = kept_cookies::list_on_disk(dir, config.config_path(), config.cookie_keep_sites);
        if (list && kept_cookies::listed(*list, site)) kept_cookies::drop_cookies(dir, {site}, true);
        ks_base.sites.erase(site);
        kept_storage::remove_storage(dir, site);
        ks_forget_pages(site);
        kept_storage::forget_in_session(dir, site);
    }
    // "Save all session data": the cookies too, as the engine's own file cannot be copied while it runs.
    void ks_save_session() {
        const ComPtr<ICoreWebView2CookieManager> jar = ks_manager();
        if (!jar || config.tor_whole_browser) return;
        const std::string dir = privacy.saved_dir();
        ks_read(jar.Get(), [dir](bool ok, const KsLive& live) {
            if (ok) kept_storage::write_session_cookies(dir, live.cookies);
        });
    }
