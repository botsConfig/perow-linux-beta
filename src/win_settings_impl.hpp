// ==================== SETTINGS THAT ACT ON PAGES AND TABS (Windows): member functions ====================
// Included by browser_ui_windows.cpp INSIDE `struct BrowserApp::Impl`, like the port_win_part*.inc files. The decisions
// and page scripts are in page_settings.hpp (pure, tested); the rules shared with Linux are in https_only.hpp,
// external_links.hpp, tab_order.hpp, startup_pages.hpp, permission_defaults.hpp and filter_hosts.hpp.
// The includes are at the top of browser_ui_windows.cpp.

    // One script WebView2 runs in every new document of a tab. Adding it is not immediate: `serial` drops a late answer.
    struct WsScript {
        std::string source;
        std::wstring id;
        unsigned serial = 0;
    };
    struct WsTab {
        page_settings::HttpsTab https;
        WsScript gpc, cookies;
        bool filtered = false;  // this view sends its requests past ws_request
        std::set<UINT64> stopped;  // navigations ws_navigation ended: their "failed" report is not one
        UINT64 error_page = 0;     // the last navigation for which the engine showed its error page
    };
    std::map<int, WsTab> ws_tabs;          // tab id
    https_only::Hosts ws_https_session;    // "Continue without protection", until PEROW closes
    HostIndex ws_hosts;                    // hosts the filter list stops
    std::string ws_hosts_key;              // path, time and size of the list that was read ("" = none)
    bool ws_blocking = false;
    std::map<int, int> ws_opener;          // tab id -> the tab its link was clicked in
    std::map<int, int64_t> ws_shown;       // tab id -> when it was last shown (a counter)
    int64_t ws_shown_count = 0;
    int ws_shown_id = 0;
    int ws_link_from = 0;                  // set right before a link opens its tab

    // ----- page scripts and requests -----
    void ws_attach(WinTab* t) {
        if (!t || !t->webview || t->goudp_view) return;
        ws_tabs[t->id] = WsTab{};
        std::shared_ptr<bool> ta = t->alive;
        EventRegistrationToken token{};
        t->webview->add_WebResourceRequested(
            Callback<ICoreWebView2WebResourceRequestedEventHandler>(
                [this, t, ta](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
                    if (*ta && *alive) ws_request(t, args);
                    return S_OK;
                }).Get(), &token);
        // A link for another program inside a frame (the main page's own are taken in ws_navigation).
        ComPtr<ICoreWebView2_18> w18;
        if (SUCCEEDED(t->webview.As(&w18)) && w18)
            w18->add_LaunchingExternalUriScheme(
                Callback<ICoreWebView2LaunchingExternalUriSchemeEventHandler>(
                    [this, t, ta](ICoreWebView2*, ICoreWebView2LaunchingExternalUriSchemeEventArgs* args) -> HRESULT {
                        if (!*ta || !*alive) return S_OK;
                        LPWSTR raw = nullptr;
                        args->get_Uri(&raw);
                        const std::string u = raw ? to_utf8(raw) : std::string();
                        CoTaskMemFree(raw);
                        args->put_Cancel(TRUE);
                        BOOL user = FALSE;
                        args->get_IsUserInitiated(&user);
                        if (user) ws_external_link(t, u);
                        return S_OK;
                    }).Get(), &token);
        ws_sync(t);
    }
    void ws_load_filter() {
        std::string key;
        std::error_code ec;
        std::filesystem::path path;
        if (config.adblock_enabled && config.filter_list_file_exists()) {
            path = UserConfig::path_from_utf8(config.filter_list_path);
            const auto size = std::filesystem::file_size(path, ec);
            const auto when = std::filesystem::last_write_time(path, ec);
            if (!ec && size <= 32u * 1024 * 1024)
                key = config.filter_list_path + "|" + std::to_string(size) + "|" + std::to_string(static_cast<long long>(when.time_since_epoch().count()));
        }
        if (key == ws_hosts_key) return;
        ws_hosts_key = key;
        ws_hosts = HostIndex();
        ws_blocking = false;
        if (key.empty()) return;
        std::ifstream in(path, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        ws_hosts = HostIndex::from_list(text.str());
        ws_blocking = true;
    }
    void ws_set_script(WinTab* t, WsScript WsTab::*slot, const std::string& source) {
        WsScript& s = ws_tabs[t->id].*slot;
        if (s.source == source) return;
        if (!s.id.empty()) t->webview->RemoveScriptToExecuteOnDocumentCreated(s.id.c_str());
        s.id.clear();
        s.source = source;
        const unsigned serial = ++s.serial;
        if (source.empty()) return;
        std::shared_ptr<bool> ta = t->alive;
        const int id = t->id;
        t->webview->AddScriptToExecuteOnDocumentCreated(
            to_wide(source).c_str(),
            Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                [this, ta, id, slot, serial](HRESULT hr, LPCWSTR script_id) -> HRESULT {
                    if (!*ta || !*alive || FAILED(hr) || !script_id) return S_OK;
                    WinTab* x = find_tab_id(id);
                    if (!x || !x->webview) return S_OK;
                    WsScript& now = ws_tabs[id].*slot;
                    if (now.serial == serial) now.id = script_id;
                    else x->webview->RemoveScriptToExecuteOnDocumentCreated(script_id);  // the setting changed meanwhile
                    return S_OK;
                }).Get());
    }
    void ws_sync(WinTab* t) {
        if (!t || !t->webview || t->goudp_view) return;
        ws_load_filter();
        ws_set_script(t, &WsTab::gpc, config.gpc_enabled ? std::string(page_settings::gpc_on_script()) : std::string());
        ws_set_script(t, &WsTab::cookies, config.hide_cookie_banners
                                              ? page_settings::cookie_on_script(g_site_prefs.blocking_off_hosts())
                                              : std::string());
        WsTab& w = ws_tabs[t->id];
        const bool want = config.gpc_enabled || ws_blocking;
        if (want == w.filtered) return;
        if (want) t->webview->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        else t->webview->RemoveWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        w.filtered = want;
    }
    void ws_request(WinTab* t, ICoreWebView2WebResourceRequestedEventArgs* args) {
        ComPtr<ICoreWebView2WebResourceRequest> req;
        if (FAILED(args->get_Request(&req)) || !req) return;
        LPWSTR raw = nullptr;
        req->get_Uri(&raw);
        const std::string u = raw ? to_utf8(raw) : std::string();
        CoTaskMemFree(raw);
        const WebAddress a = parse_web_address(u);
        if (!a.valid || (a.scheme != "http" && a.scheme != "https")) return;
        if (ws_blocking && ws_hosts.covers(a.host) && !g_site_prefs.blocking_off(SitePrefs::host_of(t->url))) {
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT kind = COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL;
            args->get_ResourceContext(&kind);
            // The page the user opens is never stopped, only what it loads.
            if (kind != COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT || !page_settings::same_address(u, t->url)) {
                ComPtr<ICoreWebView2WebResourceResponse> blocked;
                if (env && SUCCEEDED(env->CreateWebResourceResponse(nullptr, 403, L"Blocked", L"", &blocked)) && blocked) {
                    args->put_Response(blocked.Get());
                    if (!p3_private(t)) {
                        privacy.note_blocked(a.host);
                        if (t == cur) update_badges();
                    }
                    return;
                }
            }
        }
        if (config.gpc_enabled) {
            ComPtr<ICoreWebView2HttpRequestHeaders> headers;
            if (SUCCEEDED(req->get_Headers(&headers)) && headers) headers->SetHeader(L"Sec-GPC", L"1");
        }
    }
    // A setting changed: every view follows, and the open pages too.
    void ws_after_setting(const std::string& msg) {
        const bool gpc = msg.rfind("cfg_gpc:", 0) == 0, cookies = msg.rfind("cfg_cookie_banners:", 0) == 0;
        if (!gpc && !cookies && msg.rfind("cfg_adblock:", 0) != 0 && msg.rfind("cfg_filter_list:", 0) != 0) return;
        for (auto& t : tabs) ws_sync(t.get());
        if (gpc) run_on_pages(config.gpc_enabled ? page_settings::gpc_on_script() : page_settings::gpc_off_script());
        if (cookies)
            run_on_pages(config.hide_cookie_banners ? page_settings::cookie_on_script(g_site_prefs.blocking_off_hosts())
                                                    : page_settings::cookie_off_script());
    }

    // ----- navigation: links for other programs, secure connections only -----
    // True: this navigation ends here (stopped, or replaced by another one).
    bool ws_navigation(WinTab* t, const std::string& u, ICoreWebView2NavigationStartingEventArgs* args, bool was_internal) {
        BOOL user = FALSE, redirected = FALSE;
        args->get_IsUserInitiated(&user);
        args->get_IsRedirected(&redirected);
        auto stop = [&]() {
            args->put_Cancel(TRUE);
            t->internal_doc = was_internal;  // the page on screen stays
            UINT64 id = 0;
            if (SUCCEEDED(args->get_NavigationId(&id))) ws_tabs[t->id].stopped.insert(id);
        };
        if (external_links::kind_of(u) != external_links::Kind::NotExternal) {
            stop();
            if (user) ws_external_link(t, u);
            return true;
        }
        ws_sync(t);
        if (t->tor || config.tor_whole_browser) return false;
        const bool private_tab = p3_private(t);
        std::string host;
        switch (page_settings::on_navigation(ws_tabs[t->id].https, config, private_tab, ws_https_session, u, redirected != FALSE,
                                            user != FALSE, was_internal, &host)) {
            case page_settings::Step::Upgrade:
                stop();
                t->webview->Navigate(to_wide(https_only::secure_form(u)).c_str());
                return true;
            case page_settings::Step::Question: {
                stop();
                const int id = t->id;
                post_ui([this, id, u]() { if (WinTab* x = find_tab_id(id)) ws_show_question(x, u); });
                return true;
            }
            case page_settings::Step::Allowed:
                ws_announce(host, private_tab);
                return false;
            default:
                return false;
        }
    }
    // NavigationCompleted: this one was ended by ws_navigation.
    bool ws_was_stopped(WinTab* t, ICoreWebView2NavigationCompletedEventArgs* args) {
        UINT64 id = 0;
        return SUCCEEDED(args->get_NavigationId(&id)) && ws_tabs[t->id].stopped.erase(id) != 0;
    }
    // The page that asks. The address bar shows the secure address, so Reload tries that one again.
    void ws_show_question(WinTab* t, const std::string& http_url) {
        if (!t || !t->webview) return;
        t->url = https_only::secure_form(http_url);
        p3_error_tabs.insert(t->id);
        p3_load_html(t, https_only::page_html(config, http_url));
        if (t == cur) { set_address(t->url); update_badges(); }
        invalidate_tabbar();
    }
    void ws_announce(const std::string& host, bool private_tab) {
        const std::string text = https_only::unprotected_notice(host, private_tab);
        if (private_tab) { set_toast(text); return; }
        show_status_toast_action(text, "Always", [this, host]() {
            if (!https_only::remember(config, host)) { set_toast("Not saved: the list of sites without protection is full."); return; }
            config.save();
            ws_https_session.erase(host);  // the stored list counts now, so "Remove" in Settings does too
        }, 8000);
    }
    // ContentLoading of the engine's own error page.
    void ws_error_page(WinTab* t, ICoreWebView2ContentLoadingEventArgs* args) {
        UINT64 id = 0;
        if (SUCCEEDED(args->get_NavigationId(&id))) ws_tabs[t->id].error_page = id;
    }
    // No server answered: WebView2 calls a refused connection "unknown", with no HTTP status, and shows its error page. A
    // failed TLS handshake looks the same, so the page is asked for the engine's error name; HTTP is offered only for a
    // connection that was never made, as Linux offers none after a TLS error.
    // (An HTTP 404 is "unknown" too, with a status; a load that turned into a download shows no error page.)
    void ws_no_answer(WinTab* t, ICoreWebView2NavigationCompletedEventArgs* args) {
        COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
        args->get_WebErrorStatus(&status);
        UINT64 nav = 0;
        int code = 0;
        ComPtr<ICoreWebView2NavigationCompletedEventArgs2> a2;
        if (status != COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN || FAILED(args->get_NavigationId(&nav)) ||
            ws_tabs[t->id].error_page != nav || FAILED(args->QueryInterface(IID_PPV_ARGS(&a2))) || !a2 ||
            FAILED(a2->get_HttpStatusCode(&code)) || code != 0) return;
        const int tab_id = t->id;
        const std::string url = t->url;
        std::shared_ptr<bool> ia = alive;
        t->webview->ExecuteScript(L"document.body?document.body.innerText:''",
            Callback<ICoreWebView2ExecuteScriptCompletedHandler>([this, tab_id, nav, url, ia](HRESULT hr, LPCWSTR json) -> HRESULT {
                if (!*ia || FAILED(hr) || !json || !page_settings::never_connected(to_utf8(json))) return S_OK;
                WinTab* x = find_tab_id(tab_id);
                if (!x || x->url != url || ws_tabs[tab_id].error_page != nav) return S_OK;  // the tab went on
                if (!ws_https_question(x, true)) p3_http_fallback(x, "Connection refused");
                return S_OK;
            }).Get());
    }
    // NavigationCompleted with an error the engine names. True: the question page replaces the error page. A certificate
    // error is none to get round by HTTP, and "unknown" is ws_no_answer's case (or a site that answered).
    bool ws_https_failed(WinTab* t, ICoreWebView2NavigationCompletedEventArgs* args) {
        COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
        args->get_WebErrorStatus(&status);
        switch (status) {
            case COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN:
            case COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED:
            case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_ABORTED:
            case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT:
            case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED:
            case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS:
            case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED:
            case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID: return false;
            default: break;
        }
        return ws_https_question(t, status != COREWEBVIEW2_WEB_ERROR_STATUS_HOST_NAME_NOT_RESOLVED &&
                                        status != COREWEBVIEW2_WEB_ERROR_STATUS_DISCONNECTED);
    }
    // The mode's question, when the failed address was one it may ask about. True: the question page is shown.
    bool ws_https_question(WinTab* t, bool reachable_by_name) {
        if (!config.https_only || t->tor || config.tor_whole_browser) return false;
        const auto chosen = p3_https_chosen.find(t->id);
        const std::string asked = page_settings::question_after_failure(
            ws_tabs[t->id].https, config, p3_private(t), ws_https_session, t->url,
            chosen == p3_https_chosen.end() ? std::string() : chosen->second, reachable_by_name);
        if (asked.empty()) return false;
        if (chosen != p3_https_chosen.end()) chosen->second.clear();
        ws_show_question(t, asked);
        return true;
    }
    // ContentLoading of a website that is not an error page.
    void ws_committed(WinTab* t) {
        if (!t->pending_internal_doc) page_settings::on_loaded(ws_tabs[t->id].https);
    }

    // ----- email, phone and program links (external_links.hpp) -----
    void ws_external_link(WinTab* t, const std::string& uri) {
        const ui_life::TabMode m = ui_life::inherited_tab_mode(t->isolated, t->tor, config.tor_whole_browser);
        const external_links::Step step =
            external_links::plan(uri, config.email_links, config.email_links_url, t->tor || config.tor_whole_browser);
        if (step.what == external_links::Step::WebMail) {
            const std::string url = step.url;
            post_ui([this, url, m]() { open_tab(url, true, m.isolated, m.tor); });
        } else if (step.what == external_links::Step::Ask) {
            show_status_toast_action(step.text, "Open", [url = step.url]() {
                if (external_links::safe_for_launch(url))
                    ShellExecuteW(nullptr, L"open", to_wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }, 12000);
        } else {
            set_toast(step.text);
        }
    }

    // ----- where a link's tab stands and which tab follows a closed one (tab_order.hpp) -----
    std::vector<tab_order::Ref> ws_strip(const WinTab* without) const {
        std::vector<tab_order::Ref> strip;
        for (const auto& t : tabs) {
            if (t.get() == without) continue;
            const auto opener = ws_opener.find(t->id);
            const auto shown = ws_shown.find(t->id);
            strip.push_back({static_cast<uint64_t>(t->id),
                             opener == ws_opener.end() ? 0 : static_cast<uint64_t>(opener->second), t->pinned,
                             shown == ws_shown.end() ? 0 : shown->second,
                             tab_groups_.group_of(static_cast<uint64_t>(t->id)).value_or(0)});
        }
        return strip;
    }
    // open_tab: the new tab is at the end of `tabs`. Only a tab opened from a link moves.
    void ws_place_new_tab(WinTab* t) {
        const int from = std::exchange(ws_link_from, 0);
        if (!from) return;
        ws_opener[t->id] = from;
        const std::vector<tab_order::Ref> strip = ws_strip(t);
        const int group = tab_order::group_of(strip, static_cast<uint64_t>(from));
        if (group) {
            tab_groups_.assign(static_cast<uint64_t>(t->id), group);
            tab_groups_.set_collapsed(group, false);  // the new tab must be seen
        }
        std::vector<bool> pinned;
        for (const auto& r : strip) pinned.push_back(r.pinned);
        const size_t at = chrome::new_tab_slot(pinned, tab_order::new_link_slot(strip, static_cast<uint64_t>(from), config.tab_links_open));
        const int i = tab_index(t);
        if (i >= 0 && !tabs.empty()) move_tab(static_cast<size_t>(i), std::min(at, tabs.size() - 1));
        if (group) tab_groups_refresh();
    }
    // Going to a tab that has nothing to do with the one shown before ends the memory of who opened whom.
    void ws_tab_shown(const WinTab* t) {
        const std::vector<tab_order::Ref> strip = ws_strip(nullptr);
        const uint64_t was = static_cast<uint64_t>(ws_shown_id), now = static_cast<uint64_t>(t->id);
        if (tab_order::leaves_family(strip, was, now) &&
            (!split || tab_order::leaves_family(strip, static_cast<uint64_t>(split->id), now)))
            ws_opener.clear();
        ws_shown_id = t->id;
        ws_shown[t->id] = ++ws_shown_count;
    }
    // close_tab of the shown tab, after it left `tabs`.
    size_t ws_after_close(size_t closed_index, int closed_id) const {
        const auto opener = ws_opener.find(closed_id);
        return tab_order::after_close(ws_strip(nullptr), closed_index,
                                      opener == ws_opener.end() ? 0 : static_cast<uint64_t>(opener->second), config.tab_after_close);
    }

    // ----- settings page buttons -----
    void ws_startup_from_tabs(WinTab* self) {
        std::vector<startup_pages::OpenTab> open;
        for (const auto& t : tabs) open.push_back({t->url, t->isolated || t->tor || t->goudp_view, t.get() == self});
        const startup_pages::FromTabs got = startup_pages::from_open_tabs(open, config.tor_whole_browser);
        set_toast(startup_pages::result_text(got.urls.size(), got.candidates));
        if (got.urls.empty()) return;  // the old list stays
        startup_pages::store(config, startup_pages::serialize(got.urls));
        config.save();
        navigate_tab(self, self->url);
    }
    // Developer builds only (HOREYEUS_DEV), as on Linux.
    void ws_beta_preset(WinTab* tab, const std::string& id) {
        const beta::Preset* p = beta::find_preset(id);
        if (!p) { set_toast("Unknown beta layout option."); return; }
        const std::string code = config.beta.apply_preset(id);
        if (!code.empty()) config.import_shared_theme(code, true);
        config.save();
        sync_theme_to_webview();
        navigate_tab(tab, tab->url);
        set_toast(std::string("BETA LAYOUT -> ") + p->name);
    }

    // ----- perow://about/, logo/, creator/ and favicon/ -----
    static std::string ws_data_uri(const char* type, const std::string& bytes) {
        return std::string("data:") + type + ";base64," + art::base64(bytes);
    }
    std::string ws_engine_name() const {
        LPWSTR raw = nullptr;
        std::string v;
        if (env && SUCCEEDED(env->get_BrowserVersionString(&raw)) && raw) v = to_utf8(raw);
        CoTaskMemFree(raw);
        return v.empty() ? std::string() : "WebView2 " + v;
    }
    // True: `html` holds the page for this address.
    bool ws_page(const std::string& u, std::string& html) {
        auto is = [&u](const char* host) {
            const std::string p = std::string("perow://") + host;
            return u.rfind(p, 0) == 0 && (u.size() == p.size() || u[p.size()] == '/' || u[p.size()] == '?' || u[p.size()] == '#');
        };
        if (is("about")) {
            int extensions_on = 0;
            for (const auto& e : extensions.all()) extensions_on += e.enabled ? 1 : 0;
            html = about_page_html(collect(config, extensions_on, ws_engine_name(), "Win32", ""), config);
            return true;
        }
        const std::string background = config.palette().bg;
        if (is("creator")) {
            html = page_settings::picture_page("by roman a. s. arco",
                                              ws_data_uri("image/svg+xml", build_creator_arch_svg(config.palette().fg)), background);
            return true;
        }
        if (is("logo")) {
            std::string svg;
            for (const char* name : {"perow-mark.svg", "perow.svg"}) {
                std::ifstream in(platform::executable_dir() / "assets" / name, std::ios::binary);
                if (!in) continue;
                std::ostringstream s;
                s << in.rdbuf();
                svg = s.str();
                break;
            }
            if (svg.empty()) svg = build_horeyeus_mark_svg(512, config.brand_logo);
            html = page_settings::picture_page("PEROW", ws_data_uri("image/svg+xml", svg), background);
            return true;
        }
        if (is("favicon")) {
            const std::string want = page_settings::favicon_query_host(u);
            std::string png;
            if (favicon_cache::valid_host(want) && favicon_cache::read(icon_root(), want, png))
                html = page_settings::picture_page(want, ws_data_uri("image/png", png), background);
            else
                html = build_load_error_page_html(config, u, "not known: there is no such PEROW page");
            return true;
        }
        return false;
    }
