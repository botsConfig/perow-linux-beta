// ==================== WINDOWS PAGES: MEMBERS ====================
// Included by browser_ui_windows.cpp INSIDE `struct BrowserApp::Impl`. The pure helpers are in win_pages.hpp.

    bool wp_home_private = true;  // the start page being built stands in a private tab: no saved titles for it

    void wp_start() {
        // Tabs are handed over only between windows of one profile (tab_drop_outside); an app window takes none.
        if (!wp_app()) SetPropW(hwnd, L"PerowProfile", wp_window_mark());
        wp_retitle();
        // The start page's date, to-do list, new articles and reading list. Saved titles are not read for a private tab.
        home_day::source() = [this]() {
            home_day::Day day;
            day.data_root = UserConfig::data_root_dir();
            day.is_private = wp_home_private;
            if (day.is_private) return day;
            const std::vector<feeds::Feed> followed = feeds::feeds(day.data_root);
            day.follows = !followed.empty();
            for (const feeds::Feed& f : followed)  // the last load that worked: a failed one keeps the old articles
                if (f.error.empty()) day.loaded = (std::max)(day.loaded, f.tried);
            if (day.follows) day.articles = home_day::newest(day.data_root, 5);
            std::vector<const ReadingItem*> unread;  // the list is newest first; the card shows the 3 oldest
            for (auto it = reading.items().rbegin(); it != reading.items().rend(); ++it)
                if (!it->read) unread.push_back(&*it);
            std::stable_sort(unread.begin(), unread.end(), [](const ReadingItem* a, const ReadingItem* b) { return a->added < b->added; });
            if (unread.size() > 3) unread.resize(3);
            for (const ReadingItem* item : unread)
                day.read.push_back({item->url, reading_page::shown_title(*item), reading_minutes(item->words)});
            return day;
        };
    }
    void wp_stop() {
        RemovePropW(hwnd, L"PerowProfile");
        home_day::source() = nullptr;
        feeds::fetch::stop_all();  // running loads end with the window
    }

    // Hands `fn` to the window's thread, from any thread. The window handle is taken before the thread starts, so
    // nothing of this object is read on the worker.
    static void wp_post(HWND to, std::function<void()> fn) {
        auto* f = new std::function<void()>(std::move(fn));
        if (!PostMessageW(to, kMsgRunFn, 0, reinterpret_cast<LPARAM>(f))) delete f;  // window gone
    }
    bool wp_shows(const WinTab* t, const char* prefix) const { return t && t->internal_doc && t->url.rfind(prefix, 0) == 0; }

    // A message of a built-in page that this part handles. True = used up.
    bool wp_message(WinTab* tab, const std::string& msg) {
        const std::string& page = tab->url;
        auto on = [&page](const char* prefix) { return page.rfind(prefix, 0) == 0; };
        auto starts = [&msg](const char* p) { return msg.rfind(p, 0) == 0; };
        // The start page's to-do list and articles (home_day.hpp). The answer holds the list: only for the start page.
        if ((starts("todo-") || starts("home-article-")) && on("perow://home")) {
            const home_day::Answer answer = home_day::handle(UserConfig::data_root_dir(), msg, std::time(nullptr));
            if (!answer.script.empty()) p3_run(tab, builtin_answers::only_builtin(answer.script));
            return true;
        }
        if ((starts("feed-") || starts("feeds-")) && on("perow://feeds")) { wp_feeds_message(tab, msg); return true; }
        if (starts("bookmarks-bulk:") && on("perow://bookmarks")) { wp_bookmarks_bulk(msg.substr(15)); return true; }
        // Create, rename, delete and open of perow://profiles (profiles_gtk.hpp). The page loads itself again after each.
        if (starts("profile-") && on("perow://profiles")) {
            const size_t colon = msg.find(':');
            std::map<std::string, std::string> f;
            if (colon == std::string::npos || msg.size() > 1024 || !p3win::json_string_members(msg.substr(colon + 1), f)) return true;
            const std::string toast = profiles_gtk::handle(msg.substr(0, colon + 1), f["id"], f["name"]);
            if (!toast.empty()) set_toast(toast);
            wp_retitle();
            return true;
        }
        if ((starts("history-remove-many:") || starts("history-remove-site:")) && on("perow://history")) {
            wp_history_remove(tab, msg);
            return true;
        }
        if ((starts("download-pause:") || starts("download-resume:")) && on("perow://downloads")) {
            wp_pause_download(starts("download-pause:"), msg.substr(msg.find(':') + 1));
            return true;
        }
        if ((starts("tabs-select:") || starts("tabs-close:") || starts("tabs-bookmark:")) && on("perow://tabs")) {
            wp_tabs_message(tab, msg);
            return true;
        }
        if ((starts("app-create:") || starts("app-open:") || starts("app-remove:")) && on("perow://apps")) {
            wp_apps_message(tab, msg);
            return true;
        }
        if (starts("script-") && on("perow://scripts")) { wp_scripts_message(tab, msg); return true; }
        return false;
    }

    // The pages this port serves from here. True: `html` was filled.
    bool wp_page(WinTab* self, const std::string& u, std::string& html) {
        if (u.rfind("perow://tabs", 0) != 0) return false;
        html = tabs_page::tabs_page_html(wp_tab_rows(self), &config);
        return true;
    }

    // ==================== PROFILES ====================
    // perow://profiles says which profiles other windows hold; such a window may close (or open) without this page
    // getting the focus. Asked every two seconds while the page is shown; it draws itself again when the answer differs.
    void wp_profiles_watch() {
        if (!wp_shows(cur, "perow://profiles")) return;
        const std::string ids = profiles_page::held_ids(profiles::list(profiles::base_root()));
        if (ids.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789,-_") != std::string::npos) return;
        p3_run(cur, builtin_answers::only_builtin("window.__profilesHeld&&window.__profilesHeld('" + ids + "')"));
    }

    // ==================== FEEDS ====================
    // The page's own reload keeps filter and scroll position and waits while something is typed into the address field.
    void wp_feeds_reload(const WinTab* except) {
        for (auto& t : tabs)
            if (t.get() != except && wp_shows(t.get(), "perow://feeds"))
                p3_run(t.get(), builtin_answers::only_builtin("window.__feedsReload?window.__feedsReload():location.reload()"));
    }
    // Why nothing was added, or the feeds to choose from: the page reads it from its address (feeds_page.hpp).
    void wp_feeds_answer(WinTab* t, const std::string& typed, const std::string& error,
                         const std::vector<std::pair<std::string, std::string>>& choices) {
        navigate_tab(t, feeds::result_address(typed, error, choices));
    }

    // perow://feeds (feed_fetch.hpp): feeds are loaded on a worker thread; afterwards every open feeds page is loaded
    // again. Everything the page posts is checked again here.
    void wp_feeds_message(WinTab* sender, const std::string& msg) {
        const std::string root = UserConfig::data_root_dir();
        const size_t colon = msg.find(':');
        if (colon == std::string::npos) return;
        const std::string what = msg.substr(0, colon + 1);
        std::string value = msg.substr(colon + 1);
        const bool marked = what == "feed-add:" && feeds::fetch::take_mark(value);  // not typed by the user
        const bool address = !feeds::fetch::clean_address(value).empty();
        if (what == "feed-remove:") {
            if (!address) return;
            const std::string error = feeds::remove(root, value);
            if (!error.empty()) set_toast(error);
            wp_feeds_reload(nullptr);
            return;
        }
        if (what == "feed-read:") {  // {"url":..,"id":..}
            std::map<std::string, std::string> f;
            if (value.size() > 16384 || !p3win::json_string_members(value, f)) return;
            const std::string url = f["url"], id = f["id"];
            if (feeds::fetch::clean_address(url).empty() || id.empty() || id.size() > 2048) return;
            feeds::mark_read(root, url, id);
            return;
        }
        if (what == "feed-read-all:") {  // one feed's address, or nothing for all feeds
            if (!value.empty() && !address) return;
            feeds::mark_read(root, value, std::string());
            wp_feeds_reload(nullptr);
            return;
        }
        if (what != "feed-add:" && !(what == "feeds-refresh:" && (value == "auto" || value == "now"))) return;
        feeds::fetch::Policy policy;
        policy.user_agent = build_user_agent();
        policy.tor = config.tor_whole_browser || sender->tor;
        if (policy.tor) {  // through Tor or not at all
            const TorStatus st = tor_check();
            if (st.running) policy.tor_proxy = st.proxy_uri;
        }
        policy.private_tab = policy.tor || sender->isolated;
        policy.rules = config;
        policy.stop = feeds::fetch::stop_flag();
        const bool may_load = feeds::fetch::tab_may_load(config.tor_whole_browser, sender->isolated, sender->tor);
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        const std::shared_ptr<bool> ia = alive;
        const HWND to = hwnd;
        if (what == "feed-add:") {
            if (!may_load) { wp_feeds_answer(sender, value, feeds::fetch::kNormalTab, {}); return; }
            const int id = sender->id;
            std::thread([this, ia, to, id, root, value, policy, now, marked]() {
                feeds::fetch::Added res;
                if (policy.tor && policy.tor_proxy.empty()) res.error = feeds::fetch::kTorNotReady;
                else res = feeds::fetch::add_address(root, value, policy, now, {}, marked);
                wp_post(to, [this, ia, id, value, res]() {
                    if (!*ia || res.stopped) return;
                    // The asking tab gets an answer only while it still shows the feeds page.
                    WinTab* t = find_tab_id(id);
                    if (!wp_shows(t, "perow://feeds")) t = nullptr;
                    if (!res.error.empty() || !res.choices.empty()) {
                        if (t) wp_feeds_answer(t, value, res.error, res.choices);
                        return;
                    }
                    wp_feeds_reload(t);
                    if (t)  // the field still holds what was just added: no waiting for it to lose the focus
                        p3_run(t, builtin_answers::only_builtin("var q=document.getElementById('fd-url');if(q&&q.value.trim()===" +
                               content_scripts_detail::js_literal(value) +
                               ")location.reload();else window.__feedsReload?window.__feedsReload():location.reload()"));
                });
            }).detach();
            return;
        }
        std::vector<std::string> urls = feeds::fetch::wanted(feeds::feeds(root), wp_feed_tried, value == "auto", now);
        urls.erase(std::remove_if(urls.begin(), urls.end(), [this](const std::string& u) { return wp_feed_in_flight.count(u) != 0; }),
                   urls.end());
        if (urls.empty()) return;
        if (!may_load) { wp_feeds_answer(sender, std::string(), feeds::fetch::kNormalTab, {}); return; }
        if (policy.tor && policy.tor_proxy.empty()) {  // nothing is loaded; a result page does not ask again by itself
            wp_feeds_answer(sender, std::string(), feeds::fetch::kTorNotReady, {});
            return;
        }
        for (const std::string& u : urls) { wp_feed_tried[u] = now; wp_feed_in_flight.insert(u); }
        std::thread([this, ia, to, root, urls, policy]() {
            const std::vector<std::string> left = feeds::fetch::refresh(root, urls, policy);
            wp_post(to, [this, ia, urls, left]() {
                if (!*ia) return;
                for (const std::string& u : urls) wp_feed_in_flight.erase(u);
                for (const std::string& u : left) wp_feed_tried.erase(u);  // stopped: still due
                wp_feeds_reload(nullptr);
            });
        }).detach();
    }

    // "Add this page's feed" (Quick find): the feed the website on screen names.
    void wp_add_page_feed() {
        if (!is_web(cur) || p3_private(cur)) return;
        const std::shared_ptr<bool> ia = alive, ta = cur->alive;
        WinTab* t = cur;
        t->webview->ExecuteScript(to_wide(feeds::fetch::page_feed_script()).c_str(),
            Callback<ICoreWebView2ExecuteScriptCompletedHandler>([this, ia, ta, t](HRESULT hr, LPCWSTR json) -> HRESULT {
                if (!*ia || !*ta || t != cur || !is_web(t) || FAILED(hr) || !json) return S_OK;
                // The page that answered is the one shown now; its link counts only while it is still shown.
                passkeys::Json j;
                const std::string text = to_utf8(json);
                if (text.size() > 16384 || !passkeys::json_parse(text, j, 2) || !j.is_string()) return S_OK;
                const std::string link = feeds::fetch::clean_address(j.string);  // a public page may not name a local address
                if (link.empty() || !feeds::fetch::redirect_allowed(t->url, link, false)) { set_toast(feeds::fetch::kNoFeed); return S_OK; }
                open_tab("perow://feeds/?add=" + url_encode(link), true, t->isolated, t->tor);
                return S_OK;
            }).Get());
    }

    std::map<std::string, int64_t> wp_feed_tried;  // both used on the window's thread only
    std::set<std::string> wp_feed_in_flight;

    // ==================== BOOKMARKS: MANY AT ONCE ====================
    // Many bookmarks or a whole folder at once (bookmarks_bulk.hpp): one message, one save, one reload.
    void wp_bookmarks_bulk(const std::string& payload) {
        const auto request = bookmarks_bulk::parse(payload);
        if (!request) return;
        const bookmarks_bulk::Outcome done = bookmarks_bulk::apply(bookmarks, *request);
        for (const auto& url : done.removed) forget_bookmark_icon(url);
        bookmarks_changed();
        p3_refresh_pages("perow://bookmarks");
        if (!done.message.empty()) set_toast(done.message);
    }

    // ==================== PROFILES ====================
    static HANDLE wp_window_mark() {
        return reinterpret_cast<HANDLE>(static_cast<uintptr_t>(std::hash<std::string>{}("profile " + profiles::active_id()) | 1u));
    }
    bool wp_takes_tabs(HWND other) const { return GetPropW(other, L"PerowProfile") == wp_window_mark(); }
    static std::string wp_profile_name() {
        return profiles_gtk::is_main(profiles::active_id()) ? std::string() : profiles::active_name();
    }
    // Main looks as before; another profile's window says which one it is.
    void wp_retitle() {
        const std::string name = wp_profile_name();
        if (!name.empty())
            SetWindowTextW(hwnd, to_wide(profiles_gtk::titled("PEROW // by roman a. s. arco", profiles::active_id(), name)).c_str());
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    // The profile's name at the right end of the caption row, as above the tabs on Linux.
    void wp_paint_caption(HDC dc, const RECT& client) {
        const std::string name = wp_profile_name();
        if (name.empty() || !cap_row_h()) return;
        const RECT r{client.right / 2, 0, caption_rect(1, client.right).left - px(12), cap_row_h()};
        draw_text_rc(dc, to_wide(name), r, col.muted, menu_key_font, DT_RIGHT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    std::wstring wp_profile_menu_label() const {
        return to_wide(profiles_gtk::menu_label_for(profiles::active_id(), wp_profile_name()));
    }

    // ==================== HISTORY: SEVERAL PAGES OR ONE SITE ====================
    // The page takes the rows out itself; it is loaded again only when the history could not be changed.
    void wp_history_remove(WinTab* tab, const std::string& msg) {
        bool gone = true;
        if (msg.rfind("history-remove-many:", 0) == 0) {
            const auto urls = history_select::parse_urls(msg.substr(20));
            if (!urls) return;
            gone = privacy.remove_history_entries(std::set<std::string>(urls->begin(), urls->end()));
        } else {
            const auto host = history_select::parse_host(msg.substr(20));
            if (!host) return;
            privacy.remove_history_for_host(*host);
            gone = !privacy.last_removal_failed();
        }
        p3win::g_history_titles.keep_only(privacy.history());
        if (!gone) {
            set_toast("The history could not be changed.");
            navigate_tab(tab, tab->url);
        }
    }

    // ==================== DOWNLOADS: PAUSE AND RESUME ====================
    ICoreWebView2DownloadOperation* wp_download_op(uint64_t id) {
        for (auto& a : active_downloads) if (a.first == id) return a.second.Get();
        return nullptr;
    }
    // A paused download keeps its place in the list; the engine reports it as interrupted by the user.
    void wp_download_held(DownloadItemInfo& d) {
        d.status = "paused";
        DownloadLive& live = p2_dl_live[d.id];
        live.pausable = false;
        live.resumable = true;
        live.speed = 0;
        p2_downloads_push();
    }
    // The engine's state changed. True: it was paused, nothing is over.
    bool wp_download_paused(ICoreWebView2DownloadOperation* o, DownloadItemInfo& d, COREWEBVIEW2_DOWNLOAD_STATE state) {
        if (state != COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED || (d.status != "downloading" && d.status != "paused")) return false;
        COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON why = COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_NONE;
        if (FAILED(o->get_InterruptReason(&why)) || why != COREWEBVIEW2_DOWNLOAD_INTERRUPT_REASON_USER_PAUSED) return false;
        wp_download_held(d);
        return true;
    }
    void wp_pause_download(bool pause, const std::string& id) {
        for (auto& d : downloads) {
            if (std::to_string(d.id) != id) continue;
            ICoreWebView2DownloadOperation* op = wp_download_op(d.id);
            if (op && pause && d.status == "downloading") {
                if (SUCCEEDED(op->Pause())) wp_download_held(d);
            } else if (op && !pause && d.status == "paused") {
                d.status = "downloading";
                p2_dl_sample.erase(d.id);  // the speed starts again
                p2_dl_live[d.id].pausable = true;
                if (FAILED(op->Resume())) wp_download_held(d);
                p2_downloads_push();
            } else {
                p2_downloads_push();  // the row shows what is true
            }
            return;
        }
    }
    // After a cancel: a paused download may say nothing more, so it is closed here.
    void wp_download_cancel_held(uint64_t id) {
        DownloadItemInfo* d = find_download(id);
        if (!d || !wp_download_op(id)) return;
        active_downloads.erase(std::remove_if(active_downloads.begin(), active_downloads.end(),
                                              [id](const auto& a) { return a.first == id; }), active_downloads.end());
        p2_download_finished(DownloadItemInfo(*d), false, true);
    }

    // ==================== ALL OPEN TABS (perow://tabs/) ====================
    uint64_t wp_tabs_from = 0;  // the tab the page was opened from: while the page is read, the shown tab is the page itself

    // Selects the tab that already shows the page and builds its list again, else opens one.
    void wp_show_tabs_page() {
        if (cur && !wp_shows(cur, "perow://tabs")) wp_tabs_from = static_cast<uint64_t>(cur->id);
        for (auto& t : tabs) {
            if (!wp_shows(t.get(), "perow://tabs")) continue;
            WinTab* shown = t.get();
            select_tab(shown);
            navigate_tab(shown, "perow://tabs/");
            return;
        }
        open_tab("perow://tabs/", true);
    }
    // The tabs of this window in strip order, without `self`, the tab that shows the page.
    std::vector<tabs_page::TabRow> wp_tab_rows(const WinTab* self) {
        std::vector<tabs_page::TabRow> rows;
        for (auto& t : tabs) {
            if (t.get() == self) continue;
            tabs_page::TabRow r;
            r.id = static_cast<uint64_t>(t->id);
            r.url = life_session_address(t.get());
            r.kind = tabs_page::classify(r.url, t->isolated, t->tor || config.tor_whole_browser, t->goudp_view);
            r.title = r.kind == tabs_page::Kind::Page ? tabs_page::page_name(r.url)
                      : ui_life::shown_title(t->title, r.url, ui_i18n::say("New Tab"));
            r.pinned = t->pinned;
            r.muted = is_muted(t.get());
            r.unloaded = p1_asleep(t.get());
            r.playing = t->audible;
            r.current = cur == self ? r.id == wp_tabs_from : t.get() == cur;
            rows.push_back(tabs_page::private_row(std::move(r)));
        }
        return rows;
    }
    // The numbers only select among this window's tabs; the tab showing the page is never one of them.
    void wp_tabs_message(WinTab* sender, const std::string& msg) {
        const auto tab_of = [this, sender](uint64_t id) -> WinTab* {
            for (auto& t : tabs)
                if (static_cast<uint64_t>(t->id) == id && t.get() != sender) return t.get();
            return nullptr;
        };
        if (msg.rfind("tabs-select:", 0) == 0) {
            const std::vector<uint64_t> ids = tabs_page::parse_ids(msg.substr(12), 1);
            if (ids.empty()) return;
            if (WinTab* t = tab_of(ids[0])) select_tab(t);
            else navigate_tab(sender, "perow://tabs/");  // that tab is gone: a new list drops its row
        } else if (msg.rfind("tabs-close:", 0) == 0) {
            // By number, looked up one at a time: closing changes the list.
            for (const uint64_t id : tabs_page::parse_ids(msg.substr(11)))
                if (WinTab* t = tab_of(id)) close_tab(t);
        } else {
            const tabs_page::SavePayload save = tabs_page::parse_save_payload(msg.substr(14));
            if (!save.ok) return;
            size_t saved = 0, already = 0;
            for (auto id = save.ids.rbegin(); id != save.ids.rend(); ++id) {  // new bookmarks go first: keeps the list order
                WinTab* t = tab_of(*id);
                if (!t || t->isolated || t->tor || t->goudp_view || config.tor_whole_browser) continue;
                const std::string url = life_session_address(t);
                if (!is_web_uri(url)) continue;
                if (bookmarks.find_equivalent(url)) { ++already; continue; }
                bookmarks.add_or_update_page(url, t->title == "New Tab" ? std::string() : t->title);
                bookmarks.move_to_folder(url, save.folder);
                ++saved;
            }
            if (saved) bookmarks_changed();
            set_toast(tabs_page::saved_message(saved, already));
        }
    }

    // ==================== WEBSITE APPS: THE PAGE perow://apps/ ====================
    // Another window of an app, in this profile. The address goes through the environment (start_url.hpp), as on Linux.
    bool wp_open_app(const std::string& url) {
        wchar_t exe[MAX_PATH] = {};
        const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (n == 0 || n >= MAX_PATH || !app_window::valid_address(url)) return false;
        const std::string profile = profiles::profile_option(profiles::active_id());
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\" " + (profile.empty() ? std::wstring() : to_wide(profile) + L" ") + L"--app";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        start_url::set_env(url);
        const BOOL ok = CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
        start_url::set_env("");
        if (!ok) return false;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }
    void wp_open_app_or_say(const std::string& url) {
        if (!wp_open_app(url)) set_toast("Could not open a new window.");
    }
    void wp_apps_message(WinTab* sender, const std::string& msg) {
        std::map<std::string, std::string> fields;
        const int sender_id = sender->id;
        if (msg.rfind("app-create:", 0) != 0) { wp_app_step(sender_id, msg, fields, std::string()); return; }
        if (msg.size() > 8192 || !p3win::json_string_members(msg.substr(11), fields)) return;
        // The icon the website shows in an open tab goes into the shortcut.
        const std::string host = favicon_cache::host_of(fields["url"]);
        for (auto& t : tabs) {
            if (host.empty() || t->isolated || t->tor || t->goudp_view || t->internal_doc || !t->webview ||
                favicon_cache::host_of(t->url) != host)
                continue;
            ComPtr<ICoreWebView2_15> w15;
            if (FAILED(t->webview.As(&w15)) || !w15) continue;
            const std::shared_ptr<bool> ia = alive;
            const HRESULT asked = w15->GetFavicon(COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG,
                Callback<ICoreWebView2GetFaviconCompletedHandler>([this, ia, sender_id, msg, fields](HRESULT hr, IStream* stream) -> HRESULT {
                    if (*ia) wp_app_step(sender_id, msg, fields, SUCCEEDED(hr) && stream ? stream_bytes(stream, 256 * 1024) : std::string());
                    return S_OK;
                }).Get());
            if (SUCCEEDED(asked)) return;
        }
        wp_app_step(sender_id, msg, fields, std::string());
    }
    // "Keep me signed in on this website": the site goes on the list of "Stay signed in", as on Linux.
    void wp_app_keep(app_window::PageStep& step) {
        // The app of a website with the rule "iso" or "tor" keeps no sign-in: the website is not put on the list.
        const std::string rule = site_modes::mode_for_address(site_rules, step.keep_url, account.api_origin, config.tor_whole_browser);
        if (rule == "iso" || rule == "tor") {
            step.toast = "Isolated tabs always forget your sign-ins.";
        } else if (!step.keep_url.empty() && !config.tor_whole_browser) {
            const std::string site = site_modes::base_domain(PrivacyManager::extract_site_host(step.keep_url));
            const std::string said = ks_set_site(site, true);
            if (!kept_cookies::is_on(config, privacy, config.config_path(), site)) step.toast = said;  // not kept: say so
        }
    }
    // One message of the page (app_window::page_message), then what Windows adds: the Start menu shortcut.
    void wp_app_step(int sender_id, const std::string& msg, const std::map<std::string, std::string>& fields, const std::string& icon) {
        app_window::PageStep step = app_window::page_message(msg, fields, icon);
        wp_app_keep(step);
        const std::filesystem::path apps = site_apps::applications_dir();
        if (step.created) {
            const std::string url = step.open_url;
            bool linked = false;
            for (const site_apps::App& a : site_apps::list())
                if (a.url == url) linked = win_shortcuts::write(apps, a, icon);
            if (!linked) set_toast(site_apps::kNotWritten);
            else show_status_toast_action(step.toast, "Open", [this, url]() { wp_open_app_or_say(url); }, 8000);
        } else if (!step.open_url.empty()) {
            wp_open_app_or_say(step.open_url);
        } else {
            if (msg.rfind("app-remove:", 0) == 0 && step.reload) win_shortcuts::remove(apps, msg.substr(11));
            if (!step.toast.empty()) set_toast(step.toast);
        }
        if (WinTab* t = find_tab_id(sender_id); step.reload && wp_shows(t, "perow://apps"))
            navigate_tab(t, "perow://apps/");  // an empty form, the list as it is now
    }
    // "Make this website an app": where it leads, or "" when it is not offered for the shown tab.
    std::string wp_app_add_address() {
        if (!cur || !is_web(cur)) return std::string();
        return app_window::add_address(cur->url, cur->title, cur->isolated || cur->tor || cur->goudp_view || config.tor_whole_browser);
    }

    // ==================== WEBSITE APPS: THE WINDOW ("--app=") ====================
    // One website, no tab strip and no toolbar: the caption row holds the title, and the address line (app_window.hpp)
    // appears under it while the page is not the app's website. A pop-up of the website (a sign-in) is a tab of this
    // window that covers the app until it closes; every other new tab is a normal window.
    std::string wp_app_name_;
    app_window::Facts wp_facts_;
    std::wstring wp_title_;
    std::string wp_link_;      // the link the user just clicked on the app's page
    ULONGLONG wp_link_at_ = 0;
    bool wp_refreshing_ = false, wp_icon_set_ = false;

    static bool wp_app() { return app_window::active(); }
    void wp_app_open() {
        const std::string app = app_window::state().address;
        site_apps::App entry;
        wp_app_name_ = site_apps::find_in(site_apps::applications_dir(), app, profiles::active_id(), entry)
                           ? entry.name : app_window::bare_host(app_window::web(app).host);
        layout();
        open_tab(app, true);
        prune_bookmark_icons();
    }
    int wp_app_line_h() const { return wp_app() && wp_facts_.show && !is_fullscreen ? px(28) : 0; }
    void wp_app_layout(int w, int h) {
        for (int id : {kIdTabBar, kIdBack, kIdFwd, kIdReload, kIdHome, kIdUrl, kIdSec, kIdBookmark, kIdDl, kIdShare, kIdPrivacy,
                       kIdCmdBtn, kIdExt, kIdAiBtn, kIdTheme, kIdMenu, kIdNewTabBtn, kIdRunCmd,
                       kIdPlaying, kIdSide, kIdPasswords})  // the music button lay over the start of the title
            if (HWND c = GetDlgItem(hwnd, id)) ShowWindow(c, SW_HIDE);
        if (bmbar) ShowWindow(bmbar, SW_HIDE);
        ShowWindow(cmd_edit, SW_HIDE);
        ShowWindow(toast_lbl, SW_SHOW);
        tool_y = cap_row_h();
        const int bottom = h - px(24);
        RECT wrc{0, cap_row_h() + wp_app_line_h(), w, bottom};
        place_pages(wrc);
        MoveWindow(toast_lbl, px(6), bottom + px(2), w - px(12), px(18), TRUE);
        p1_layout_chrome(0, bottom, w);
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    // The address really shown: what the view committed to, never one that was only asked for.
    std::string wp_app_shown(WinTab* t) {
        if (!t) return std::string();
        if (t->internal_doc) return t->url;
        const std::string u = life_session_address(t);
        return u == "about:blank" ? std::string() : u;
    }
    void wp_app_refresh() {
        if (!wp_app() || wp_refreshing_ || !cur) return;
        wp_refreshing_ = true;
        const std::string app = app_window::state().address, shown = wp_app_shown(cur);
        const app_window::Facts f = app_window::facts(app, shown, p3_on_error_page(cur), cur != tabs.front().get());
        const std::wstring title = to_wide(app_window::title(app, wp_app_name_, shown, cur->title == "New Tab" ? std::string() : cur->title,
                                                             ui_i18n::say("Unknown address")));
        const bool moved = f.show != wp_facts_.show;
        const bool changed = moved || title != wp_title_ || f.host != wp_facts_.host || f.address != wp_facts_.address ||
                             f.words != wp_facts_.words || f.not_secure != wp_facts_.not_secure;
        wp_facts_ = f;
        if (title != wp_title_) { wp_title_ = title; SetWindowTextW(hwnd, title.c_str()); }
        if (!wp_icon_set_ && cur->favicon && app_window::own_site(app, shown)) {  // the window's icon is its website's
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(CopyIcon(cur->favicon)));
            wp_icon_set_ = true;
        }
        if (moved) layout();
        else if (changed) InvalidateRect(hwnd, nullptr, TRUE);
        wp_refreshing_ = false;
    }
    void wp_paint_app(HDC dc, const RECT& client) {
        const int cap = cap_row_h();
        fill_rc(dc, RECT{0, 0, client.right, cap}, col.bar);
        for (int k = 1; k <= 3; ++k) draw_caption(dc, caption_rect(k, client.right), k);
        const RECT title{px(12), 0, caption_rect(1, client.right).left - px(8), cap};
        draw_text_rc(dc, wp_title_, title, window_active ? col.fg : col.muted, menu_font, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        if (!wp_app_line_h()) return;
        const int bottom = cap + wp_app_line_h();
        fill_rc(dc, RECT{0, cap, client.right, bottom}, col.bar);
        fill_rc(dc, RECT{0, bottom - 1, client.right, bottom}, col.border);
        int x = px(12);
        // The end of the host is never cut away: a host too long for the line loses its front.
        auto part = [&](const std::string& text, COLORREF color, bool host) {
            const std::wstring wide = to_wide(text);
            const int room = std::max(0, static_cast<int>(client.right) - x - px(12));
            if (wide.empty() || room == 0) return;
            SIZE size{};
            const HGDIOBJ old = SelectObject(dc, menu_font);
            GetTextExtentPoint32W(dc, wide.c_str(), static_cast<int>(wide.size()), &size);
            SelectObject(dc, old);
            const RECT r{x, cap, x + std::min<int>(size.cx, room), bottom};
            draw_text_rc(dc, wide, r, color, menu_font, DT_VCENTER | (host ? DT_RIGHT : DT_LEFT | DT_END_ELLIPSIS));
            x = r.right + px(10);
        };
        if (wp_facts_.not_secure) part(ui_i18n::say("Not secure"), col.danger, false);
        if (!wp_facts_.words.empty()) part(ui_i18n::say(wp_facts_.words), col.muted, false);
        part(wp_facts_.host.empty() ? ui_i18n::say("Unknown address") : wp_facts_.host, col.fg, true);
        part(wp_facts_.address, col.muted, false);
    }

    // Says which link the user clicked: the engine does not tell a followed link from a sent form or a script.
    static const wchar_t* wp_link_script() {
        return L"(function(){if(window!==window.top)return;function note(e){if(!e.isTrusted)return;var p=e.composedPath?e.composedPath():[];"
               L"for(var i=0;i<p.length;i++){var a=p[i];if(a&&(a.tagName==='A'||a.tagName==='AREA')&&typeof a.href==='string'&&a.href){"
               L"if(window.chrome&&chrome.webview)chrome.webview.postMessage('app-link:'+a.href);return;}}}"
               L"addEventListener('click',note,true);addEventListener('auxclick',note,true);})();";
    }
    bool wp_app_link_message(const std::string& msg) {
        if (!wp_app() || msg.rfind("app-link:", 0) != 0 || msg.size() > 4096) return false;
        wp_link_ = msg.substr(9);
        wp_link_at_ = GetTickCount64();
        return true;
    }
    void wp_open_outside(const std::string& url, bool wants_private) {
        const std::string said = app_window::open_outside(url.empty() ? config.new_tab_url() : url, wants_private,
            [this](const std::string& u) { return spawn_window(u); }, static_cast<long long>(GetTickCount64()));
        if (!said.empty()) set_toast(said);
    }
    // True: `u` is a link the user followed out of the app; it was opened in a normal window.
    bool wp_app_leaves(WinTab* t, const std::string& u, bool new_window) {
        if (!wp_app() || wp_link_.empty() || u != wp_link_ || GetTickCount64() - wp_link_at_ > 1500) return false;
        wp_link_.clear();
        if (!app_window::leaves(app_window::state().address, wp_app_shown(t), u, app_window::Nav::Link, new_window)) return false;
        wp_open_outside(u, false);
        return true;
    }
    // Actions that need the tab strip or the toolbar an app window does not have.
    bool wp_app_blocks(const std::string& id) {
        if (!wp_app()) return false;
        static const char* const kNone[] = {"tab_switcher", "tab_search", "palette", "focus_url", "split", "tabs_page", "reopen_tab",
                                            "reopen_window", "recently_closed", "pin_tab", "bookmarks_bar", "menu", "move_tab_left",
                                            "move_tab_right", "ai_panel", "close_other_tabs", "close_tabs_right", "duplicate_tab",
                                            "reading_list", "notes", "new_iso_tab", "new_tor_tab"};
        for (const char* none : kNone)
            if (id == none) { set_toast(app_window::kNoSwitch); return true; }
        return false;
    }
    // The window's close button closes a pop-up first, as its own window would.
    bool wp_app_close_popup() {
        if (!wp_app() || tabs.size() < 2 || !cur || cur == tabs.front().get()) return false;
        close_tab(cur);
        return true;
    }

    // ==================== USER SCRIPTS ====================
    // The engine holds the scripts of each tab by a number; `turn` tells the numbers of an older list apart.
    struct WpScripts { int turn = 0; std::vector<std::wstring> ids; };
    std::map<int, WpScripts> wp_script_ids;
    std::filesystem::file_time_type wp_scripts_seen{};

    static bool wp_may_script(const WinTab* t, bool tor_whole_browser) {
        return t && gtk_user_scripts::may_run(t->goudp_view, t->isolated, t->tor, tor_whole_browser);
    }
    // The change mark another window renames into place after a change (gtk_user_scripts::tell_windows).
    static std::filesystem::file_time_type wp_scripts_mark() {
        std::error_code ec;
        const auto at = std::filesystem::last_write_time(gtk_user_scripts::changed_mark(UserConfig::data_root_dir()), ec);
        return ec ? std::filesystem::file_time_type{} : at;
    }
    // Hands the engine the scripts that are on, in place of those it had for this tab. Ordinary tabs only.
    void wp_scripts_attach(WinTab* t, ICoreWebView2* view) {
        if (!view || !wp_may_script(t, config.tor_whole_browser)) return;
        WpScripts& held = wp_script_ids[t->id];
        for (const std::wstring& id : held.ids) view->RemoveScriptToExecuteOnDocumentCreated(id.c_str());
        held.ids.clear();
        const int turn = ++held.turn, tab = t->id;
        const std::shared_ptr<bool> ia = alive, ta = t->alive;
        const ComPtr<ICoreWebView2> kept = view;
        for (const user_scripts::Script& s : user_scripts::all(UserConfig::data_root_dir())) {
            gtk_user_scripts::Ready r;
            if (!gtk_user_scripts::prepare(s, r)) continue;
            view->AddScriptToExecuteOnDocumentCreated(to_wide(builtin_answers::injected_script(r)).c_str(),
                Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                    [this, ia, ta, kept, tab, turn](HRESULT hr, LPCWSTR id) -> HRESULT {
                        if (!*ia || !*ta || FAILED(hr) || !id) return S_OK;
                        WpScripts& now = wp_script_ids[tab];
                        if (now.turn == turn) now.ids.push_back(id);
                        else kept->RemoveScriptToExecuteOnDocumentCreated(id);  // the list changed meanwhile
                        return S_OK;
                    }).Get());
        }
    }
    void wp_scripts_rebuild() {
        wp_scripts_seen = wp_scripts_mark();
        for (auto& t : tabs) wp_scripts_attach(t.get(), t->webview.Get());
    }
    // Before a page is loaded: another window may have changed the scripts.
    void wp_scripts_follow() {
        if (wp_scripts_mark() != wp_scripts_seen) wp_scripts_rebuild();
    }
    void wp_scripts_message(WinTab* tab, const std::string& msg) {
        const gtk_user_scripts::Request request = gtk_user_scripts::parse_message(msg);
        if (request.kind == gtk_user_scripts::Request::None) return;
        const std::string why = gtk_user_scripts::apply(UserConfig::data_root_dir(), request);
        // The page says itself when a switch or Remove failed; for Add the reason is only known here.
        if (!why.empty() && request.kind == gtk_user_scripts::Request::Add) set_toast(why);
        wp_scripts_rebuild();
        navigate_tab(tab, "perow://scripts/");
    }

    // A bookmarklet: run once on the shown website, and only there.
    bool wp_may_bookmarklet() {
        return cur && !cur->internal_doc && cur->webview &&
               gtk_user_scripts::may_start(cur->url, cur->goudp_view, cur->isolated, cur->tor, config.tor_whole_browser);
    }
    void wp_run_bookmarklet(const std::string& id) {
        if (!wp_may_bookmarklet()) return;
        for (const user_scripts::Script& s : gtk_user_scripts::bookmarklets(UserConfig::data_root_dir(), true))
            if (s.id == id) {
                cur->webview->ExecuteScript(to_wide("if(location.protocol==='http:'||location.protocol==='https:'){\n" + s.code + "\n}").c_str(), nullptr);
                return;
            }
    }

    // A ".user.js" page: offered once it is read. Never in an isolated or Tor tab.
    void wp_scripts_ask(WinTab* t) {
        if (t != cur || !wp_may_script(t, config.tor_whole_browser) || t->internal_doc || !gtk_user_scripts::user_js_address(t->url))
            return;
        const int tab = t->id;
        const std::string url = t->url;
        show_status_toast_action(gtk_user_scripts::kAskText, "Add", [this, tab, url]() { wp_scripts_add_page(tab, url); }, 15000);
    }
    // "Add", after the press: the page's text is read now and stored as a new script, which is off. Only a text page
    // with a user script header: never a bookmarklet.
    void wp_scripts_add_page(int tab, const std::string& url) {
        WinTab* t = find_tab_id(tab);
        if (!t || t->url != url || !t->webview || !wp_may_script(t, config.tor_whole_browser)) return;
        const std::shared_ptr<bool> ia = alive, ta = t->alive;
        t->webview->ExecuteScript(
            L"(function(){var p=document.body&&document.body.firstElementChild,s=p&&p.tagName==='PRE'?p.textContent:'';"
            L"return {t:String(document.contentType),n:s.length,s:s.length>512000?'':s};})()",
            Callback<ICoreWebView2ExecuteScriptCompletedHandler>([this, ia, ta](HRESULT hr, LPCWSTR json) -> HRESULT {
                if (!*ia || !*ta || FAILED(hr) || !json) return S_OK;
                passkeys::Json j;
                const std::string answer = to_utf8(json);
                const passkeys::Json *type = nullptr, *text = nullptr;
                if (answer.size() <= 6 * gtk_user_scripts::kMaxBytes + 256 && passkeys::json_parse(answer, j, 2)) {
                    type = j.find("t");
                    text = j.find("s");
                }
                std::string problem, id;
                if (!type || !text || !type->is_string() || !text->is_string() || !gtk_user_scripts::text_type(type->string))
                    problem = gtk_user_scripts::kUnreadable;
                else if (text->string.empty() || text->string.size() > gtk_user_scripts::kMaxBytes)
                    problem = text->string.empty() ? gtk_user_scripts::kUnreadable : gtk_user_scripts::kTooLarge;
                else
                    problem = user_scripts::add(UserConfig::data_root_dir(), text->string, id, user_scripts::Take::HeaderOnly);
                if (!problem.empty()) { set_toast(problem); return S_OK; }
                gtk_user_scripts::tell_windows(UserConfig::data_root_dir());
                user_scripts::just_added() = id;  // before the page of scripts is drawn
                wp_scripts_rebuild();
                open_tab("perow://scripts/", true);
                return S_OK;
            }).Get());
    }
