// Tor tabs and "Tor for the whole browser" on Windows (by roman a. s. arco): the tabs' side of win_tor.hpp.
// Included inside BrowserApp::Impl (browser_ui_windows.cpp). A view belongs to one engine for its whole life: a
// tab that goes over Tor, or stops doing so, gets a new view, and its back/forward list starts again. A website is
// never loaded by the wrong engine, and with Tor gone pages fail: nothing goes direct.

    win_tor::Engines tor_engines;
    bool tor_source = false;            // the page being listened to is a Tor tab's: what it opens is one too
    std::set<std::string> tor_hosts;    // websites of Tor tabs in this run: nothing asks them directly
    std::set<uint64_t> private_downloads;  // downloads of Tor and isolated tabs: never retried elsewhere
    std::set<uint64_t> tor_downloads;      // downloads that go through Tor

    struct TorSource {
        bool& flag;
        const bool was;
        TorSource(Impl* app, const WinTab* t) : flag(app->tor_source), was(flag) { flag = was || (t && t->tor); }
        ~TorSource() { flag = was; }
        TorSource(const TorSource&) = delete;
        TorSource& operator=(const TorSource&) = delete;
    };

    bool wants_tor(const WinTab* t) const { return t && (t->tor || config.tor_whole_browser); }
    TorStatus tor_check() const { return win_tor::find(config.tor_socks_port); }

    // The proxy of a request the program makes itself for a Tor page, or "" when Tor is not there (then: no request).
    std::string tor_curl_proxy() const {
        const TorStatus st = tor_check();
        return st.running ? "socks5h://127.0.0.1:" + std::to_string(st.port) : std::string();
    }

    // Runs `then` with the Tor engine of `port`, or with nullptr when there is no safe one.
    void tor_with_engine(int port, win_tor::Engines::Ready then) {
        std::shared_ptr<bool> ia = alive;
        tor_engines.with(port, to_wide(privacy.session_dir()), hwnd, kMsgRunFn,
                         [ia, then = std::move(then)](ICoreWebView2Environment* e) { if (*ia) then(e); });
    }

    // A view in an InPrivate profile of the Tor engine. False: it could not be asked for, and `done` is never called.
    bool tor_view_in(ICoreWebView2Environment* e, HWND parent, const std::wstring& profile,
                     ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* done) {
        ComPtr<ICoreWebView2Environment> base(e);
        ComPtr<ICoreWebView2Environment10> e10;
        ComPtr<ICoreWebView2ControllerOptions> opt;
        return e && SUCCEEDED(base.As(&e10)) && e10 && SUCCEEDED(e10->CreateCoreWebView2ControllerOptions(&opt)) && opt &&
               SUCCEEDED(opt->put_ProfileName(profile.c_str())) && SUCCEEDED(opt->put_IsInPrivateModeEnabled(TRUE)) &&
               SUCCEEDED(e10->CreateCoreWebView2ControllerWithOptions(parent, opt.Get(), done));
    }

    // No safe engine: the tab stays empty. The ordinary engine is never used instead.
    void tor_no_view(WinTab* t) {
        t->finish_opener(nullptr);
        if (!engine_ok) {  // the window itself is fine: no "the page engine does not start"
            KillTimer(hwnd, kEngineTimer);
            if (engine_lbl) ShowWindow(engine_lbl, SW_HIDE);
        }
        set_toast("Tor is not ready. Nothing was loaded.");
    }

    // create_controller() for a tab that goes over Tor.
    void tor_create_controller(WinTab* t, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* done) {
        if (t->profile.empty()) t->profile = new_profile();
        if (!t->tor_port) t->tor_port = tor_check().port;  // not found: the port of Settings, where nothing gets through
        ComPtr<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> keep(done);
        std::shared_ptr<bool> ta = t->alive;
        tor_with_engine(t->tor_port, [this, t, ta, keep](ICoreWebView2Environment* e) {
            if (*ta && !tor_view_in(e, hwnd, t->profile, keep.Get())) tor_no_view(t);
        });
    }

    // The browser's own views (side panel, AI panel): with Tor for the whole browser they are made by the Tor engine
    // too, so no ordinary engine has to run then.
    void own_view(HWND parent, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* done) {
        if (!config.tor_whole_browser) { env->CreateCoreWebView2Controller(parent, done); return; }
        ComPtr<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> keep(done);
        tor_with_engine(tor_check().port, [this, parent, keep](ICoreWebView2Environment* e) {
            if (!tor_view_in(e, parent, L"perow-own", keep.Get())) keep->Invoke(E_FAIL, nullptr);
        });
    }

    // setup_tab(): the tab's mode changed while its view was being made. The view is dropped and made anew.
    bool tor_stale_view(WinTab* t, ICoreWebView2Controller* ctrl) {
        if (t->tor_view == wants_tor(t)) return false;
        ctrl->Close();
        t->finish_opener(nullptr);
        recreate_view(t, false);
        return true;
    }

    // setup_tab() of a Tor view: nothing of the engine asks a service about the page, and no link starts a program.
    void tor_setup_view(WinTab* t) {
        if (!t->tor_view || !t->webview) return;
        ComPtr<ICoreWebView2Settings> st;
        if (SUCCEEDED(t->webview->get_Settings(&st)) && st) {
            ComPtr<ICoreWebView2Settings4> s4;
            ComPtr<ICoreWebView2Settings8> s8;
            if (SUCCEEDED(st.As(&s4)) && s4) { s4->put_IsGeneralAutofillEnabled(FALSE); s4->put_IsPasswordAutosaveEnabled(FALSE); }
            if (SUCCEEDED(st.As(&s8)) && s8) s8->put_IsReputationCheckingRequired(FALSE);  // SmartScreen sends addresses
        }
        ComPtr<ICoreWebView2_18> w18;
        EventRegistrationToken token{};
        if (SUCCEEDED(t->webview.As(&w18)) && w18)
            w18->add_LaunchingExternalUriScheme(Callback<ICoreWebView2LaunchingExternalUriSchemeEventHandler>(
                [](ICoreWebView2*, ICoreWebView2LaunchingExternalUriSchemeEventArgs* args) -> HRESULT {
                    args->put_Cancel(TRUE);  // another program would connect past Tor
                    return S_OK;
                }).Get(), &token);
    }

    // recreate_view(): what belonged to the old view goes; on the way into or out of Tor also the back/forward list.
    void tor_leave_view(WinTab* t) {
        if (t->tor_view == wants_tor(t)) return;
        vc_closing(t);
        pt_closing(t);
        vt_forget(t);
        pl_forget(t);
        perm_drop_view(t);
        t->trail = port::TabTrail{};
        if (!wants_tor(t)) t->tor_port = 0;
    }

    // navigate_tab(), before anything is loaded. False: the tab gets another view, which then opens the address.
    // `u` becomes the "Tor blocked" page when Tor does not answer.
    bool tor_gate(WinTab* t, std::string& u) {
        const bool tor = wants_tor(t);
        int port = 0;
        if (!tor && u != "perow://tor-blocked/") t->pending_tor_url.clear();  // nothing is held back any more
        if (onion::blocked(u, tor)) {  // a link, a typed address, a restored tab, Tor just turned off
            t->pending_tor_url = u;
            u = "perow://tor-blocked/";
        }
        if (tor && u.rfind("perow://", 0) != 0) {
            const TorStatus st = tor_check();
            if (st.running) port = st.port;
            else {
                t->pending_tor_url = u;
                set_toast(st.message);
                u = "perow://tor-blocked/";
            }
        }
        if (!t->webview || (t->tor_view == tor && (!port || port == t->tor_port))) return true;
        t->url = u;
        t->string_nav = false;
        t->tor_port = 0;
        if (t->tor_view && tor) t->tor_view = false;  // another port: another engine
        recreate_view(t, false);
        return false;
    }

    // "Tor blocked" for a tab whose page could not go through Tor.
    void tor_block(WinTab* t, const std::string& url) {
        t->pending_tor_url = url;
        set_toast(tor_check().message);
        navigate_tab(t, "perow://tor-blocked/");
    }

    // NavigationStarting of a website. False: it is ended here (the wrong view for it, or Tor is gone). Only the
    // SOCKS greeting is asked for here: the full check at every click would fill Tor's log with warnings.
    bool tor_may_navigate(WinTab* t, const std::string& u) {
        const bool tor = wants_tor(t);
        if (tor == t->tor_view && (tor ? win_tor::answers_socks(t->tor_port) : !onion::is_onion_url(u))) {
            if (tor) tor_hosts.insert(favicon_cache::host_of(u));
            return true;
        }
        const int id = t->id;
        std::shared_ptr<bool> ta = t->alive;
        post_ui([this, id, ta, u]() { if (*ta) if (WinTab* x = find_tab_id(id)) navigate_tab(x, u); });
        return false;
    }

    // NavigationCompleted with an error: true when Tor is the reason, and "Tor blocked" is shown.
    bool tor_failed(WinTab* t) {
        if (!t->tor_view || t->pending_internal_doc || t->internal_doc || win_tor::answers_like_tor(t->tor_port)) return false;
        tor_block(t, t->url);
        return true;
    }

    // The window starts with Tor for the whole browser: a word when Tor does not answer (pages stay blocked).
    void tor_at_start() {
        if (!config.tor_whole_browser) return;
        const TorStatus st = tor_check();
        if (!st.running) set_toast("Tor is on but not reachable: pages stay blocked until it runs. " + ui_i18n::say(st.message));
    }

    // open_tab(): every new Tor tab asks first.
    void tor_new_tab(WinTab* t) {
        const TorStatus st = tor_check();
        if (st.running) return;
        t->pending_tor_url = normalize_url(t->url, config);
        t->url = "perow://tor-blocked/";
        set_toast(st.message);
    }

    // "Retry Tor" and "Open directly (clearnet)" of the tor-blocked page.
    void tor_page_action(WinTab* t, bool direct) {
        const std::string target = t->pending_tor_url;
        if (target.empty()) return;
        const int id = t->id;
        std::shared_ptr<bool> ta = t->alive;
        post_ui([this, id, ta, direct, target]() {  // not inside the event of the view that may be replaced
            WinTab* x = *ta ? find_tab_id(id) : nullptr;
            if (!x) return;
            if (!direct) {
                const TorStatus st = tor_check();
                if (!st.running) { set_toast(st.message); return; }
            } else {
                if (wp_app()) { set_toast(app_window::kNoSwitch); return; }  // "Open directly" leaves Tor
                x->tor = false;
                x->pending_tor_url.clear();
                if (config.tor_whole_browser) {
                    x->url = target;
                    tor_toggle_whole();  // opens x->url in its new view
                    return;
                }
            }
            x->pending_tor_url.clear();
            if (onion::blocked(target, wants_tor(x))) {  // a .onion address: "Retry Tor" makes this a Tor tab
                x->url = target;
                tor_toggle_tab(x);
            } else navigate_tab(x, target);
        });
    }

    // Tab menu and "tor tab": one tab goes over Tor, or back.
    void tor_toggle_tab(WinTab* t) {
        if (!t) return;
        if (wp_app()) { set_toast(app_window::kNoSwitch); return; }
        const bool next = !t->tor;
        std::string note;
        if (next) {
            go_udp_stop(t, true);
            const TorStatus st = tor_check();
            note = st.message;
            if (!st.running && is_web_uri(t->url)) {
                t->pending_tor_url = t->url;
                t->url = "perow://tor-blocked/";
            }
        } else if (!t->pending_tor_url.empty()) {
            t->url = t->pending_tor_url;
            t->pending_tor_url.clear();
        }
        drop_private_profile(t);
        t->tor = next;
        t->isolated = t->isolated || next;  // a Tor tab never shares cookies with the others
        t->profile = t->isolated ? new_profile() : std::wstring();
        t->string_nav = false;
        if (t->tor_view == wants_tor(t)) t->trail = port::TabTrail{};
        recreate_view(t, false);
        invalidate_tabbar();
        update_badges();
        if (!next) set_toast("ACTIVE TAB TOR OFF: tab returned to direct connection.");
        else if (tor_check().running) set_toast("ACTIVE TAB IN TOR MODE [TOR]: " + ui_i18n::say(note));
        else set_toast(note);
    }

    // "Tor for the whole browser": every view is closed and made anew by the other engine.
    void tor_toggle_whole() {
        if (wp_app()) { set_toast(app_window::kNoSwitch); return; }
        const bool on = !config.tor_whole_browser;
        if (on) ks_store(true);  // the sign-ins of the chosen sites, while the ordinary views are there
        if (pk_tab) pk_close();
        config.tor_whole_browser = on;
        config.save();
        TorStatus st;
        if (on) {  // whatever is still on the way directly ends here
            feeds::fetch::stop_all();
            icon_fetch_queue.clear();
            for (auto& d : active_downloads)
                if (!tor_downloads.count(d.first) && d.second) d.second->Cancel();
            hidden_env.Reset();
            ks_jar.Reset();
            st = tor_check();
        }
        close_ai_panel();
        if (ai_panel_ctrl) { ai_panel_ctrl->Close(); ai_panel_ctrl.Reset(); ai_panel_view.Reset(); }
        sp_destroy();
        sp_failed = false;
        std::vector<int> ids;
        for (const auto& t : tabs) ids.push_back(t->id);
        for (const int id : ids) {
            WinTab* t = find_tab_id(id);
            if (!t) continue;
            go_udp_stop(t, true);
            if (!on && !t->pending_tor_url.empty()) { t->url = t->pending_tor_url; t->pending_tor_url.clear(); }
            if (on && !st.running && is_web_uri(t->url)) { t->pending_tor_url = t->url; t->url = "perow://tor-blocked/"; }
            if (on) {  // as on Linux: with Tor every tab is isolated
                drop_private_profile(t);
                t->isolated = true;
                t->profile = new_profile();
            }
            t->tor_port = 0;
            t->string_nav = false;
            recreate_view(t, false);
        }
        layout();
        invalidate_tabbar();
        update_badges();
        if (!on) set_toast("WHOLE-BROWSER TOR MODE OFF \xE2\x80\x94 direct connections restored.");
        else if (!st.running) set_toast(st.message);
        else set_toast("WHOLE-BROWSER TOR MODE ON \xE2\x80\x94 " + ui_i18n::say(st.message) + " (click TOR again to turn OFF)");
    }

    // ----- bookmark icons: a website met over Tor (or in an isolated tab) is never asked for one directly -----
    static std::filesystem::path icon_kept_away(const std::filesystem::path& root, const std::string& host) {
        std::filesystem::path p = favicon_cache::path_for(root, host);
        if (!p.empty()) p.replace_extension(".nofetch");
        return p;
    }
    void tor_bookmarked(const WinTab* t, const std::string& url) {
        if (!t->isolated && !wants_tor(t)) return;
        const std::string host = favicon_cache::host_of(url);
        const std::filesystem::path mark = icon_kept_away(icon_root(), host);
        if (mark.empty()) return;
        std::error_code ec;
        std::filesystem::create_directories(mark.parent_path(), ec);
        std::ofstream(mark, std::ios::binary | std::ios::trunc);
    }
    bool icon_must_not_fetch(const std::filesystem::path& root, const std::string& host) const {
        std::error_code ec;
        if (host.size() >= 6 && host.compare(host.size() - 6, 6, ".onion") == 0) return true;  // no local look-up
        return tor_hosts.count(host) || std::filesystem::exists(icon_kept_away(root, host), ec);
    }
