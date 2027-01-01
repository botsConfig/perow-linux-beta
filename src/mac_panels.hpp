// macOS: the side panel, the list under the download button, pause and continue of downloads, "Paste and go" and the
// command bar entry (by roman a. s. arco). The rules are the shared ones of Windows and Linux (side_panel*.hpp,
// downloads_panel*.hpp, download_resume*.hpp) and mac_panels_logic.hpp. Members of BrowserApp::Impl, included inside
// it. Main thread only; every block asks the alive flag first. The side panel's web view is no tab: it shows nothing
// but the panel's page, and only its own messages are read here.
#pragma once

// ---- set by mac_panels_wire() (mac_panels_wire.hpp), once the controller exists ----
std::function<std::string(const std::string&)> mac_history_title;
std::function<void(const std::string&)> mac_open_background;  // a new tab behind the shown one
std::function<void()> mac_save_reading;                       // the shown page onto the reading list
std::function<void(const std::string&)> mac_dl_page_action;   // "download-open:<id>" and the like, as the page posts them
std::function<WKWebView*()> mac_shared_view;                  // a view of the shared profile, for downloads only
std::function<bool()> mac_other_popover;
std::function<void()> mac_close_suggestions;

static double mac_now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ==================== SIDE PANEL ====================
static constexpr CGFloat kMacHandleWidth = 5;
NSView* mac_body = nil;    // side panel and pages; takes the pages' place in apply_layout()
NSView* mac_sp_box = nil;  // the panel: its web view and the edge that is dragged
NSView* mac_sp_line = nil;  // the 1pt line of that edge
NSLayoutConstraint* mac_sp_w = nil;
WKWebView* mac_sp_view = nil;
HyMacPanelWeb* mac_sp_web = nil;
NSTimer* mac_sp_timer = nil;
side_panel::List mac_sp_last;  // what the page asked for last
std::string mac_sp_sent, mac_sp_key, mac_sp_stamp;  // the answer it has; what page and list were made from
int mac_sp_can_save = -1;                           // what the page was told about "Save this page"; -1: nothing yet
bool mac_sp_loaded = false, mac_sp_focus_pending = false;

bool mac_sp_shown() const { return mac_sp_box && !mac_sp_box.hidden; }

// Puts the panel's place left of the pages. Before the first apply_layout().
void mac_sp_install() {
    if (mac_body || !root_view || !pages_view || !window) return;
    NSView* pages = pages_view;
    NSView* body = [[NSView alloc] initWithFrame:NSZeroRect];
    NSView* box = [[NSView alloc] initWithFrame:NSZeroRect];
    HyMacHandle* handle = [[HyMacHandle alloc] initWithFrame:NSZeroRect];
    NSView* line = [[NSView alloc] initWithFrame:NSZeroRect];
    for (NSView* v in @[body, box, handle, line]) v.translatesAutoresizingMaskIntoConstraints = NO;
    box.wantsLayer = YES;
    box.layer.masksToBounds = YES;
    box.hidden = YES;
    line.wantsLayer = YES;
    [pages removeFromSuperview];  // takes the constraints that tied it to the window with it
    [root_view addSubview:body positioned:NSWindowBelow relativeTo:nil];
    [body addSubview:box];
    [body addSubview:pages];
    [box addSubview:handle];
    [handle addSubview:line];
    mac_sp_w = [box.widthAnchor constraintEqualToConstant:0];
    [NSLayoutConstraint activateConstraints:@[
        [body.trailingAnchor constraintEqualToAnchor:root_view.trailingAnchor],
        [box.leadingAnchor constraintEqualToAnchor:body.leadingAnchor], [box.topAnchor constraintEqualToAnchor:body.topAnchor],
        [box.bottomAnchor constraintEqualToAnchor:body.bottomAnchor], mac_sp_w,
        [pages.leadingAnchor constraintEqualToAnchor:box.trailingAnchor], [pages.trailingAnchor constraintEqualToAnchor:body.trailingAnchor],
        [pages.topAnchor constraintEqualToAnchor:body.topAnchor], [pages.bottomAnchor constraintEqualToAnchor:body.bottomAnchor],
        [handle.trailingAnchor constraintEqualToAnchor:box.trailingAnchor], [handle.topAnchor constraintEqualToAnchor:box.topAnchor],
        [handle.bottomAnchor constraintEqualToAnchor:box.bottomAnchor], [handle.widthAnchor constraintEqualToConstant:kMacHandleWidth],
        [line.centerXAnchor constraintEqualToAnchor:handle.centerXAnchor], [line.widthAnchor constraintEqualToConstant:1],
        [line.topAnchor constraintEqualToAnchor:handle.topAnchor], [line.bottomAnchor constraintEqualToAnchor:handle.bottomAnchor],
    ]];
    auto guard = alive;
    handle.dragged = ^(CGFloat x) { if (guard->load()) mac_sp_drag(x); };
    handle.released = ^{
        if (!guard->load()) return;
        config.save();
        mac_sp_key = side_panel::look_key(config);
    };
    mac_sp_box = box;
    mac_sp_line = line;
    mac_body = body;
    pages_view = body;
    // A window made narrow hides the panel, a wide one brings it back.
    [[NSNotificationCenter defaultCenter] addObserverForName:NSWindowDidResizeNotification object:window queue:nil
                                                  usingBlock:^(NSNotification* note) {
        if (!guard->load()) return;
        mac_sp_layout();
        mac_tb_update();  // the button shows whether the panel is open
    }];
    mac_sp_layout();
}

void mac_sp_layout() {
    if (!mac_body) return;
    const double sc = std::clamp(config.ui_scale, 0.75, 2.0);
    const bool show = mac_panels::side_panel_shows(config.side_panel_open, window.contentView.bounds.size.width, sc, in_media_fs);
    if (!show) {
        if (!mac_sp_shown()) return;
        const bool had_keys = mac_sp_has_keys();
        mac_sp_box.hidden = YES;
        mac_sp_w.constant = 0;
        mac_sp_focus_pending = false;
        [mac_sp_timer invalidate];
        mac_sp_timer = nil;
        if (had_keys) mac_sp_focus_page();
        return;
    }
    mac_sp_line.layer.backgroundColor = hy_color(config.palette().border).CGColor;
    mac_sp_ensure_view();
    mac_sp_w.constant = std::floor(side_panel::clamp_width(config.side_panel_width) * sc) + kMacHandleWidth;
    mac_sp_box.hidden = NO;
    if (!mac_sp_timer) {
        auto guard = alive;
        mac_sp_timer = [NSTimer scheduledTimerWithTimeInterval:0.5 repeats:YES block:^(NSTimer* t) {
            if (!guard->load()) { [t invalidate]; return; }
            mac_sp_tick();
        }];
    }
}

void mac_sp_drag(CGFloat window_x) {
    const double left = [mac_sp_box convertPoint:NSMakePoint(0, 0) toView:nil].x;
    const int width = mac_panels::width_after_drag(window_x - left, std::clamp(config.ui_scale, 0.75, 2.0));
    if (width == config.side_panel_width) return;
    config.side_panel_width = width;
    mac_sp_layout();
}

void mac_sp_ensure_view() {
    if (mac_sp_view || !mac_sp_box) return;
    HyMacPanelWeb* web = [[HyMacPanelWeb alloc] init];
    auto guard = alive;
    web.message = ^(WKScriptMessage* message) { if (guard->load()) mac_sp_message(message); };
    web.loaded = ^{
        if (!guard->load()) return;
        mac_sp_loaded = true;
        if (mac_sp_focus_pending) { mac_sp_focus_pending = false; mac_sp_focus_search(); }
    };
    web.gone = ^{ if (guard->load()) mac_sp_load(); };
    WKWebViewConfiguration* cfg = [[WKWebViewConfiguration alloc] init];
    cfg.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
    [cfg.userContentController addScriptMessageHandler:web name:@"horeyeus"];
    mac_onion::add(cfg.userContentController);
    WKWebView* view = [[WKWebView alloc] initWithFrame:NSZeroRect configuration:cfg];
    view.navigationDelegate = web;
    view.customUserAgent = hy_mac_ns(build_user_agent());
    view.translatesAutoresizingMaskIntoConstraints = NO;
    [mac_sp_box addSubview:view];
    [NSLayoutConstraint activateConstraints:@[
        [view.leadingAnchor constraintEqualToAnchor:mac_sp_box.leadingAnchor],
        [view.trailingAnchor constraintEqualToAnchor:mac_sp_box.trailingAnchor constant:-kMacHandleWidth],
        [view.topAnchor constraintEqualToAnchor:mac_sp_box.topAnchor], [view.bottomAnchor constraintEqualToAnchor:mac_sp_box.bottomAnchor],
    ]];
    mac_sp_web = web;
    mac_sp_view = view;
    mac_sp_load();
}

void mac_sp_load() {
    if (!mac_sp_view) return;
    mac_sp_last = side_panel::List();
    mac_sp_sent.clear();
    mac_sp_can_save = -1;
    mac_sp_loaded = false;
    mac_sp_key = side_panel::look_key(config);
    if (@available(macOS 11.0, *)) mac_sp_view.pageZoom = std::clamp(config.ui_scale, 0.5, 3.0);
    const std::string html = finish_builtin_page(side_panel::page_html(config), config, false);
    mac_sp_web.loadPending = YES;
    [mac_sp_view loadHTMLString:hy_mac_ns(html) baseURL:nil];
}

void mac_sp_set_open(bool on) {
    config.side_panel_open = on;
    config.save();
    mac_sp_layout();
    mac_tb_update();
    if (on) mac_sp_focus_search();
}

// The toolbar button, the shortcut and the menu.
void mac_sp_toggle() {
    if (!mac_body || in_media_fs) return;
    if (mac_sp_shown()) mac_sp_set_open(false);
    else if (!mac_panels::side_panel_shows(true, window.contentView.bounds.size.width, std::clamp(config.ui_scale, 0.75, 2.0), false))
        show_toast(ui_i18n::say("The window is too narrow for the side panel."));
    else mac_sp_set_open(true);
}

void mac_sp_run(const std::string& js) {
    if (mac_sp_view) [mac_sp_view evaluateJavaScript:hy_mac_ns(js) completionHandler:nil];
}

// Opening puts the keyboard into the search field.
void mac_sp_focus_search() {
    if (!mac_sp_shown()) return;
    if (!mac_sp_view || !mac_sp_loaded) { mac_sp_focus_pending = true; return; }
    [window makeFirstResponder:mac_sp_view];
    mac_sp_run("(function(){var i=document.querySelector('.side-head input');if(i)i.focus();})()");
}

void mac_sp_focus_page() {
    if (WKWebView* wv = active_view()) [window makeFirstResponder:wv];
}

bool mac_sp_has_keys() const {
    if (!mac_sp_shown() || !window) return false;
    NSResponder* r = window.firstResponder;
    return [r isKindOfClass:[NSView class]] && [(NSView*)r isDescendantOf:mac_sp_box];
}

// Escape clears the search; with nothing to clear the keyboard goes to the website. The panel stays open.
void mac_sp_escape() {
    if (!mac_sp_view) return;
    auto guard = alive;
    [mac_sp_view evaluateJavaScript:@"(function(){var i=document.querySelector('.side-head input');if(i&&i.value){i.value='';"
                                    @"i.dispatchEvent(new Event('input',{bubbles:true}));i.focus();return 'cleared';}return 'page';})()"
                  completionHandler:^(id result, NSError* error) {
                      if (guard->load() && [result isKindOfClass:[NSString class]] && [(NSString*)result isEqualToString:@"page"])
                          mac_sp_focus_page();
                  }];
}

std::vector<side_panel::Row> mac_sp_rows(const std::string& section) const {
    return side_panel::rows_of(section, bookmarks, privacy, reading, [this](const std::string& url) {
        return mac_history_title ? mac_history_title(url) : std::string();
    });
}

// An address is acted on only when the list its row came from has it.
bool mac_sp_listed(const std::string& section, const std::string& url) const {
    const std::vector<side_panel::Row> rows = mac_sp_rows(section);
    return std::any_of(rows.begin(), rows.end(), [&](const side_panel::Row& r) { return r.url == url; });
}

// Titles come after their visit: the newest one is part of what the history list is made from.
std::string mac_sp_list_stamp(const std::string& section) const {
    const auto& urls = privacy.history();
    const std::uint64_t titles = (urls.empty() || !mac_history_title) ? 0 : std::hash<std::string>{}(mac_history_title(urls.back()));
    return side_panel::list_stamp(section, static_cast<std::int64_t>(std::time(nullptr)), bookmarks, privacy, reading, titles);
}

// Answers the page's last question; without `always` only when the answer is another one than before.
void mac_sp_flush(bool always) {
    if (!mac_sp_shown() || !mac_sp_loaded || !mac_sp_last.ok) return;
    bool more = false;
    mac_sp_stamp = mac_sp_list_stamp(mac_sp_last.section);
    const std::vector<side_panel::Row> rows = side_panel::pick(mac_sp_last, mac_sp_rows(mac_sp_last.section),
                                                               static_cast<std::int64_t>(std::time(nullptr)), more);
    std::string script = side_panel::answer_script(mac_sp_last, rows, more);
    if (!always && script == mac_sp_sent) return;
    mac_sp_sent = std::move(script);
    mac_sp_run(mac_sp_sent);
}

// "Save this page" is for websites: told once the page has asked for a list, and again when the answer changes.
void mac_sp_sync_save() {
    if (!mac_sp_shown() || !mac_sp_loaded || !mac_sp_last.ok) return;
    WKWebView* wv = active_view();
    const std::string u = (wv && wv.URL.absoluteString) ? std::string(wv.URL.absoluteString.UTF8String ?: "") : std::string();
    const int can = wv && !active_is_goudp() && ReadingList::is_savable_url(u) ? 1 : 0;
    if (can == mac_sp_can_save) return;
    mac_sp_can_save = can;
    mac_sp_run(can ? "sideCanSave(true);" : "sideCanSave(false);");
}

// While the panel is shown: a changed look loads the page again, and a change no one announced reaches the list.
void mac_sp_tick() {
    if (!mac_sp_shown()) return;
    if (side_panel::look_key(config) != mac_sp_key) { mac_sp_layout(); mac_sp_load(); return; }
    mac_sp_sync_save();
    if (mac_sp_last.ok && mac_sp_list_stamp(mac_sp_last.section) != mac_sp_stamp) mac_sp_flush(false);
}

void mac_sp_message(WKScriptMessage* message) {
    if (!mac_sp_view || message.webView != mac_sp_view || !message.frameInfo.mainFrame) return;
    if (![message.body isKindOfClass:[NSString class]]) return;
    NSString* source = message.frameInfo.request.URL.absoluteString;
    if (source.length && ![source isEqualToString:@"about:blank"]) return;
    const std::string msg([(NSString*)message.body UTF8String] ?: "");
    const std::string prefix = "@internal:" + config.bridge_token + ":";
    if (msg.size() > side_panel::kMaxMessageBytes || msg.rfind(prefix, 0) != 0) return;
    const std::string body = msg.substr(prefix.size());
    std::string json;
    auto rest = [&](const char* verb) {
        if (body.rfind(verb, 0) != 0) return false;
        json = body.substr(std::string(verb).size());
        return true;
    };
    auto guard = alive;
    if (rest("side-list:")) {
        const side_panel::List list = side_panel::parse_list(json);
        if (!list.ok) return;
        mac_sp_last = list;
        if (list.section != config.side_panel_section) {
            config.side_panel_section = list.section;
            config.save();
        }
        mac_sp_loaded = true;
        mac_sp_flush(true);
        mac_sp_sync_save();
    } else if (rest("side-open:")) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (!act.ok || !mac_sp_last.ok || !mac_sp_listed(mac_sp_last.section, act.url)) return;
        const std::string url = act.url;
        const bool behind = act.flag;
        dispatch_async(dispatch_get_main_queue(), ^{  // out of the view's own callback
            if (!guard->load()) return;
            if (behind) { if (mac_open_background) mac_open_background(url); }
            else { navigate(url); mac_sp_focus_page(); }
        });
    } else if (rest("side-read:")) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (act.ok && mac_sp_listed("reading", act.url) && reading.set_read(act.url, act.flag)) mac_sp_flush(false);
    } else if (rest("side-remove:")) {
        const side_panel::Act act = side_panel::parse_act(json);
        if (!act.ok || !mac_sp_listed("reading", act.url)) return;
        std::string offline;
        reading.remove(act.url, offline);
        p3::delete_offline_copy(this, offline);  // the offline copy goes with the item
        mac_sp_flush(false);
    } else if (body == "side-save-page") {
        if (mac_save_reading) mac_save_reading();
        mac_sp_flush(false);
    } else if (body == "side-close") {
        dispatch_async(dispatch_get_main_queue(), ^{ if (guard->load()) mac_sp_set_open(false); });
    }
}

// ==================== THE QUESTION OR CAMERA BAR ====================
// "question_bar": what waits for an answer gets the keyboard (capture_state.hpp: which one first). A question of a page
// or about a permission is a sheet here. macOS draws no bar for a camera in use.
void mac_question_bar() {
    NSWindow* sheet = window.attachedSheet;
    const bool toast = p2::g_toast_btn && !p2::g_toast_btn.hidden;
    // The bar about a password takes the keyboard itself, so it is only asked for when no sheet stands before it.
    const bool save_login = !sheet && passwords().focus_bar();
    switch (capture_state::first_stop(sheet != nil, save_login, false, toast)) {
        case capture_state::KeyStop::Permission: [sheet makeKeyAndOrderFront:nil]; break;
        case capture_state::KeyStop::Toast: [window makeFirstResponder:p2::g_toast_btn]; break;
        case capture_state::KeyStop::None: show_toast(ui_i18n::say("There is no question right now.")); break;
        default: break;  // the password bar has it already
    }
}

// ==================== DOWNLOADS: PAUSE AND CONTINUE ====================
// WebKit pauses by cancelling: the cancel hands over resume data, and a second download made from it goes on into the
// same file. What is held lives in memory only.
struct MacDlHold {
    dl_pause::State state;                    // Running until paused or broken off
    NSData* data = nil;                       // what the engine needs to continue
    WKDownload* pausing = nil;                // cancelled for a pause, no answer yet
    __weak WKWebView* view = nil;             // where the download started: its cookies and route
    id<WKDownloadDelegate> delegate = nil;
    uint64_t total = 0;                       // length the server named
    bool continued = false;
};
std::map<uint64_t, MacDlHold> mac_dl_holds;
NSTimer* mac_dl_timer = nil;

uint64_t mac_dl_id(WKDownload* handle) const {
    for (const auto& a : active_downloads) if (a.second == handle) return a.first;
    return 0;
}
WKDownload* mac_dl_handle(uint64_t id) const {
    for (const auto& a : active_downloads) if (a.first == id) return a.second;
    return nil;
}
void mac_dl_drop_handle(uint64_t id) {
    active_downloads.erase(std::remove_if(active_downloads.begin(), active_downloads.end(),
                                          [id](const auto& a) { return a.first == id; }), active_downloads.end());
}

// Before the destination is chosen: can this download be paused later? True: `completion` was already answered here
// (a continued download; the engine keeps its destination and should not ask).
bool mac_dl_destination(WKDownload* download, NSURLResponse* response, void (^completion)(NSURL*)) {
    const uint64_t id = mac_dl_id(download);
    if (!id) return false;
    NSHTTPURLResponse* http = [response isKindOfClass:[NSHTTPURLResponse class]] ? (NSHTTPURLResponse*)response : nil;
    const auto found = mac_dl_holds.find(id);
    if (found != mac_dl_holds.end() && found->second.continued) {
        // Should it ask anyway, only a whole file sent again may take the place of the part; never a piece of one.
        DownloadItemInfo* d = find_download(id);
        if (!d || d->dest_path.empty() || !http || http.statusCode != 200) { completion(nil); return true; }
        std::error_code ec;
        fs::remove(fs::path(d->dest_path), ec);
        completion([NSURL fileURLWithPath:hy_mac_ns(d->dest_path)]);
        return true;
    }
    MacDlHold& h = mac_dl_holds[id];
    h.view = download.webView;
    std::map<std::string, std::string> headers;
    for (NSString* key in http.allHeaderFields) {
        NSString* value = http.allHeaderFields[key];
        headers[std::string(key.lowercaseString.UTF8String ?: "")] = std::string(value.UTF8String ?: "");
    }
    const long long length = response.expectedContentLength;
    const auto facts = download_resume::facts_of(headers, length > 0 ? static_cast<uint64_t>(length) : 0);
    NSString* method = download.originalRequest.HTTPMethod;
    h.total = facts.total;
    h.state = {dl_pause::Phase::Running, facts.ok && (!method || [method isEqualToString:@"GET"])};
    return false;
}

void mac_dl_pause(uint64_t id) {
    DownloadItemInfo* d = find_download(id);
    WKDownload* handle = mac_dl_handle(id);
    const auto found = mac_dl_holds.find(id);
    if (!d || !handle || found == mac_dl_holds.end() || d->status != "downloading" || d->dest_path.empty() ||
        !dl_pause::pausable(found->second.state)) {
        mac_dl_changed();  // the row shows what is true
        return;
    }
    refresh_download_progress();  // the bar stays where it is
    MacDlHold& h = found->second;
    h.state = dl_pause::step(h.state, dl_pause::Event::Pause);
    h.pausing = handle;
    h.delegate = handle.delegate;
    d->status = "paused";
    mac_dl_drop_handle(id);
    auto guard = alive;
    [handle cancel:^(NSData* data) { if (guard->load()) mac_dl_paused(id, handle, data); }];
    downloads_changed();
}

void mac_dl_paused(uint64_t id, WKDownload* handle, NSData* data) {
    const auto found = mac_dl_holds.find(id);
    if (found == mac_dl_holds.end() || found->second.pausing != handle) return;  // cancelled or finished meanwhile
    MacDlHold& h = found->second;
    h.pausing = nil;
    h.data = data.length ? data : nil;
    h.state = mac_panels::pause_answered(h.state, h.data != nil);
    if (h.state.phase == dl_pause::Phase::Dead)
        if (DownloadItemInfo* d = find_download(id)) d->status = dl_pause::kGone;
    downloads_changed();
}

void mac_dl_resume(uint64_t id) {
    DownloadItemInfo* d = find_download(id);
    const auto found = mac_dl_holds.find(id);
    if (!d || found == mac_dl_holds.end() || !found->second.data || !dl_pause::resumable(found->second.state)) {
        mac_dl_changed();
        return;
    }
    MacDlHold& h = found->second;
    WKWebView* view = h.view;
    const bool open = view && index_of(view) < tabs.size();
    switch (mac_panels::continue_in(p2::g_download_private.count(id) > 0, open, config.tor_whole_browser)) {
        case mac_panels::ContinueIn::NoPrivateTab:
            h.state = {dl_pause::Phase::Dead, false};
            h.data = nil;
            d->status = dl_pause::kGone;
            show_toast(ui_i18n::say("This download came from a private tab: open the link there again."));
            downloads_changed();
            return;
        case mac_panels::ContinueIn::NotOverTor:
            show_toast(ui_i18n::say("The download could not be continued."));
            mac_dl_changed();
            return;
        case mac_panels::ContinueIn::SharedProfile:
            view = mac_shared_view ? mac_shared_view() : nil;
            break;
        case mac_panels::ContinueIn::OwnView:
            break;
    }
    if (!view) { mac_dl_changed(); return; }
    h.state = dl_pause::step(h.state, dl_pause::Event::Continue);
    h.continued = true;
    d->status = "downloading";
    p2::g_download_sample.erase(id);  // the speed starts again
    if (@available(macOS 11.3, *)) {
        auto guard = alive;
        [view resumeDownloadFromResumeData:h.data completionHandler:^(WKDownload* download) {
            if (guard->load()) mac_dl_resumed(id, download);
            else [download cancel:^(NSData* unused) {}];
        }];
    }
    downloads_changed();
}

void mac_dl_resumed(uint64_t id, WKDownload* download) {
    const auto found = mac_dl_holds.find(id);
    if (found == mac_dl_holds.end() || found->second.state.phase != dl_pause::Phase::Asking || !download) {
        [download cancel:^(NSData* unused) {}];  // cancelled meanwhile
        return;
    }
    MacDlHold& h = found->second;
    download.delegate = h.delegate;
    active_downloads.emplace_back(id, download);
    h.state = dl_pause::step(h.state, dl_pause::Event::Answered);
    h.data = nil;
    downloads_changed();
}

void mac_dl_pause_resume(bool pause, const std::string& id) {
    for (const auto& d : downloads) {
        if (std::to_string(d.id) != id) continue;
        const uint64_t number = d.id;
        if (pause) mac_dl_pause(number);
        else mac_dl_resume(number);
        return;
    }
}

// The engine reports a failure. True: the download is held (to be continued) and is not over.
bool mac_dl_failed(WKDownload* download, NSData* data) {
    for (const auto& h : mac_dl_holds) if (h.second.pausing == download) return true;  // the pause's own answer follows
    const uint64_t id = mac_dl_id(download);
    DownloadItemInfo* d = find_download(id);
    const auto found = mac_dl_holds.find(id);
    if (!d || found == mac_dl_holds.end() || d->status == "canceled") return false;
    const dl_pause::State next = mac_panels::broke(found->second.state, data.length > 0);
    if (next.phase != dl_pause::Phase::Stopped) return false;
    refresh_download_progress();
    found->second.state = next;
    found->second.data = data;
    found->second.delegate = download.delegate;
    d->status = "stopped";
    const std::string name = d->filename;
    mac_dl_drop_handle(id);
    downloads_changed();
    show_toast(ui_i18n::say("DOWNLOAD FAILED: " + name));
    return true;
}

// It finished before the cancel of a pause arrived: it is a running download again, and then finished as usual.
void mac_dl_completed(WKDownload* download) {
    for (auto& h : mac_dl_holds) {
        if (h.second.pausing != download) continue;
        h.second.pausing = nil;
        h.second.state = dl_pause::step(h.second.state, dl_pause::Event::Complete);
        active_downloads.emplace_back(h.first, download);
        if (DownloadItemInfo* d = find_download(h.first)) d->status = "downloading";
        return;
    }
}

// "Cancel" on a download the engine holds no transfer for (paused, stopped, or not answered yet).
bool mac_dl_cancel_held(const std::string& id) {
    for (auto it = mac_dl_holds.begin(); it != mac_dl_holds.end(); ++it) {
        if (std::to_string(it->first) != id || mac_dl_handle(it->first)) continue;
        DownloadItemInfo* d = find_download(it->first);
        if (!d) return false;
        // The part that is there goes; a file that reached the named length is left alone.
        std::error_code ec;
        const fs::path part(d->dest_path);
        if (!d->dest_path.empty() && it->second.total > 0 && fs::is_regular_file(part, ec) && fs::file_size(part, ec) < it->second.total && !ec)
            fs::remove(part, ec);
        d->status = "canceled";
        p2::download_live_forget(it->first);
        mac_dl_holds.erase(it);
        return true;
    }
    return false;
}

// What the downloads page and the list offer for each row.
void mac_dl_flags() {
    for (const auto& h : mac_dl_holds) {
        DownloadLive& live = p2::g_download_live[h.first];
        const DownloadItemInfo* d = find_download(h.first);
        live.pausable = d && !d->dest_path.empty() && dl_pause::pausable(h.second.state);  // not while "where to save" is asked
        live.resumable = h.second.data != nil && dl_pause::resumable(h.second.state);
        if (h.second.state.phase != dl_pause::Phase::Running) live.speed = 0;
    }
}

// The open downloads pages take the rows as they are now.
void mac_dl_push() {
    mac_dl_flags();
    const std::string js = mac_panels::only_mac_builtin(build_downloads_update_js(downloads, &p2::g_download_live));
    for (WKWebView* wv : tabs)
        if ([wv.URL.scheme isEqualToString:@"perow"] && [wv.URL.host isEqualToString:@"downloads"])
            [wv evaluateJavaScript:hy_mac_ns(js) completionHandler:nil];
}

// Called by downloads_changed().
void mac_dl_changed() {
    for (auto it = mac_dl_holds.begin(); it != mac_dl_holds.end();) {
        const DownloadItemInfo* d = find_download(it->first);
        const bool over = !d || d->status == "completed" || d->status == "canceled" || d->status.rfind("failed", 0) == 0;
        if (!over) { ++it; continue; }
        const auto live = p2::g_download_live.find(it->first);
        if (live != p2::g_download_live.end()) live->second.pausable = live->second.resumable = false;
        it = mac_dl_holds.erase(it);
    }
    mac_dl_push();
    mac_dl_refresh();
    if (!active_downloads.empty()) mac_dl_tick_start();
}

void mac_dl_tick_start() {
    if (mac_dl_timer) return;
    auto guard = alive;
    mac_dl_timer = [NSTimer scheduledTimerWithTimeInterval:0.5 repeats:YES block:^(NSTimer* t) {
        if (!guard->load()) { [t invalidate]; return; }
        mac_dl_tick();
    }];
}

void mac_dl_tick() {
    if (!active_downloads.empty()) {
        refresh_download_progress();
        mac_dl_push();
    }
    if (mac_dl_pop && mac_dl_by_itself) {
        NSWindow* list = mac_dl_pop.contentViewController.view.window;
        if (list && NSPointInRect([NSEvent mouseLocation], list.frame)) mac_dl_until = mac_now() + 5;  // stays under the pointer
        if (mac_now() >= mac_dl_until) mac_dl_close();
    }
    mac_dl_refresh();
    if (active_downloads.empty() && !mac_dl_pop) {
        [mac_dl_timer invalidate];
        mac_dl_timer = nil;
    }
}

// ==================== THE LIST UNDER THE DOWNLOAD BUTTON ====================
enum class MacDlKind { Act, Ask, Back, Anyway, All, Clear };
struct MacDlRow {
    NSTextField* name = nil;
    NSTextField* line = nil;
    NSProgressIndicator* bar = nil;
};
NSPopover* mac_dl_pop = nil;
HyMacPopoverClose* mac_dl_closer = nil;
std::vector<MacDlRow> mac_dl_shown_rows;
std::string mac_dl_shape, mac_dl_asking;  // what the list was built for; the row that asks before it opens a program
bool mac_dl_by_itself = false;
double mac_dl_until = 0, mac_dl_closed_at = 0;
id mac_dl_monitor = nil;

std::vector<downloads_panel::Row> mac_dl_current() {
    mac_dl_flags();
    return download_panel_rows::rows(downloads, &p2::g_download_live);
}

// The download button.
void mac_dl_toggle() {
    if (mac_dl_pop) { mac_dl_close(); return; }
    if (mac_now() - mac_dl_closed_at < 0.3) return;  // this very press closed it
    mac_dl_open(false);
}

// A download started: the list shows it for five seconds without taking the keyboard.
void mac_dl_started() {
    if (!window) return;
    mac_dl_tick_start();
    if (mac_dl_pop) {
        if (mac_dl_by_itself) mac_dl_until = mac_now() + 5;
        mac_dl_refresh();
        return;
    }
    downloads_panel::When when;
    when.setting = config.downloads_popup;
    when.full_screen = in_media_fs;
    for (WKWebView* wv : {active_view(), split_view})
        if (wv && [wv.URL.scheme isEqualToString:@"perow"] && [wv.URL.host isEqualToString:@"downloads"]) when.page_in_front = true;
    when.other_popover = mac_other_popover && mac_other_popover();
    if (window.isMiniaturized || !downloads_panel::may_open_itself(when)) return;
    mac_dl_open(true);
}

void mac_dl_open(bool by_itself) {
    update_toolbar_state();  // the button shows with the first download
    [top_bar layoutSubtreeIfNeeded];
    NSView* anchor = mac_tb_anchor(downloads_btn);
    if (!anchor || !anchor.window) return;
    mac_dl_close();
    mac_dl_by_itself = by_itself;
    mac_dl_until = mac_now() + 5;
    mac_dl_asking.clear();
    NSPopover* pop = [[NSPopover alloc] init];
    pop.behavior = by_itself ? NSPopoverBehaviorApplicationDefined : NSPopoverBehaviorTransient;
    NSViewController* holder = [[NSViewController alloc] init];
    holder.view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 376, 120)];
    pop.contentViewController = holder;
    HyMacPopoverClose* closer = [[HyMacPopoverClose alloc] init];
    __weak NSPopover* weak_pop = pop;
    auto guard = alive;
    closer.closed = ^{
        if (!guard->load() || !mac_dl_pop || mac_dl_pop != weak_pop) return;  // closed by mac_dl_close()
        mac_dl_pop = nil;
        mac_dl_closed_at = mac_now();
        mac_dl_unmonitor();
    };
    pop.delegate = closer;
    mac_dl_closer = closer;
    mac_dl_pop = pop;
    mac_dl_build();
    [pop showRelativeToRect:anchor.bounds ofView:anchor preferredEdge:anchor.isFlipped ? NSRectEdgeMaxY : NSRectEdgeMinY];  // below
    if (by_itself) {  // Escape or a press elsewhere in the window closes it
        mac_dl_monitor = [NSEvent addLocalMonitorForEventsMatchingMask:(NSEventMaskKeyDown | NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown)
                                                               handler:^NSEvent*(NSEvent* e) {
            if (guard->load() && e.window == window && (e.type != NSEventTypeKeyDown || e.keyCode == 53)) mac_dl_close();
            return e;
        }];
    } else {
        [pop.contentViewController.view.window makeKeyWindow];
    }
    mac_dl_tick_start();
}

void mac_dl_unmonitor() {
    if (mac_dl_monitor) [NSEvent removeMonitor:mac_dl_monitor];
    mac_dl_monitor = nil;
}

void mac_dl_close() {
    if (!mac_dl_pop) return;
    NSPopover* pop = mac_dl_pop;
    mac_dl_pop = nil;
    mac_dl_unmonitor();
    mac_dl_closed_at = mac_now();
    [pop close];
}

static NSTextField* mac_dl_label(NSString* text, CGFloat size, NSColor* color, NSLineBreakMode cut) {
    NSTextField* t = [NSTextField labelWithString:text];
    t.font = [NSFont systemFontOfSize:size];
    t.textColor = color;
    t.lineBreakMode = cut;
    t.translatesAutoresizingMaskIntoConstraints = NO;
    [t setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
    [t.widthAnchor constraintEqualToConstant:352].active = YES;
    return t;
}

HyMacButton* mac_dl_button(const std::string& label, MacDlKind kind, const std::string& id, const std::string& message, bool enabled) {
    HyMacButton* b = [[HyMacButton alloc] initWithFrame:NSZeroRect];
    b.title = hy_mac_say(label);
    b.bezelStyle = NSBezelStyleRounded;
    b.controlSize = NSControlSizeSmall;
    b.enabled = enabled;
    b.translatesAutoresizingMaskIntoConstraints = NO;
    auto guard = alive;
    const std::string row = id, text = message;  // a block keeps a reference as a reference: it needs its own copies
    b.press = ^{  // later: the press may build the list again, this button with it
        dispatch_async(dispatch_get_main_queue(), ^{ if (guard->load()) mac_dl_press(kind, row, text); });
    };
    b.target = b;
    b.action = @selector(fire:);
    return b;
}

void mac_dl_build() {
    if (!mac_dl_pop) return;
    const std::vector<downloads_panel::Row> rows = mac_dl_current();
    mac_dl_shape = mac_panels::list_shape(rows, mac_dl_asking);
    mac_dl_shown_rows.clear();
    const ThemePalette p = config.palette();
    NSStackView* list = [[NSStackView alloc] initWithFrame:NSZeroRect];
    list.orientation = NSUserInterfaceLayoutOrientationVertical;
    list.alignment = NSLayoutAttributeLeading;
    list.spacing = 4;
    list.edgeInsets = NSEdgeInsetsMake(12, 12, 12, 12);
    list.translatesAutoresizingMaskIntoConstraints = NO;
    [list addArrangedSubview:mac_dl_label(hy_mac_say("Downloads"), 12, [NSColor secondaryLabelColor], NSLineBreakByTruncatingTail)];
    for (const auto& r : rows) {
        const bool asking = mac_dl_asking == r.id && r.warn;
        MacDlRow row;
        row.name = mac_dl_label(hy_mac_ns(r.name), 13, [NSColor labelColor], NSLineBreakByTruncatingMiddle);
        row.name.toolTip = hy_mac_ns(r.name);
        [list addArrangedSubview:row.name];
        if (asking) {
            NSTextField* warning = mac_dl_label(hy_mac_say(kRunnableWarning), 11, [NSColor labelColor], NSLineBreakByWordWrapping);
            warning.maximumNumberOfLines = 0;
            warning.preferredMaxLayoutWidth = 352;
            [list addArrangedSubview:warning];
        } else if (!r.line.empty()) {
            row.line = mac_dl_label(hy_mac_ns(r.line), 11, [NSColor secondaryLabelColor], NSLineBreakByTruncatingTail);
            row.line.toolTip = hy_mac_ns(r.line);
            [list addArrangedSubview:row.line];
        }
        if (r.running || r.percent >= 0) {
            NSProgressIndicator* bar = [[NSProgressIndicator alloc] initWithFrame:NSZeroRect];
            bar.style = NSProgressIndicatorStyleBar;
            bar.controlSize = NSControlSizeSmall;
            bar.minValue = 0;
            bar.maxValue = 100;
            bar.indeterminate = r.percent < 0;
            if (r.percent < 0) [bar startAnimation:nil];
            else bar.doubleValue = r.percent;
            bar.translatesAutoresizingMaskIntoConstraints = NO;
            [bar.widthAnchor constraintEqualToConstant:352].active = YES;
            row.bar = bar;
            [list addArrangedSubview:bar];
        }
        NSStackView* buttons = [[NSStackView alloc] initWithFrame:NSZeroRect];
        buttons.orientation = NSUserInterfaceLayoutOrientationHorizontal;
        buttons.spacing = 8;
        if (asking) {
            [buttons addArrangedSubview:mac_dl_button("Open anyway", MacDlKind::Anyway, r.id, "download-open:" + r.id, true)];
            [buttons addArrangedSubview:mac_dl_button("Cancel", MacDlKind::Back, r.id, std::string(), true)];
        } else {
            for (const auto& b : r.buttons) {
                const bool ask = r.warn && b.message.rfind("download-open:", 0) == 0;
                [buttons addArrangedSubview:mac_dl_button(b.label, ask ? MacDlKind::Ask : MacDlKind::Act, r.id, b.message, !b.message.empty())];
            }
        }
        [list addArrangedSubview:buttons];
        [list setCustomSpacing:12 afterView:buttons];
        mac_dl_shown_rows.push_back(row);
    }
    if (rows.empty())
        [list addArrangedSubview:mac_dl_label(hy_mac_say("No downloads in this list."), 11, [NSColor secondaryLabelColor], NSLineBreakByTruncatingTail)];
    NSBox* rule = [[NSBox alloc] initWithFrame:NSZeroRect];
    rule.boxType = NSBoxSeparator;
    rule.translatesAutoresizingMaskIntoConstraints = NO;
    [rule.widthAnchor constraintEqualToConstant:352].active = YES;
    [list addArrangedSubview:rule];
    [list addArrangedSubview:mac_dl_button("All downloads", MacDlKind::All, std::string(), std::string(), true)];
    if (!rows.empty())
        [list addArrangedSubview:mac_dl_button("Clear finished", MacDlKind::Clear, std::string(), std::string(), downloads_panel::can_clear(rows))];

    NSView* holder = mac_dl_pop.contentViewController.view;
    for (NSView* old in [holder.subviews copy]) [old removeFromSuperview];
    holder.wantsLayer = YES;
    holder.layer.backgroundColor = hy_color(p.panel).CGColor;
    mac_dl_pop.appearance = [NSAppearance appearanceNamed:(p.is_light ? NSAppearanceNameAqua : NSAppearanceNameDarkAqua)];
    [holder addSubview:list];
    [NSLayoutConstraint activateConstraints:@[
        [list.leadingAnchor constraintEqualToAnchor:holder.leadingAnchor], [list.topAnchor constraintEqualToAnchor:holder.topAnchor],
        [list.widthAnchor constraintEqualToConstant:376],
    ]];
    [list layoutSubtreeIfNeeded];
    mac_dl_pop.contentSize = NSMakeSize(376, list.fittingSize.height);
}

// The rows as they are now: words and bars are written in place, another set of rows or buttons builds the list again.
void mac_dl_refresh() {
    if (!mac_dl_pop) return;
    const std::vector<downloads_panel::Row> rows = mac_dl_current();
    if (mac_panels::list_shape(rows, mac_dl_asking) != mac_dl_shape || rows.size() != mac_dl_shown_rows.size()) {
        mac_dl_build();
        return;
    }
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const MacDlRow& row = mac_dl_shown_rows[i];
        row.name.stringValue = hy_mac_ns(rows[i].name);
        if (row.line) row.line.stringValue = hy_mac_ns(rows[i].line);
        if (row.bar && rows[i].percent >= 0) row.bar.doubleValue = rows[i].percent;
    }
}

void mac_dl_press(MacDlKind kind, const std::string& id, const std::string& message) {
    if (kind == MacDlKind::All) {
        mac_dl_close();
        if (mac_run_action) mac_run_action("downloads");
        return;
    }
    if (kind == MacDlKind::Clear) {
        port::drop_finished_downloads(downloads);
        downloads_changed();
        return;
    }
    if (kind == MacDlKind::Ask || kind == MacDlKind::Back) {
        mac_dl_asking = kind == MacDlKind::Ask ? id : std::string();
        mac_dl_refresh();
        return;
    }
    if (kind == MacDlKind::Anyway) mac_dl_asking.clear();
    const std::string verb = message.substr(0, message.find(':') + 1);
    if (verb == "download-pause:" || verb == "download-resume:") mac_dl_pause_resume(verb == "download-pause:", id);
    else if (verb == "dl_cancel:") cancel_download(id);
    else if (mac_dl_page_action) mac_dl_page_action(message);  // open, show in folder, try again
    mac_dl_refresh();
}

// ==================== PAGE MESSAGES, KEYS ====================
// Pause and continue from the downloads page; the other messages are read elsewhere.
bool mac_panels_message(const std::string& msg, bool trusted, const std::string& source) {
    const bool pause = msg.rfind("download-pause:", 0) == 0;
    if (!pause && msg.rfind("download-resume:", 0) != 0) return false;
    if (trusted && source.rfind("perow://downloads", 0) == 0) mac_dl_pause_resume(pause, msg.substr(msg.find(':') + 1));
    return true;
}

// Escape in the side panel, and Cmd+Shift+V in the address field ("Paste and go", as Ctrl+Shift+V on Linux).
bool mac_panels_key(const std::string& key, bool cmd, bool opt, bool shift) {
    if (key == "escape" && !cmd && !opt && !shift && mac_sp_has_keys()) {
        mac_sp_escape();
        return true;
    }
    if (key == "v" && cmd && shift && !opt && url_field.currentEditor && window.firstResponder == url_field.currentEditor) {
        mac_paste_and_go();
        return true;
    }
    return false;
}

// ==================== PASTE AND GO, COMMAND BAR ====================
void mac_paste_and_go() {
    NSString* text = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
    const std::string clean = mac_panels::pasted_address(std::string(text.UTF8String ?: ""));
    if (clean.empty()) { show_toast(ui_i18n::say("Nothing to paste and go: the clipboard has no text.")); return; }
    if (mac_close_suggestions) mac_close_suggestions();
    url_field.stringValue = hy_mac_ns(clean);
    navigate_typed(clean);
    if (WKWebView* wv = active_view()) [window makeFirstResponder:wv];
}

// The menu's "Command bar" (Vim mode): shows the bar and puts the keyboard into it.
void mac_command_bar() {
    if (!config.vim_mode_enabled || !cmd_field) return;
    cmd_field.hidden = NO;
    if (cmd_h) cmd_h.constant = 26;
    [window makeFirstResponder:cmd_field];
}
