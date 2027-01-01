// "Pictures on this page" on Windows (by roman a. s. arco). The panel and the checks on what it sends are in
// page_pictures.hpp; it runs in a world of its own, where the page's scripts cannot post for it. WebView2 has no "download
// this address" call, so a ticked picture is fetched by the page engine itself (DevTools protocol: the tab's own profile and
// cookies, so an isolated tab stays isolated) and written to the downloads folder. Members of BrowserApp::Impl.
#pragma once

static constexpr size_t kMaxPictureBytes = 256 * 1024 * 1024;

struct PictureBatch {
    int tab = 0;
    std::shared_ptr<bool> alive;  // the tab's
    ComPtr<ICoreWebView2> view;
    std::vector<Picked> items;
    size_t next = 0;
    std::string frame;  // of the page, for the fetches
    fs::path folder;    // the folder chosen for the first file, when the browser asks where to save
};
struct PictureFetch {  // one picture on its way
    std::shared_ptr<PictureBatch> batch;
    Picked item;
    std::string bytes, mime, handle;
};
std::set<int> pp_waiting;  // tabs whose panel is being listened to

bool pp_live(const std::shared_ptr<PictureBatch>& b) { return *alive && *b->alive; }

void pp_open() {
    if (!pt_scriptable(cur) || cur->internal_doc || !is_web_uri(cur->url)) {
        set_toast("Pictures on this page works on web pages only.");
        return;
    }
    WinTab* t = cur;
    if (t->controller) t->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);  // the keys go to the panel
    // The panel posts through window.webkit: here that is a queue of its own world, read by pp_wait().
    const std::string js =
        "if(!window.__pwq){window.__pwq=[];window.webkit={messageHandlers:{perowPictures:{postMessage:function(m){"
        "var w=window.__pww;if(w){window.__pww=null;w(m);}else window.__pwq.push(m);}}}};}\n" +
        page_pictures::panel_script(config.palette(), config.ui_language);
    const int tab = t->id;
    std::shared_ptr<bool> ta = t->alive, ia = alive;
    pt_worlds.run(t->webview.Get(), page_pictures::kWorld, js, [this, tab, ta, ia](bool, std::string) {
        if (*ia && *ta) pp_wait(tab);
    });
}

// Waits for the next thing the panel sends.
void pp_wait(int tab) {
    WinTab* t = find_tab_id(tab);
    if (!t || !t->webview || pp_waiting.count(tab)) return;
    pp_waiting.insert(tab);
    std::shared_ptr<bool> ta = t->alive, ia = alive;
    pt_worlds.run(t->webview.Get(), page_pictures::kWorld,
                  "new Promise(function(r){var q=window.__pwq;if(!q)return r('');if(q.length)r(q.shift());else window.__pww=r;})",
                  [this, tab, ta, ia](bool has, std::string message) {
                      if (!*ia || !*ta) return;
                      pp_waiting.erase(tab);
                      if (!has || message.empty()) return;
                      pp_message(tab, message);
                      pp_wait(tab);
                  }, true);
}

void pp_message(int tab, const std::string& message) {
    WinTab* t = find_tab_id(tab);
    if (!t || !pt_scriptable(t)) return;
    page_pictures::Request r = page_pictures::parse_request(message);
    if (r.action == "copy") {
        if (!r.items.empty()) copy_text_win32(hwnd, page_pictures::copy_lines(r.items));
        set_toast(page_pictures::copied_text(r.items.size()));
    } else if (r.action == "save") {
        set_toast(page_pictures::saving_text(r.items.size(), r.left_out));
        auto batch = std::make_shared<PictureBatch>();
        batch->tab = tab;
        batch->alive = t->alive;
        batch->view = t->webview;
        batch->items = std::move(r.items);
        WorldScripts::cdp(batch->view.Get(), L"Page.getFrameTree", "{}", [this, batch](bool ok, const passkeys::Json& tree) {
            if (!pp_live(batch)) return;
            const passkeys::Json* root = ok ? tree.find("frameTree") : nullptr;
            const passkeys::Json* frame = root ? root->find("frame") : nullptr;
            if (frame) batch->frame = frame->get_string("id");
            pp_next(batch);
        });
    }
}

// The pictures are saved one after the other.
void pp_next(const std::shared_ptr<PictureBatch>& batch) {
    post_ui([this, batch, ia = alive]() {  // out of the engine's callback: saving may ask with a dialog
        if (!*ia || !pp_live(batch) || batch->next >= batch->items.size()) return;
        auto fetch = std::make_shared<PictureFetch>();
        fetch->batch = batch;
        fetch->item = batch->items[batch->next++];
        if (page_pictures::is_data_picture(fetch->item.url)) pp_data(fetch);
        else pp_load(fetch);
    });
}

// A picture the page made itself is in its address already.
void pp_data(const std::shared_ptr<PictureFetch>& f) {
    const std::string& url = f->item.url;
    const size_t comma = url.find(',');
    const std::string head = page_pictures::lower_ascii(url.substr(5, comma - 5));
    f->mime = head.substr(0, head.find(';'));
    const std::string payload = url.substr(comma + 1);
    if (head.find(";base64") != std::string::npos) f->bytes = platform::base64_decode(payload);
    else {
        auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        for (size_t i = 0; i < payload.size(); ++i) {
            if (payload[i] == '%' && i + 2 < payload.size() && hex(payload[i + 1]) >= 0 && hex(payload[i + 2]) >= 0) {
                f->bytes.push_back(static_cast<char>(hex(payload[i + 1]) * 16 + hex(payload[i + 2])));
                i += 2;
            } else f->bytes.push_back(payload[i]);
        }
    }
    pp_write(f, !f->bytes.empty());
}

void pp_load(const std::shared_ptr<PictureFetch>& f) {
    const std::string params = "{\"frameId\":" + passkeys::json_quote(f->batch->frame) + ",\"url\":" + passkeys::json_quote(f->item.url) +
                               ",\"options\":{\"disableCache\":false,\"includeCredentials\":true}}";
    WorldScripts::cdp(f->batch->view.Get(), L"Network.loadNetworkResource", params, [this, f](bool ok, const passkeys::Json& reply) {
        if (!pp_live(f->batch)) return;
        const passkeys::Json* res = ok ? reply.find("resource") : nullptr;
        if (res) f->handle = res->get_string("stream");
        if (!res || !res->get_bool("success") || f->handle.empty()) { pp_write(f, false); return; }
        if (const passkeys::Json* headers = res->find("headers"))
            for (const auto& h : headers->members)
                if (page_pictures::lower_ascii(h.first) == "content-type" && h.second.is_string()) f->mime = h.second.string;
        pp_read(f);
    });
}

void pp_read(const std::shared_ptr<PictureFetch>& f) {
    const std::string params = "{\"handle\":" + passkeys::json_quote(f->handle) + ",\"size\":1048576}";
    WorldScripts::cdp(f->batch->view.Get(), L"IO.read", params, [this, f](bool ok, const passkeys::Json& reply) {
        if (!pp_live(f->batch)) return;
        const std::string data = ok ? reply.get_string("data") : std::string();
        const bool end = ok && reply.get_bool("eof");
        f->bytes += ok && reply.get_bool("base64Encoded") ? platform::base64_decode(data) : data;
        if (ok && !end && !data.empty() && f->bytes.size() <= kMaxPictureBytes) { pp_read(f); return; }
        WorldScripts::cdp(f->batch->view.Get(), L"IO.close", "{\"handle\":" + passkeys::json_quote(f->handle) + "}",
                          [](bool, const passkeys::Json&) {});
        pp_write(f, end && f->bytes.size() <= kMaxPictureBytes);
    });
}

// Writes the file and lists it under Downloads, then goes on with the next one.
void pp_write(const std::shared_ptr<PictureFetch>& f, bool fetched) {
    post_ui([this, f, fetched, ia = alive]() {
        if (!*ia || !pp_live(f->batch)) return;
        PictureBatch& b = *f->batch;
        const std::string name = page_pictures::final_name(f->item.name, f->mime);
        const fs::path folder = b.folder.empty() ? fs::path(config.download_folder(platform::downloads_dir())) : b.folder;
        fs::path dest = sugg_safe_download_path(folder, name);
        if (fetched && config.ask_download_location && b.folder.empty()) {
            if (!p2_ask_download_path(dest)) { set_toast("Nothing was saved."); return; }
        }
        if (fetched && config.ask_download_location) b.folder = dest.parent_path();
        bool written = false;
        if (fetched) {
            std::ofstream out(dest, std::ios::binary | std::ios::trunc);
            out.write(f->bytes.data(), static_cast<std::streamsize>(f->bytes.size()));
            out.close();
            written = !out.fail();
            // Marked as coming from the internet, as the engine marks its own downloads.
            if (written) std::ofstream(fs::path(dest.native() + L":Zone.Identifier"), std::ios::binary) << "[ZoneTransfer]\r\nZoneId=3\r\n";
        }
        DownloadItemInfo item;
        item.id = next_download_id++;
        item.url = page_pictures::list_address(f->item.url);
        item.filename = UserConfig::path_to_utf8(dest.filename());
        item.dest_path = UserConfig::path_to_utf8(dest);
        item.status = written ? "completed" : "failed: the picture could not be saved";
        item.progress = written ? 1.0 : 0.0;
        item.bytes = f->bytes.size();
        downloads.push_back(item);
        downloads_changed();
        pp_next(f->batch);
    });
}
