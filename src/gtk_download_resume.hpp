#pragma once
// Pause and Continue of downloads. Included by browser_ui.cpp only.
//
// While a download runs, WebKit writes "<destination>.wkdownload" and removes it when the transfer is cancelled or
// breaks. A second name (hard link) "<destination>.perow-part", made when the first data arrives, keeps what was
// loaded. Continue asks for the missing part with a hidden view in the context the download came from, turns only a
// matching 206 answer into a download, puts that rest behind the part and renames the part to the final name.
// Rules of the states: download_resume_state.hpp. Checks of the server's headers: download_resume.hpp.

#include "app_alive.hpp"
#include "builtin_extra_pages.hpp"  // DownloadLive
#include "download_resume_api.hpp"
#include "download_resume_state.hpp"
#include "gtk_webkit_abi.hpp"
#include "platform.hpp"
#include "save_later.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace horeyeus {

// What the window lends the engine.
struct DownloadResumeHost {
    std::string data_root;
    std::vector<DownloadItemInfo>* rows = nullptr;
    uint64_t* next_id = nullptr;
    std::set<uint64_t>* private_ids = nullptr;
    DownloadLiveMap* live = nullptr;
    std::function<void(uint64_t)> refresh;                 // the row changed: redraw it, save the list
    std::function<void(const std::string&)> toast;
    std::function<uint64_t(WebKitWebContext*)> tab_of;     // id of the open tab that owns this context; 0: none
    std::function<WebKitWebContext*()> shared;             // the context of normal tabs
    std::function<bool()> tor_whole;
    std::function<std::string()> folder, agent;            // download folder, user agent
};

class DownloadResume {
public:
    // At the start of a window, after the remembered list was loaded: paused downloads come back.
    void start(DownloadResumeHost host) {
        host_ = std::move(host);
        load();
    }

    // on_download_started: the row id when this download is the missing part of one that was continued, else 0.
    uint64_t claim(WebKitDownload* dl) {
        WebKitWebView* view = webkit_download_get_web_view(dl);
        if (!view) return 0;
        for (auto& [id, it] : items_) {
            if (it.view != view || !it.answered || it.claimed) continue;
            it.claimed = true;
            it.dl = dl;
            if (it.cancel_wanted) webkit_download_cancel(dl);  // Cancel was pressed before it began
            return id;
        }
        return 0;
    }

    // on_download_started: every download is watched for the first data.
    void watch(WebKitDownload* dl, uint64_t id, WebKitWebContext* from, bool is_private) {
        if (!items_.count(id)) {
            Item it;
            if (WebKitURIRequest* req = webkit_download_get_request(dl)) {
                if (const gchar* u = webkit_uri_request_get_uri(req)) it.url = u;
                if (SoupMessageHeaders* h = webkit_uri_request_get_http_headers(req)) {
                    it.referer = header(h, "Referer");  // sent again exactly as the engine sent it, never a fuller one
                    it.agent = header(h, "User-Agent");
                }
            }
            it.private_ = is_private;
            if (is_private) {
                it.own_ctx = from;
                it.tab_id = host_.tab_of ? host_.tab_of(from) : 0;
            }
            it.tor_whole = host_.tor_whole && host_.tor_whole();
            items_[id] = std::move(it);
        }
        Item& it = items_[id];
        it.dl = dl;
        it.checked = it.linked = false;
        g_signal_connect_data(
            dl, "received-data",
            reinterpret_cast<GCallback>(+[](WebKitDownload* d, guint64, gpointer p) {
                if (app_alive_flag()->load()) instance().received(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p)), d);
            }),
            as_data(id), nullptr, 0);
    }

    // decide-destination: where the missing part goes; "" for every other download.
    std::string rest_destination(uint64_t id, WebKitDownload* dl) {
        Item* it = of(id, dl);
        if (!it || !it->continued) return "";
        const std::string rest = dl_pause::rest_name(it->part);
        remove_one(rest);
        return rest;
    }

    // notify::estimated-progress, after the live numbers were taken: a continued download counts from the part on.
    void progress(uint64_t id, WebKitDownload* dl, DownloadLive& live, double& p, guint64& bytes) {
        Item* it = of(id, dl);
        if (!it) return;
        if (it->continued) {
            bytes += it->have;
            live.total = it->total;
            if (it->total) p = static_cast<double>(bytes) / static_cast<double>(it->total);
        } else if (it->state.part) {
            live.total = it->total;
        }
        live.pausable = dl_pause::pausable(it->state) && it->linked;
        live.resumable = false;
    }

    // "failed": 0 = as before, 1 = paused (the row keeps that word, no toast), 2 = stopped (the row keeps that word).
    int stopped(uint64_t id, WebKitDownload* dl, int error_code) {
        constexpr int kNetwork = 499, kDestination = 401;  // WebKitDownloadError
        Item* it = of(id, dl);
        if (!it) return 0;
        DownloadItemInfo* row = row_of(id);
        it->dl = nullptr;
        drop_view(*it);
        const bool pausing = it->state.phase == dl_pause::Phase::Pausing;
        const bool gone = !row || row->status == "canceled" || it->state.phase == dl_pause::Phase::Cancelled;
        // A full disk or a missing folder during the first transfer is told as before.
        const bool disk = !pausing && error_code == kDestination && !it->continued;
        if (gone || disk || (!it->state.part && !(it->ranges && error_code == kNetwork))) {
            forget(id);
            save();
            return 0;
        }
        it->state = dl_pause::step(it->state, dl_pause::Event::Broke);
        if (!it->state.part) {
            remove_files(*it);
            it->have = 0;
        }
        if (it->continued && it->linked && it->state.part) {
            append_kept(id, *it);
        } else {
            if (!it->continued && it->state.part) it->have = size_of(it->part);
            it->state = dl_pause::step(it->state, dl_pause::Event::Kept);
        }
        it->linked = false;
        changed(id);
        return pausing ? 1 : 2;
    }

    // "finished", before anything else. True: the parts are being put together, "finished" is sent again afterwards.
    bool finishing(uint64_t id, WebKitDownload* dl) {
        Item* it = of(id, dl);
        if (!it) return false;
        DownloadItemInfo* row = row_of(id);
        it->dl = nullptr;
        drop_view(*it);
        if (!row || row->status == "canceled") {
            forget(id);
            save();
            return false;
        }
        const dl_pause::Phase phase = it->state.phase;
        if (phase != dl_pause::Phase::Running && phase != dl_pause::Phase::Pausing) return false;
        row->status = "downloading";  // also when it finished before a Pause arrived
        if (!it->continued) {
            forget(id);  // removes the second name; the file itself stays
            save();
            return false;
        }
        it->state = dl_pause::step(it->state, dl_pause::Event::Received);  // the row reads "finishing"
        row->bytes = it->total;
        row->progress = 1.0;
        join(id, *it, dl);
        changed(id);
        return true;
    }

    // "finished": the size a row shows (WebKit counts only what this transfer received).
    uint64_t bytes_of(uint64_t id, uint64_t received_now) {
        const auto found = items_.find(id);
        if (found == items_.end()) return received_now;
        const Item& it = found->second;
        if (it.state.phase == dl_pause::Phase::Done) {
            const uint64_t total = it.total;
            items_.erase(found);
            return total;
        }
        return it.dl ? received_now : it.have;
    }

    // download_live_forget: a row that is not running keeps its size and whether it can be continued.
    void keep_live(uint64_t id) {
        const auto found = items_.find(id);
        if (found == items_.end() || !host_.live) return;
        const Item& it = found->second;
        using dl_pause::Phase;
        const Phase p = it.state.phase;
        if (p == Phase::Running || p == Phase::Done || p == Phase::Dead || p == Phase::Cancelled) return;
        DownloadLive& live = (*host_.live)[id];
        live = DownloadLive{};
        live.total = it.total;
        // While the part is being closed the row already offers Continue; it works once the part is whole.
        live.resumable = it.state.part && (p == Phase::Paused || p == Phase::Stopped || p == Phase::Pausing || p == Phase::Breaking);
    }

    // dl_cancel: true when the row was dealt with here (it is not a running transfer).
    bool discard(const std::string& id_text) {
        uint64_t id = 0;
        if (!download_log::parse_number(id_text, id)) return false;
        DownloadItemInfo* row = row_of(id);
        if (!row) return false;
        const auto found = items_.find(id);
        if (found == items_.end()) {
            // "Remove" on a row of an earlier run, or one that came back without its part.
            if (!dl_pause::ended_status(row->status)) return false;
            erase_row(id);
            refresh(id);
            return true;
        }
        Item& it = found->second;
        using dl_pause::Phase;
        if (it.state.phase == Phase::Joining) return true;  // Cancel is off while the parts are put together
        if (it.dl && it.state.phase == Phase::Running) return false;  // the normal cancel; "failed" cleans up
        if (it.state.phase == Phase::Running && it.answered && !it.claimed) {  // accepted, the transfer has not begun
            it.cancel_wanted = true;
            it.state = dl_pause::step(it.state, dl_pause::Event::Cancel);
            remove_files(it);
            row->status = "canceled";
            save();
            refresh(id);
            return true;
        }
        const bool remove = dl_pause::cancel_removes_row(it.state);
        forget(id);
        if (host_.live) host_.live->erase(id);
        if (remove) erase_row(id);
        else row->status = "canceled";
        save();
        refresh(id);
        return true;
    }

    // download-pause:, download-resume: and "Start again". False: not ours.
    bool handle_message(const std::string& msg) {
        uint64_t id = 0;
        auto is = [&](const char* name) {
            const std::string head(name);
            return msg.rfind(head, 0) == 0 && download_log::parse_number(msg.substr(head.size()), id);
        };
        if (is("download-pause:")) {
            pause(id);
            return true;
        }
        if (is("download-resume:")) {
            resume(id);
            return true;
        }
        if (is("download-retry:")) {
            const DownloadItemInfo* row = row_of(id);
            if (!items_.count(id) || !row || row->status == "downloading") return false;
            start_again(id);
            return true;
        }
        return false;
    }

    // After "Clear list" (which keeps paused and stopped rows): the part files of removed rows go.
    void forget_removed() {
        std::vector<uint64_t> gone;
        for (const auto& [id, it] : items_)
            if (!row_of(id)) gone.push_back(id);
        for (uint64_t id : gone) forget(id);
        if (!gone.empty()) save();
    }

    // The list as "remember downloads" stores it. Kept here: a write that has to wait reads it later.
    const std::vector<DownloadItemInfo>& log_rows(const std::vector<DownloadItemInfo>& list) {
        dl_pause::as_logged(list, logged_);
        return logged_;
    }

    // The tab of an isolated or Tor download goes away: nothing of it stays, and it cannot be continued.
    void context_gone(WebKitWebContext* ctx) {
        if (!ctx || shut_) return;
        using dl_pause::Phase;
        std::vector<uint64_t> ids;
        for (const auto& [id, it] : items_)
            if (it.own_ctx == ctx) ids.push_back(id);
        for (uint64_t id : ids) {
            Item& it = items_[id];
            it.own_ctx = nullptr;
            it.tab_id = 0;
            const bool transferring = it.state.phase == Phase::Running && it.dl;
            const bool joining = it.state.phase == Phase::Joining;
            if (it.state.phase == Phase::Running && !it.dl) it.state.phase = Phase::Asking;  // accepted, not begun
            drop_view(it);
            it.state = dl_pause::step(it.state, dl_pause::Event::ContextGone);
            if (joining) continue;  // the parts are being put together: they stay
            if (transferring) {
                // It goes on without Pause. A continued one still needs its part for the end.
                if (!it.continued) remove_files(it);
                it.linked = false;
                if (host_.live) (*host_.live)[id].pausable = false;
                continue;
            }
            ++it.gen;
            remove_files(it);
            if (it.state.phase != Phase::Dead) it.have = 0;
        }
        // Redrawn on the next turn of the loop: a tab being closed still holds the pointer to its destroyed view here.
        if (!ids.empty())
            on_main([ids]() {
                for (uint64_t id : ids) instance().changed(id);
            });
    }

    // The window closes: paused and stopped downloads of normal tabs stay for the next start, all other parts go.
    void shutdown() {
        if (shut_) return;
        save(true);
        for (auto& [id, it] : items_) {
            if (!kept_for_restart(it, true)) remove_files(it);
            drop_view(it);
        }
        shut_ = true;
    }

    static DownloadResume& instance() {
        static DownloadResume one;
        return one;
    }

private:
    struct Item {
        dl_pause::State state;
        WebKitDownload* dl = nullptr;            // the transfer under way
        WebKitWebContext* own_ctx = nullptr;     // isolated and Tor tabs only; not referenced
        uint64_t tab_id = 0;
        bool private_ = false, tor_whole = false;
        std::string url, validator, target, part, referer, agent;
        uint64_t have = 0, total = 0;
        bool continued = false;                  // this transfer loads the rest, not the whole file
        bool ranges = false;                     // the server offered parts: a broken transfer reads "Stopped"
        bool checked = false, linked = false;    // first data seen; the running transfer has its second name
        GtkWidget* window = nullptr;             // the hidden view that asked for the rest
        WebKitWebView* view = nullptr;
        bool answered = false, claimed = false, cancel_wanted = false;
        guint timer = 0;
        int64_t when = 0;
        uint64_t gen = 0;                        // a worker's result for an older attempt is dropped
    };

    DownloadResumeHost host_;
    std::map<uint64_t, Item> items_;
    std::vector<DownloadItemInfo> logged_;
    bool shut_ = false;

    static gpointer as_data(uint64_t id) { return reinterpret_cast<gpointer>(static_cast<uintptr_t>(id)); }
    static uint64_t id_of(gpointer p) { return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p)); }

    Item* of(uint64_t id, WebKitDownload* dl) {
        const auto found = items_.find(id);
        return found != items_.end() && dl && found->second.dl == dl ? &found->second : nullptr;
    }
    DownloadItemInfo* row_of(uint64_t id) {
        if (host_.rows)
            for (auto& d : *host_.rows)
                if (d.id == id) return &d;
        return nullptr;
    }
    void erase_row(uint64_t id) {
        if (host_.rows)
            host_.rows->erase(std::remove_if(host_.rows->begin(), host_.rows->end(), [&](const DownloadItemInfo& d) { return d.id == id; }),
                              host_.rows->end());
        if (host_.private_ids) host_.private_ids->erase(id);
    }
    void refresh(uint64_t id) {
        if (host_.refresh) host_.refresh(id);
    }
    void toast(const char* text) {
        if (host_.toast) host_.toast(text);
    }

    // ==================== FILES ====================
    static void remove_one(const std::string& path) {
        std::error_code ec;
        if (!path.empty()) std::filesystem::remove(path, ec);
    }
    static void remove_parts(const std::string& part) {
        if (!dl_pause::is_part_name(part)) return;
        remove_one(part);
        remove_one(dl_pause::rest_name(part));
        remove_one(dl_pause::keep_name(part));
    }
    static void remove_files(const Item& it) { remove_parts(it.part); }
    static uint64_t size_of(const std::string& path) {
        std::error_code ec;
        const auto n = std::filesystem::file_size(path, ec);
        return ec ? 0 : static_cast<uint64_t>(n);
    }
    void forget(uint64_t id) {
        const auto found = items_.find(id);
        if (found == items_.end()) return;
        drop_view(found->second);
        remove_files(found->second);
        items_.erase(found);
    }

    // The row and its live numbers follow the state; kept for a restart; the page is told.
    void changed(uint64_t id) {
        const auto found = items_.find(id);
        DownloadItemInfo* row = row_of(id);
        if (found != items_.end() && row) {
            Item& it = found->second;
            const std::string word = dl_pause::status_of(it.state.phase);
            if (!word.empty()) row->status = word;
            it.when = static_cast<int64_t>(std::time(nullptr));
            if (dl_pause::held_status(row->status)) {
                row->bytes = it.have;
                row->progress = it.total ? static_cast<double>(it.have) / static_cast<double>(it.total) : 0.0;
            }
            if (host_.live) {
                host_.live->erase(id);
                keep_live(id);
            }
        }
        save();
        refresh(id);
    }

    // ==================== FIRST DATA ====================
    static std::string header(SoupMessageHeaders* h, const char* name) {
        const char* v = h ? soup_message_headers_get_one(h, name) : nullptr;
        return v ? std::string(v) : std::string();
    }
    static std::map<std::string, std::string> headers_of(WebKitURIResponse* response) {
        std::map<std::string, std::string> out;
        SoupMessageHeaders* h = response ? webkit_uri_response_get_http_headers(response) : nullptr;
        if (!h) return out;
        for (const char* name : {"accept-ranges", "content-encoding", "content-length", "content-range", "etag", "last-modified"}) {
            const std::string v = header(h, name);
            if (!v.empty()) out[name] = v;
        }
        return out;
    }

    void received(uint64_t id, WebKitDownload* dl) {
        Item* it = of(id, dl);
        if (!it || it->checked) return;
        DownloadItemInfo* row = row_of(id);
        if (!row || row->dest_path.empty()) return;
        it->checked = true;
        std::error_code ec;
        if (it->continued) {
            const std::string keep = dl_pause::keep_name(it->part);
            remove_one(keep);
            std::filesystem::create_hard_link(dl_pause::rest_name(it->part) + ".wkdownload", keep, ec);
            it->linked = !ec;
        } else {
            keep_first(*it, webkit_download_get_response(dl), row->dest_path);
        }
        if (!dl_pause::pausable(it->state) || !it->linked || !host_.live) return;
        (*host_.live)[id].pausable = true;
        refresh(id);
    }

    // Can the whole download be continued later? Then what arrives gets its second name.
    void keep_first(Item& it, WebKitURIResponse* response, const std::string& target) {
        if (!response || webkit_uri_response_get_status_code(response) != 200) return;
        std::map<std::string, std::string> h = headers_of(response);
        const uint64_t length = webkit_uri_response_get_content_length(response);
        std::string ranges = h["accept-ranges"];
        for (char& c : ranges) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        it.ranges = ranges == "bytes" && length > 0;
        it.total = length;
        const download_resume::Facts facts = download_resume::facts_of(h, length);
        it.validator = facts.validator;
        if (!facts.ok || it.validator.empty() || it.url.size() > download_log::kMaxAddress || download_log::clean_address(it.url).empty()) return;
        if (it.private_ && !it.tab_id) return;  // no tab owns the context: it could not be asked again
        for (int n = 1; n <= 20; ++n) {
            std::error_code ec;
            const std::string part = dl_pause::part_name(target, n);
            std::filesystem::create_hard_link(target + ".wkdownload", part, ec);  // never replaces a file that is there
            if (!ec) {
                it.target = target;
                it.part = part;
                it.state.part = it.linked = true;
                return;
            }
            if (ec != std::errc::file_exists) return;  // a file system without hard links: no Pause
        }
    }

    // ==================== PAUSE AND CONTINUE ====================
    void pause(uint64_t id) {
        const auto found = items_.find(id);
        const DownloadItemInfo* row = row_of(id);
        if (found == items_.end() || !row || row->status != "downloading") return;
        Item& it = found->second;
        if (!it.dl || !it.linked || !dl_pause::pausable(it.state)) return;
        if (!it.continued) it.have = size_of(it.part);
        // Under Tor for the whole browser nothing is kept for a restart: the close question has to name it.
        if (it.tor_whole && host_.private_ids) host_.private_ids->insert(id);
        it.state = dl_pause::step(it.state, dl_pause::Event::Pause);
        WebKitDownload* dl = it.dl;
        changed(id);
        webkit_download_cancel(dl);  // "failed" follows and closes the part
    }

    // False: the tab the download came from is gone, or it went through Tor and Tor is off now.
    bool may_load_again(const Item& it) {
        if (it.private_ && (!it.own_ctx || !host_.tab_of || host_.tab_of(it.own_ctx) != it.tab_id)) {
            toast("This download came from a private tab: open the link there again.");
            return false;
        }
        if (it.tor_whole && !(host_.tor_whole && host_.tor_whole())) {
            toast("The download could not be continued.");  // never loaded directly what came through Tor
            return false;
        }
        return true;
    }
    WebKitWebContext* context_of(const Item& it) { return it.private_ ? it.own_ctx : host_.shared ? host_.shared() : nullptr; }

    void resume(uint64_t id) {
        const auto found = items_.find(id);
        DownloadItemInfo* row = row_of(id);
        if (found == items_.end() || !row || !dl_pause::held_status(row->status)) return;
        Item& it = found->second;
        using dl_pause::Phase;
        if (it.state.phase != Phase::Paused && it.state.phase != Phase::Stopped) return;  // the part is being closed
        if (!it.state.part) {
            start_again(id);
            return;
        }
        if (!may_load_again(it)) return;
        std::error_code ec;
        const uint64_t size = std::filesystem::file_size(it.part, ec);
        if (ec) {
            it.state = dl_pause::step(it.state, dl_pause::Event::PartLost);
            row->status = dl_pause::kGone;
            remove_files(it);
            changed(id);
            return;
        }
        if (size < it.have) it.have = size;
        else if (size > it.have) std::filesystem::resize_file(it.part, it.have, ec);
        it.state = dl_pause::step(it.state, dl_pause::Event::Continue);
        it.continued = true;
        it.answered = it.claimed = it.cancel_wanted = it.linked = false;
        if (!it.private_ && host_.private_ids) host_.private_ids->erase(id);
        row->bytes = it.have;
        changed(id);
        ask(id);
    }

    void start_again(uint64_t id) {
        const auto found = items_.find(id);
        if (found == items_.end()) return;
        Item& it = found->second;
        using dl_pause::Phase;
        if (it.dl || (it.state.phase != Phase::Paused && it.state.phase != Phase::Stopped && it.state.phase != Phase::Dead)) return;
        if (!may_load_again(it) || download_log::clean_address(it.url).empty()) return;
        const std::string url = it.url;
        WebKitWebContext* ctx = context_of(it);
        if (!ctx) return;
        forget(id);
        if (host_.live) host_.live->erase(id);
        erase_row(id);  // the new attempt takes its place
        save();
        refresh(id);
        webkit_web_context_download_uri(ctx, url.c_str());
    }

    void ask(uint64_t id) {
        Item& it = items_[id];
        WebKitWebContext* ctx = context_of(it);
        if (!ctx) {
            no_answer(id, nullptr);
            return;
        }
        it.view = reinterpret_cast<WebKitWebView*>(g_object_new(webkit_web_view_get_type(), "web-context", ctx, nullptr));
        it.window = gtk_offscreen_window_new();
        gtk_container_add(reinterpret_cast<GtkContainer*>(it.window), reinterpret_cast<GtkWidget*>(it.view));
        gtk_widget_show_all(it.window);
        if (WebKitSettings* st = webkit_web_view_get_settings(it.view)) {
            webkit_settings_set_enable_javascript(st, 0);  // the answer is never shown
            const std::string agent = !it.agent.empty() ? it.agent : host_.agent ? host_.agent() : std::string();
            if (!agent.empty()) webkit_settings_set_user_agent(st, agent.c_str());
        }
        horeyeus_signal_connect(it.view, "decide-policy",
                                reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitPolicyDecision* d, WebKitPolicyDecisionType t, gpointer p) -> gboolean {
                                    if (!app_alive_flag()->load()) return 0;
                                    return instance().answer(id_of(p), v, d, t);
                                }),
                                as_data(id));
        horeyeus_signal_connect(it.view, "authenticate", reinterpret_cast<GCallback>(+[](WebKitWebView*, void*, gpointer p) -> gboolean {
                                    if (app_alive_flag()->load()) instance().no_answer(id_of(p), dl_pause::kRefused);
                                    return 1;
                                }),
                                as_data(id));
        horeyeus_signal_connect(it.view, "load-failed",
                                reinterpret_cast<GCallback>(+[](WebKitWebView*, WebKitLoadEvent, gchar*, GError*, gpointer p) -> gboolean {
                                    if (app_alive_flag()->load()) instance().no_answer(id_of(p), nullptr);  // ignored once answered
                                    return 1;
                                }),
                                as_data(id));
        it.timer = g_timeout_add(
            30000,
            +[](gpointer p) -> gboolean {
                if (!app_alive_flag()->load()) return 0;
                const auto found = instance().items_.find(id_of(p));
                if (found != instance().items_.end()) found->second.timer = 0;
                instance().no_answer(id_of(p), nullptr);
                return 0;
            },
            as_data(id));
        WebKitURIRequest* request = webkit_uri_request_new(it.url.c_str());
        if (SoupMessageHeaders* h = webkit_uri_request_get_http_headers(request)) {
            soup_message_headers_replace(h, "Range", download_resume::range_header(it.have).c_str());
            soup_message_headers_replace(h, "If-Range", it.validator.c_str());  // WebKit drops it; the answer is checked here
            if (!it.referer.empty()) soup_message_headers_replace(h, "Referer", it.referer.c_str());
        }
        webkit_web_view_load_request(it.view, request);
        g_object_unref(request);
    }

    // The hidden view's answer: only the matching missing part becomes a download, nothing else is loaded.
    gboolean answer(uint64_t id, WebKitWebView* view, WebKitPolicyDecision* decision, WebKitPolicyDecisionType type) {
        const auto found = items_.find(id);
        if (found == items_.end() || found->second.view != view) {
            webkit_policy_decision_ignore(decision);
            return 1;
        }
        Item& it = found->second;
        if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) return 0;
        if (type != WEBKIT_POLICY_DECISION_TYPE_RESPONSE || it.answered || it.state.phase != dl_pause::Phase::Asking) {
            webkit_policy_decision_ignore(decision);
            return 1;
        }
        WebKitURIResponse* response = webkit_response_policy_decision_get_response(reinterpret_cast<WebKitResponsePolicyDecision*>(decision));
        const int status = response ? static_cast<int>(webkit_uri_response_get_status_code(response)) : 0;
        std::map<std::string, std::string> h = headers_of(response);
        if (download_resume::accept_answer(status, h["content-range"], it.have, it.total) &&
            dl_pause::same_file(it.validator, h["etag"], h["last-modified"], h["content-encoding"])) {
            stop_timer(it);
            it.answered = true;
            it.state = dl_pause::step(it.state, dl_pause::Event::Answered);
            webkit_policy_decision_download(decision);
            return 1;
        }
        webkit_policy_decision_ignore(decision);
        const bool signin = status == 401 || status == 403 || status == 404 || status == 407 || status == 410;
        const bool other_file = status == 200 || status == 206 || status == 416;
        no_answer(id, signin ? dl_pause::kRefused : other_file ? dl_pause::kChanged : nullptr);
        return 1;
    }

    // Continue got no missing part. reason: it cannot be continued any more; nullptr: it may be tried again.
    void no_answer(uint64_t id, const char* reason) {
        const auto found = items_.find(id);
        DownloadItemInfo* row = row_of(id);
        if (found == items_.end() || !row || found->second.state.phase != dl_pause::Phase::Asking) return;
        Item& it = found->second;
        drop_view(it);
        if (reason) {
            it.state = dl_pause::step(it.state, dl_pause::Event::Rejected);
            row->status = reason;
        } else {
            it.state = dl_pause::step(it.state, dl_pause::Event::NoAnswer);
            toast("The download could not be continued.");
        }
        changed(id);
    }

    static void stop_timer(Item& it) {
        if (it.timer) g_source_remove(it.timer);
        it.timer = 0;
    }
    // Later, not now: this can run inside a signal of the view.
    static void drop_view(Item& it) {
        stop_timer(it);
        if (it.window)
            g_idle_add(+[](gpointer w) -> gboolean { gtk_widget_destroy(static_cast<GtkWidget*>(w)); return 0; }, it.window);
        it.window = nullptr;
        it.view = nullptr;
    }

    // ==================== WORKER THREADS ====================
    static void on_main(std::function<void()> fn) {
        g_idle_add(
            +[](gpointer d) -> gboolean {
                std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()>*>(d));
                if (app_alive_flag()->load()) (*f)();
                return 0;
            },
            new std::function<void()>(std::move(fn)));
    }

    // A continued transfer ended early: what it loaded goes behind the part.
    void append_kept(uint64_t id, Item& it) {
        const uint64_t gen = ++it.gen, have = it.have;
        const std::string part = it.part, keep = dl_pause::keep_name(it.part);
        std::thread([id, gen, have, part, keep]() {
            dl_pause::append_file(part, keep, have);
            remove_one(keep);
            on_main([id, gen, part]() { instance().appended(id, gen, part); });
        }).detach();
    }
    void appended(uint64_t id, uint64_t gen, const std::string& part) {
        const auto found = items_.find(id);
        if (found == items_.end()) {  // cancelled meanwhile
            remove_parts(part);
            return;
        }
        Item& it = found->second;
        if (it.gen != gen) return;
        it.have = size_of(it.part);
        it.state = dl_pause::step(it.state, dl_pause::Event::Kept);
        changed(id);
    }

    void join(uint64_t id, Item& it, WebKitDownload* dl) {
        g_object_ref(dl);
        const std::string part = it.part, rest = dl_pause::rest_name(it.part), target = it.target;
        const uint64_t total = it.total;
        std::thread([id, dl, part, rest, target, total]() {
            // The final name never replaces a file that appeared meanwhile.
            const std::string final_path = dl_pause::free_name(target, [](const std::string& p) {
                std::error_code ec;
                return std::filesystem::exists(std::filesystem::symlink_status(p, ec));
            });
            const bool ok = !final_path.empty() && download_resume::join_parts(part, rest, final_path, total).empty();
            if (ok) remove_parts(part);
            on_main([id, dl, final_path, ok]() { instance().joined(id, dl, final_path, ok); });
        }).detach();
    }
    void joined(uint64_t id, WebKitDownload* dl, const std::string& final_path, bool ok) {
        const auto found = items_.find(id);
        DownloadItemInfo* row = row_of(id);
        if (found != items_.end() && row) {
            Item& it = found->second;
            if (ok) {
                row->status = "downloading";  // "finished" below completes it like any other
                row->dest_path = final_path;
                row->filename = std::filesystem::path(final_path).filename().string();
                it.state = dl_pause::step(it.state, dl_pause::Event::Joined);
            } else {
                row->status = dl_pause::kNotJoined;
                it.state = dl_pause::step(it.state, dl_pause::Event::NotJoined);
            }
            if (host_.live) host_.live->erase(id);
            save();
        }
        g_signal_emit_by_name(dl, "finished");  // now the row, the message and the notification are those of any download
        g_object_unref(dl);
    }

    // ==================== KEPT FOR A RESTART ====================
    static std::filesystem::path store_file(const std::string& root) { return std::filesystem::path(root) / "downloads-paused.tsv"; }

    // closing: only what is paused or stopped; a running one stops with the window.
    static bool kept_for_restart(const Item& it, bool closing) {
        using dl_pause::Phase;
        const Phase p = it.state.phase;
        if (it.private_ || it.tor_whole || it.part.empty()) return false;
        if (p == Phase::Pausing || p == Phase::Paused || p == Phase::Breaking || p == Phase::Stopped) return it.state.part;
        // Being put together: all of it is loaded, and the stored length says where to cut if the browser ends first.
        if (p == Phase::Joining) return true;
        // While a continued one runs the part on the disk is as it was: it survives a crash.
        return !closing && (p == Phase::Asking || (p == Phase::Running && it.continued));
    }

    void save(bool closing = false) {
        if (host_.data_root.empty() || shut_) return;
        const long long self = platform::current_pid();
        std::vector<dl_pause::Saved> mine;
        for (const auto& [id, it] : items_) {
            if (!kept_for_restart(it, closing)) continue;
            const bool broke = it.state.phase == dl_pause::Phase::Breaking || it.state.phase == dl_pause::Phase::Stopped;
            mine.push_back({self, it.when, broke ? "stopped" : "paused", it.have, it.total, it.validator,
                            download_log::clean_address(it.url), it.target, it.part});
        }
        const std::string root = host_.data_root;
        auto op = [root, mine, self]() -> std::optional<bool> {
            std::error_code ec;
            const std::filesystem::path file = store_file(root);
            if (mine.empty() && !std::filesystem::exists(file, ec)) return true;
            std::filesystem::create_directories(root, ec);
            const platform::FolderLock lock(root);
            if (save_later::must_wait(lock)) return std::nullopt;
            const std::string text = download_log::read_file(file);
            const auto all = dl_pause::merge(dl_pause::parse(text), mine, self);
            if (all.empty()) {
                if (!text.empty()) std::filesystem::remove(file, ec);  // an unreadable file is left alone
                return true;
            }
            return platform::write_private_file(file, dl_pause::serialize(all), true);
        };
        save_later::write<bool>("paused-downloads:" + root, "save", op, true, nullptr, true);
    }

    // Takes over what no running window holds. Parts older than 30 days are removed.
    void load() {
        if (host_.data_root.empty()) return;
        const long long self = platform::current_pid();
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        std::vector<dl_pause::Saved> mine, others;
        {
            std::error_code ec;
            const std::filesystem::path file = store_file(host_.data_root);
            if (std::filesystem::exists(file, ec)) {
                const platform::FolderLock lock(host_.data_root);
                if (lock.busy()) return;  // they come back at the next start
                const std::string text = download_log::read_file(file);
                for (auto& s : dl_pause::parse(text)) {
                    if (s.pid != self && download_log::process_alive(s.pid)) others.push_back(s);
                    else if (dl_pause::too_old(s.when, now)) remove_parts(s.part);
                    else {
                        s.pid = self;
                        mine.push_back(s);
                    }
                }
                std::vector<dl_pause::Saved> all = mine;
                all.insert(all.end(), others.begin(), others.end());
                if (!all.empty()) platform::write_private_file(file, dl_pause::serialize(all), true);
                else if (!text.empty()) std::filesystem::remove(file, ec);  // an unreadable file is left alone
            }
        }
        std::set<std::string> held;
        for (const auto& s : others) held.insert(s.part);
        for (const auto& s : mine) {
            held.insert(s.part);
            adopt(s);
        }
        sweep(held);
    }

    void adopt(const dl_pause::Saved& s) {
        if (!host_.rows || !host_.next_id) return;
        remove_one(dl_pause::rest_name(s.part));
        remove_one(dl_pause::keep_name(s.part));
        std::error_code ec;
        const uint64_t size = std::filesystem::file_size(s.part, ec);
        const bool lost = static_cast<bool>(ec);
        if (lost && size_of(s.target) == s.total) return;  // put together just before the browser ended
        DownloadItemInfo* row = nullptr;
        for (auto at = host_.rows->rbegin(); at != host_.rows->rend() && !row; ++at)
            if (!items_.count(at->id) && at->dest_path == s.target && at->status != "completed" && download_log::clean_address(at->url) == s.url)
                row = &*at;
        if (!row) {
            DownloadItemInfo added;
            added.id = (*host_.next_id)++;
            added.url = s.url;
            added.dest_path = s.target;
            added.filename = std::filesystem::path(s.target).filename().string();
            host_.rows->push_back(added);
            row = &host_.rows->back();
        }
        if (lost) {
            row->status = dl_pause::kGone;
            return;
        }
        Item it;
        it.state = {s.status == "stopped" ? dl_pause::Phase::Stopped : dl_pause::Phase::Paused, true};
        it.url = s.url;
        it.validator = s.validator;
        it.target = s.target;
        it.part = s.part;
        it.total = s.total;
        it.have = std::min<uint64_t>(s.have, size);
        it.ranges = true;
        it.when = s.when;
        if (size > it.have) std::filesystem::resize_file(s.part, it.have, ec);  // the browser ended while appending
        row->status = s.status;
        row->bytes = it.have;
        row->progress = static_cast<double>(it.have) / static_cast<double>(it.total);
        items_[row->id] = std::move(it);
        keep_live(row->id);
    }

    // Parts nobody holds (left by a crash) go after 30 days.
    void sweep(const std::set<std::string>& held) {
        const std::string folder = host_.folder ? host_.folder() : std::string();
        if (folder.empty()) return;
        std::error_code ec;
        std::vector<std::filesystem::path> old;
        const auto limit = std::filesystem::file_time_type::clock::now() - std::chrono::seconds(dl_pause::kKeepSeconds);
        size_t seen = 0;
        for (std::filesystem::directory_iterator at(folder, ec), end; !ec && at != end && seen < 50000; at.increment(ec), ++seen) {
            const std::string ext = at->path().extension().string();
            if (ext != ".perow-part" && ext != ".perow-rest" && ext != ".perow-keep") continue;
            std::error_code one;
            if (held.count(at->path().string()) || !at->is_regular_file(one)) continue;
            const auto when = at->last_write_time(one);
            if (!one && when < limit) old.push_back(at->path());
        }
        for (const auto& p : old) remove_one(p.string());
    }
};

}  // namespace horeyeus
