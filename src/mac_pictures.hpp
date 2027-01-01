#pragma once
// "Pictures on this page" on macOS (by roman a. s. arco). The panel and the checks on what it sends are in
// page_pictures.hpp; it runs in a world of its own, where the page's scripts cannot post for it. A ticked picture is
// fetched by WebKit itself (the tab's own data store, so an isolated tab stays isolated) and listed under Downloads, one
// after the other. Included by mac_page_tools.hpp.

struct PictureBatch {
    std::vector<Picked> items;
    size_t next = 0;
    __weak WKWebView* view = nil;
    bool private_tab = false;
    std::filesystem::path folder;  // the folder chosen for the first file, when the browser asks where to save
};
struct PictureFetch {
    uint64_t id = 0;
    std::string mime;
    bool settled = false;
};

static void pp_next(HoreyeusBaseMacController* c, std::shared_ptr<PictureBatch> batch);

// Where the next file goes; an empty path: the user saved nothing.
static void pp_destination(HoreyeusBaseMacController* c, const std::shared_ptr<PictureBatch>& batch, const std::string& name,
                           std::function<void(std::filesystem::path)> done) {
    Impl* impl = c.impl;
    const std::filesystem::path folder = batch->folder.empty()
        ? std::filesystem::path(impl->config.download_folder(platform::downloads_dir()))
        : batch->folder;
    const std::filesystem::path dest = sugg_safe_download_path(folder, name);
    if (!impl->config.ask_download_location || !batch->folder.empty()) { done(dest); return; }
    NSSavePanel* panel = [NSSavePanel savePanel];
    panel.canCreateDirectories = YES;
    panel.directoryURL = [NSURL fileURLWithPath:p3::nss(dest.parent_path().string())];
    panel.nameFieldStringValue = p3::nss(dest.filename().string());
    __weak NSSavePanel* weak_panel = panel;  // the panel keeps this block
    auto alive = impl->alive;
    std::shared_ptr<PictureBatch> b = batch;
    void (^answer)(NSModalResponse) = ^(NSModalResponse r) {
        NSSavePanel* chosen = weak_panel;
        std::filesystem::path picked;
        if (alive->load() && r == NSModalResponseOK && chosen.URL.path.length) picked = p3::stdstr(chosen.URL.path);
        if (!picked.empty()) b->folder = picked.parent_path();
        done(picked);
    };
    if (impl->window) [panel beginSheetModalForWindow:impl->window completionHandler:answer];
    else answer([panel runModal]);
}

static uint64_t pp_list(Impl* impl, const PictureBatch& batch, const Picked& item) {
    DownloadItemInfo row;
    row.id = impl->next_download_id++;
    row.url = page_pictures::list_address(item.url);
    row.filename = item.name;
    impl->downloads.push_back(row);
    if (batch.private_tab) p2::g_download_private.insert(row.id);
    impl->downloads_changed();
    return row.id;
}

static void pp_settle(Impl* impl, uint64_t id, const std::string& status) {
    impl->refresh_download_progress();
    if (DownloadItemInfo* row = impl->find_download(id)) {
        if (row->status != "canceled") row->status = status;
        if (status == "completed") row->progress = 1.0;
    }
    auto& all = impl->active_downloads;
    all.erase(std::remove_if(all.begin(), all.end(), [id](const auto& a) { return a.first == id; }), all.end());
    p2::download_live_forget(id);
    impl->downloads_changed();
}

// A picture the page made itself is in its address already.
static void pp_data(HoreyeusBaseMacController* c, const std::shared_ptr<PictureBatch>& batch, const Picked& item) {
    std::string mime, bytes;
    if (!pt_logic::data_picture(item.url, mime, bytes)) {
        pp_settle(c.impl, pp_list(c.impl, *batch, item), "failed: the picture could not be saved");
        later(c, 0, [batch](HoreyeusBaseMacController* x) { pp_next(x, batch); });
        return;
    }
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = c.impl->alive;
    pp_destination(c, batch, page_pictures::final_name(item.name, mime), [weak_c, alive, batch, item, bytes](std::filesystem::path dest) {
        HoreyeusBaseMacController* me = weak_c;
        if (!me || !alive->load() || !me.impl) return;
        Impl* impl = me.impl;
        if (dest.empty()) {  // this one was cancelled: the next one still comes
            toast(impl, "Nothing was saved.");
            later(me, 0, [batch](HoreyeusBaseMacController* x) { pp_next(x, batch); });
            return;
        }
        std::ofstream out(dest, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();
        const bool written = !out.fail();
        const uint64_t id = pp_list(impl, *batch, item);
        if (DownloadItemInfo* row = impl->find_download(id)) {
            row->filename = dest.filename().string();
            row->dest_path = dest.string();
            row->bytes = bytes.size();
        }
        pp_settle(impl, id, written ? "completed" : "failed: the picture could not be saved");
        later(me, 0, [batch](HoreyeusBaseMacController* x) { pp_next(x, batch); });
    });
}

// `batch` by value: the blocks below outlive this call, and a block does not copy what a reference stands for.
static void pp_load(HoreyeusBaseMacController* c, std::shared_ptr<PictureBatch> batch, const Picked& item) {
    WKWebView* wv = batch->view;
    NSURL* url = [NSURL URLWithString:p3::nss(item.url)];
    if (!url) { later(c, 0, [batch](HoreyeusBaseMacController* x) { pp_next(x, batch); }); return; }
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = c.impl->alive;
    const Picked picked = item;
    if (@available(macOS 11.3, *)) {
        [wv startDownloadUsingRequest:[NSURLRequest requestWithURL:url]
                    completionHandler:^(WKDownload* download) {
                        HoreyeusBaseMacController* me = weak_c;
                        if (!me || !alive->load() || !me.impl) { [download cancel:nil]; return; }
                        Impl* impl = me.impl;
                        auto fetch = std::make_shared<PictureFetch>();
                        fetch->id = pp_list(impl, *batch, picked);
                        impl->active_downloads.emplace_back(fetch->id, download);
                        HoreyeusPtDownload* holder = [[HoreyeusPtDownload alloc] init];
                        __weak HoreyeusPtDownload* weak_holder = holder;
                        // Ends the row once and goes on with the next picture, also when this one was cancelled.
                        auto finish = [weak_c, alive, fetch, batch, weak_holder](const std::string& status) {
                            HoreyeusBaseMacController* x = weak_c;
                            if (!x || !alive->load() || !x.impl || fetch->settled) return;
                            fetch->settled = true;
                            pp_settle(x.impl, fetch->id, status);
                            if (HoreyeusPtDownload* h = weak_holder)  // let go later: this runs inside its own block
                                later(x, 0, [h](HoreyeusBaseMacController* y) { [state_of(y.impl).saving removeObject:h]; });
                            later(x, 0, [batch](HoreyeusBaseMacController* y) { pp_next(y, batch); });
                        };
                        holder.transfer = download;
                        holder.decide = ^(NSURLResponse* response, void (^answer)(NSURL*)) {
                            if (fetch->settled) { answer(nil); return; }  // cancelled before the name was asked for
                            HoreyeusBaseMacController* x = weak_c;
                            const NSInteger code = [response isKindOfClass:[NSHTTPURLResponse class]]
                                ? ((NSHTTPURLResponse*)response).statusCode : 200;
                            if (!x || !alive->load() || !x.impl || code >= 400) {
                                finish("failed: the picture could not be saved");
                                answer(nil);
                                return;
                            }
                            // A name from an address never gets to choose another kind of file.
                            const std::string name = page_pictures::final_name(picked.name, p3::stdstr(response.MIMEType));
                            pp_destination(x, batch, name, [weak_c, alive, fetch, finish, answer](std::filesystem::path dest) {
                                HoreyeusBaseMacController* y = weak_c;
                                DownloadItemInfo* row = y && alive->load() && y.impl ? y.impl->find_download(fetch->id) : nullptr;
                                if (dest.empty() || !row || fetch->settled) {
                                    if (row && dest.empty()) toast(y.impl, "Nothing was saved.");
                                    finish("canceled");
                                    answer(nil);
                                    return;
                                }
                                row->filename = dest.filename().string();
                                row->dest_path = dest.string();
                                y.impl->downloads_changed();
                                answer([NSURL fileURLWithPath:p3::nss(dest.string())]);
                            });
                        };
                        holder.done = ^(BOOL ok) { finish(ok ? "completed" : "failed: the picture could not be saved"); };
                        [state_of(impl).saving addObject:holder];
                        download.delegate = holder;
                    }];
    }
}

static void pp_next(HoreyeusBaseMacController* c, std::shared_ptr<PictureBatch> batch) {
    Impl* impl = c.impl;
    WKWebView* wv = batch->view;
    if (!is_tab(impl, wv) || batch->next >= batch->items.size()) return;
    const Picked item = batch->items[batch->next++];
    if (page_pictures::is_data_picture(item.url)) pp_data(c, batch, item);
    else pp_load(c, batch, item);
}

// What the panel sends.
static void pp_message(HoreyeusBaseMacController* c, WKScriptMessage* message) {
    Impl* impl = c.impl;
    WKWebView* wv = message.webView;
    if (!message.frameInfo.mainFrame || !scriptable(impl, wv) || ![message.body isKindOfClass:[NSString class]]) return;
    page_pictures::Request r = page_pictures::parse_request(p3::stdstr((NSString*)message.body));
    if (r.action == "copy") {
        if (!r.items.empty()) impl->copy_to_clipboard(page_pictures::copy_lines(r.items));
        toast(impl, page_pictures::copied_text(r.items.size()));
    } else if (r.action == "save") {
        const size_t i = impl->index_of(wv);
        if (impl->tab_tor[i] || impl->config.tor_whole_browser) {  // no address is fetched outside Tor
            toast(impl, "Tor blocked");
            return;
        }
        toast(impl, page_pictures::saving_text(r.items.size(), r.left_out));
        auto batch = std::make_shared<PictureBatch>();
        batch->items = std::move(r.items);
        batch->view = wv;
        batch->private_tab = impl->p2_tab_private(i);
        pp_next(c, batch);
    }
}

static void pp_open(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    WKWebView* wv = impl->active_view();
    if (web_address(impl, wv).empty()) { toast(impl, "Pictures on this page works on web pages only."); return; }
    State& st = state_of(impl);
    if (!st.pictures) {
        st.pictures = [[HoreyeusPtScriptHandler alloc] init];
        __weak HoreyeusBaseMacController* weak_c = c;
        auto alive = impl->alive;
        st.pictures.onMessage = ^(WKScriptMessage* message) {
            HoreyeusBaseMacController* me = weak_c;
            if (me && alive->load() && me.impl) pp_message(me, message);
        };
    }
    // The handler lives in the panel's own world only: the page's scripts cannot reach it.
    WKContentWorld* world = [WKContentWorld worldWithName:p3::nss(page_pictures::kWorld)];
    WKUserContentController* ucc = wv.configuration.userContentController;
    [ucc removeScriptMessageHandlerForName:p3::nss(page_pictures::kWorld) contentWorld:world];
    [ucc addScriptMessageHandler:st.pictures contentWorld:world name:p3::nss(page_pictures::kWorld)];
    [impl->window makeFirstResponder:wv];  // the keys go to the panel
    run(wv, page_pictures::kWorld, page_pictures::panel_script(impl->config.palette(), impl->config.ui_language));
}
