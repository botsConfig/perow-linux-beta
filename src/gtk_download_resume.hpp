#pragma once
// Pause and Continue of downloads. Included by browser_ui.cpp only.
//
// While a download runs, WebKit writes "<destination>.wkdownload" and removes it when the transfer is cancelled or
// breaks. A second name (hard link) "<destination>.<8 hex>.perow-part", made when the first data arrives, keeps what was
// loaded. Continue asks for the missing part with a hidden view in the context the download came from, turns only a
// matching 206 answer into a download, puts that rest behind the part and renames the part to the final name. Each
// address asked, redirects too, passes the rules of a normal download. "Start again" and "Try again" ask for the whole
// file with such a hidden view under the same rules. Every part has a line in downloads-paused.tsv
// from before it is made until it is gone, and only files named there are ever removed.
// Rules of the states and of that file: download_resume_state.hpp. Checks of the server's headers: download_resume.hpp.

#include "app_alive.hpp"
#include "builtin_extra_pages.hpp"  // DownloadLive
#include "download_resume_api.hpp"
#include "download_resume_state.hpp"
#include "gtk_https_only.hpp"
#include "gtk_webkit_abi.hpp"
#include "platform.hpp"
#include "save_later.hpp"

#include <fcntl.h>
#include <unistd.h>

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
    std::function<WebKitWebContext*()> shared;             // the context of normal tabs
    std::function<bool()> tor_whole;
    std::function<std::string()> folder, agent;            // download folder, user agent
    const UserConfig* config = nullptr;                    // "Only secure connections"
    std::function<std::string(WebKitWebView*)> site;       // the website of the tab (or pop-up) that shows this view
    // The filter list, by the rule of that website: does it stop this address, and putting it on the hidden view.
    std::function<bool(const std::string& url, const std::string& site, bool private_tab)> blocked;
    std::function<void(WebKitWebView*, const std::string& site, bool private_tab)> dress;
    // One reference to a private session, held while a download may need it.
    std::function<std::shared_ptr<void>(WebKitWebContext*)> hold = [](WebKitWebContext* ctx) {
        return std::shared_ptr<void>(g_object_ref(ctx), [](void* p) { g_object_unref(p); });
    };
    // The hidden view that asks `url`, in that context.
    std::function<WebKitWebView*(WebKitWebContext*, const std::string& url)> hidden_view = [](WebKitWebContext* ctx, const std::string&) {
        return reinterpret_cast<WebKitWebView*>(g_object_new(webkit_web_view_get_type(), "web-context", ctx, nullptr));
    };
};

class DownloadResume {
public:
    // At the start of a window, after the remembered list was loaded: paused downloads come back.
    void start(DownloadResumeHost host) {
        host_ = std::move(host);
        mark_ = platform::file_stamp(mark_file(host_.data_root));  // what was deleted before this window counts already
        load();
    }

    // Views of a private session: its tab and the pop-ups of that tab. When the last one goes, the session is gone.
    void view_opened(WebKitWebContext* ctx) { views_.add(ctx); }
    void view_closed(WebKitWebContext* ctx) {
        if (ctx && views_.remove(ctx)) context_gone(ctx);
    }
    void popup_opened(WebKitWebView* popup, WebKitWebContext* ctx) {
        if (!popup || !views_.alive(ctx)) return;
        views_.add(ctx);
        g_signal_connect_data(
            popup, "destroy",
            reinterpret_cast<GCallback>(+[](WebKitWebView*, gpointer c) {
                if (app_alive_flag()->load()) instance().view_closed(static_cast<WebKitWebContext*>(c));
            }),
            ctx, nullptr, 0);
    }

    // "Delete browsing data: Downloads", after the finished, paused and stopped rows were taken out of the list: their
    // parts and lines go, also those that a closed window left. Other open windows are told to remove their own.
    void delete_held() {
        forget_removed();
        if (host_.data_root.empty() || shut_) return;
        const std::string root = host_.data_root;
        const long long self = platform::current_pid();
        auto op = [root, self]() -> std::optional<bool> {
            std::error_code ec;
            const std::filesystem::path file = store_file(root);
            if (!std::filesystem::exists(file, ec)) return true;
            const platform::FolderLock lock(root);
            if (save_later::must_wait(lock)) return std::nullopt;
            const std::string text = download_log::read_file(file);
            std::vector<dl_pause::Saved> keep;
            for (const auto& s : dl_pause::parse(text)) {
                if (s.pid != self && !download_log::process_alive(s.pid)) clean_up(s);
                else keep.push_back(s);
            }
            if (!keep.empty()) return platform::write_private_file(file, dl_pause::serialize(keep), true);
            if (!text.empty()) std::filesystem::remove(file, ec);
            return true;
        };
        save_later::write<bool>("paused-downloads:" + root, "delete", op, true, nullptr, true);
        platform::write_private_file(mark_file(root), std::to_string(self) + "\n", true);
        mark_ = platform::file_stamp(mark_file(root));
    }

    // Another window deleted the download data: what is paused or stopped here goes too.
    void follow(bool tell = true) {
        if (host_.data_root.empty() || shut_) return;
        const platform::FileStamp now = platform::file_stamp(mark_file(host_.data_root));
        if (now == mark_) return;
        mark_ = now;
        if (now == platform::FileStamp{} || !host_.rows) return;
        std::vector<uint64_t> ids;
        for (const auto& d : *host_.rows)
            if (dl_pause::held_status(d.status)) ids.push_back(d.id);
        for (uint64_t id : ids) {
            forget(id);
            if (host_.live) host_.live->erase(id);
            erase_row(id);
            if (tell) refresh(id);
        }
        if (!ids.empty()) save();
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
            Item begun;
            const bool again = take_over(webkit_download_get_web_view(dl), begun);
            Item it;
            if (WebKitURIRequest* req = webkit_download_get_request(dl)) {
                if (const gchar* u = webkit_uri_request_get_uri(req)) it.url = u;
                if (SoupMessageHeaders* h = webkit_uri_request_get_http_headers(req)) {
                    it.referer = header(h, "Referer");  // sent again exactly as the engine sent it, never a fuller one
                    it.agent = header(h, "User-Agent");
                }
            }
            it.private_ = is_private;
            if (is_private) keep_session(it, from);
            it.tor_whole = host_.tor_whole && host_.tor_whole();
            if (again) {  // the view is the hidden one: website and choices are those of the download it replaces
                it.site = begun.site;
                it.allowed = begun.allowed;
                it.view = begun.view;
                it.window = begun.window;
            } else if (WebKitWebView* view = webkit_download_get_web_view(dl)) {
                if (host_.site) it.site = host_.site(view);
                // What "Continue" without protection allowed in that private view counts for this download too.
                if (is_private || it.tor_whole) it.allowed = gtk_https_only::allowed_hosts(view, true);
            }
            if (it.tor_whole) tor_rows_.insert(id);
            items_[id] = std::move(it);
            if (again && begun.cancel_wanted) webkit_download_cancel(dl);  // removed before it began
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
        end_again(id);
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
            remove_parts(it.part);  // the name stays for the transfer that is about to begin and be cancelled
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
        std::vector<uint64_t> asked;
        for (const auto& [id, it] : again_)
            if (!row_of(id)) asked.push_back(id);
        for (uint64_t id : asked) end_again(id);
    }

    // "Try again" of a failed row that has nothing of its own any more: the whole file, asked for like "Start again".
    // Its website is not known, so the filter list applies by default.
    void try_again(uint64_t id) {
        const DownloadItemInfo* row = row_of(id);
        if (shut_ || !row || again_.count(id)) return;
        Item from;
        from.url = row->url;
        from.tor_whole = tor_rows_.count(id) || (host_.tor_whole && host_.tor_whole());
        if (may_load_again(from)) ask_whole(id, from);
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
            if (it.own_ctx.get() == ctx) ids.push_back(id);
        for (uint64_t id : ids) {
            Item& it = items_[id];
            it.own_ctx.reset();  // nothing keeps the private session alive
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
        if (!ids.empty()) save();
        std::vector<uint64_t> asked;
        for (const auto& [id, it] : again_)
            if (it.own_ctx.get() == ctx) asked.push_back(id);
        for (uint64_t id : asked) {
            again_[id].own_ctx.reset();
            end_again(id);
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
        follow(false);
        for (auto& [id, it] : items_) {
            drop_view(it);
            if (!kept_when_closing(it)) remove_files(it);
        }
        save();  // after the files: a line stays as long as its part
        for (auto& [id, it] : items_) it.own_ctx.reset();
        for (auto& [id, it] : again_) drop_view(it);
        again_.clear();
        if (timer_) g_source_remove(timer_);
        timer_ = 0;
        shut_ = true;
    }

    static DownloadResume& instance() {
        static DownloadResume one;
        return one;
    }

private:
    friend struct DownloadResumeProbe;  // the tests put items in and look at them
    friend struct DownloadAgainProbe;

    struct Item {
        dl_pause::State state;
        WebKitDownload* dl = nullptr;            // the transfer under way
        std::shared_ptr<void> own_ctx;           // isolated and Tor tabs only: held while the session has a view
        bool private_ = false, tor_whole = false;
        std::string url, validator, target, part, referer, agent;
        std::string site;                        // the website of the tab it came from, for its blocking choice
        https_only::Hosts allowed;               // hosts that may be asked over http (private items)
        std::string hop;                         // the address the hidden view asks now
        int hops = 0;
        bool all_there = false;                  // being named: `target` is the name it gets
        uint64_t have = 0, total = 0;
        bool whole = false;                      // the hidden view asks for the whole file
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
    std::map<uint64_t, Item> again_;             // "Start again" and "Try again" while the hidden view asks
    std::set<uint64_t> tor_rows_;                // loaded through Tor for the whole browser: never loaded without it
    std::vector<DownloadItemInfo> logged_;
    dl_pause::Views views_;                      // private sessions that still have a view
    platform::FileStamp mark_;                   // downloads-paused.cleared as last seen
    guint timer_ = 0;                            // looks at that file while there is something to delete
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
    static void remove_files(Item& it) {
        remove_parts(it.part);
        it.part.clear();  // and with it the line
    }
    static uint64_t size_of(const std::string& path) {
        std::error_code ec;
        const auto n = std::filesystem::file_size(path, ec);
        return ec ? 0 : static_cast<uint64_t>(n);
    }
    static bool name_taken(const std::string& path) {
        std::error_code ec;
        return std::filesystem::exists(std::filesystem::symlink_status(path, ec));
    }
    static void sync_path(const std::string& path) {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return;
        ::fsync(fd);
        ::close(fd);
    }
    // A part that holds the whole file and has no other name yet gets a free name beside `target`; "" when it could not.
    static std::string name_whole(const std::string& part, const std::string& target) {
        std::error_code ec;
        if (std::filesystem::equivalent(target, part, ec)) {
            remove_one(part);  // it has its name already: only the part name goes
            return target;
        }
        const std::string final_path = dl_pause::free_name(target, name_taken);
        return download_resume::publish_part(part, final_path) ? final_path : std::string();
    }
    // A line whose window is gone and that offers nothing: what it names goes. A whole file is named, never removed.
    static void clean_up(const dl_pause::Saved& s) {
        if (s.status != "private" && size_of(s.part) == s.total) name_whole(s.part, s.target);
        const std::string rest = dl_pause::rest_name(s.part);
        remove_parts(s.part);
        if (!rest.empty()) remove_one(rest + ".wkdownload");
    }
    void forget(uint64_t id) {
        end_again(id);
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
        if (it.private_ && !it.own_ctx) return;  // the session has no view: it could not be asked again
        for (int n = 0; n < 3; ++n) {
            it.target = target;
            it.part = dl_pause::part_name(target, dl_pause::new_tag());
            it.state.part = true;
            save();  // the line is there before the file is
            std::error_code ec;
            std::filesystem::create_hard_link(target + ".wkdownload", it.part, ec);  // never replaces a file that is there
            if (!ec) {
                it.linked = true;
                return;
            }
            it.part.clear();
            it.state.part = false;
            save();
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

    // A private download holds its session only while that session has a view; one that begins later gets none.
    void keep_session(Item& it, WebKitWebContext* from) {
        if (views_.alive(from) && host_.hold) it.own_ctx = host_.hold(from);
    }

    // False: the tab the download came from is gone, or it went through Tor and Tor is off now.
    bool may_load_again(const Item& it) {
        if (it.private_ && (!it.own_ctx || !views_.alive(it.own_ctx.get()))) {
            toast("This download came from a private tab: open the link there again.");
            return false;
        }
        if (it.tor_whole && !(host_.tor_whole && host_.tor_whole())) {
            toast("The download could not be continued.");  // never loaded directly what came through Tor
            return false;
        }
        return true;
    }
    WebKitWebContext* context_of(const Item& it) {
        return it.private_ ? static_cast<WebKitWebContext*>(it.own_ctx.get()) : host_.shared ? host_.shared() : nullptr;
    }
    // May the next request of a Continue go to `url`? The rules of a normal download: web addresses only, never from
    // https on to http, "Only secure connections" and the filter list of the website it came from. (The strict rules
    // for trackers and cookies belong to the context and hold for the hidden view by themselves.)
    bool may_ask(const Item& it, const std::string& from, const std::string& url) {
        const bool private_tab = it.private_ || it.tor_whole;
        const bool secure = host_.config &&
                            https_only::applies(*host_.config, url, private_tab ? it.allowed : gtk_https_only::session_hosts(), private_tab);
        return dl_pause::hop_allowed(from, url, secure) && !(host_.blocked && host_.blocked(url, it.site, private_tab));
    }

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
        settle(it, size);
        if (it.total && it.have == it.total) {  // everything had arrived: nothing to ask for
            complete(id);
            return;
        }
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
        if (again_.count(id) || !may_load_again(it)) return;  // a second press while it asks does nothing
        ask_whole(id, it);
    }

    // ==================== THE WHOLE FILE AGAIN ====================
    // Asked for with a hidden view like a Continue, without a range. The row stays as it is until a download begins.
    void ask_whole(uint64_t id, const Item& from) {
        Item it;
        it.whole = true;
        it.url = from.url;
        it.referer = from.referer;
        it.agent = from.agent;
        it.site = from.site;
        it.allowed = from.allowed;
        it.private_ = from.private_;
        it.tor_whole = from.tor_whole;
        it.own_ctx = from.own_ctx;  // a private session lives while it is asked
        if (!may_ask(it, "", it.url) || !context_of(it)) {
            toast("The download could not be continued.");
            return;
        }
        Item& asked = again_[id] = std::move(it);
        asked.timer = after_30s(id);
        load(id, asked, asked.url);
    }

    // The asking for a whole file ends and nothing is loaded. tell: the person is told.
    void end_again(uint64_t id, bool tell = false) {
        const auto found = again_.find(id);
        if (found == again_.end()) return;
        Item& it = found->second;
        if (it.answered && it.timer) {  // the download is about to begin: it is cancelled then
            it.cancel_wanted = true;
            return;
        }
        drop_view(it);
        again_.erase(found);
        if (tell) toast("The download could not be continued.");
    }

    // The download that came out of the asking view begins: only now the old row goes.
    bool take_over(const WebKitWebView* view, Item& begun) {
        if (!view) return false;
        for (const auto& entry : again_) {
            if (entry.second.view != view || !entry.second.answered) continue;
            const uint64_t id = entry.first;
            begun = std::move(again_[id]);
            again_.erase(id);
            stop_timer(begun);
            forget(id);
            if (host_.live) host_.live->erase(id);
            erase_row(id);
            save();
            refresh(id);
            return true;
        }
        return false;
    }

    // The length to go on from, for a part that is `size` long and has `have` bytes saved. What is behind them is cut,
    // where the file may be cut; else it stays: it arrived in order.
    static void settle(Item& it, uint64_t size) {
        std::error_code ec;
        if (size > it.have && dl_pause::may_cut(it.part, it.total)) std::filesystem::resize_file(it.part, it.have, ec);
        else it.have = size;
    }

    void ask(uint64_t id) {
        Item& it = items_[id];
        if (!context_of(it)) {
            no_answer(id, nullptr);
            return;
        }
        if (!may_ask(it, "", it.url)) {
            no_answer(id, dl_pause::kBlocked);
            return;
        }
        it.hops = 0;
        it.timer = after_30s(id);
        load(id, it, it.url);
    }

    static guint after_30s(uint64_t id) {
        return g_timeout_add(
            30000,
            +[](gpointer p) -> gboolean {
                if (app_alive_flag()->load()) instance().timed_out(id_of(p));
                return 0;
            },
            as_data(id));
    }
    void timed_out(uint64_t id) {
        const auto asked = again_.find(id);
        if (asked != again_.end()) {
            asked->second.timer = 0;
            end_again(id, !asked->second.answered);
            return;
        }
        const auto found = items_.find(id);
        if (found != items_.end()) found->second.timer = 0;
        no_answer(id, nullptr);
    }

    // The item whose hidden view this is; nullptr for a view already left behind.
    Item* asking(uint64_t id, const WebKitWebView* view) {
        const auto again = again_.find(id);
        if (again != again_.end() && again->second.view == view) return &again->second;
        const auto found = items_.find(id);
        return found != items_.end() && found->second.view == view ? &found->second : nullptr;
    }
    // May a redirect to `next` be followed? The rules of the first address, and not more than kMaxHops of them.
    bool may_follow(Item& it, const std::string& next) {
        if (++it.hops > dl_pause::kMaxHops || !may_ask(it, it.hop, next)) return false;
        return true;
    }

    // A new hidden view asks for `url`. Referer and If-Range go to the first address's server only; a whole file is
    // asked for without Range and If-Range.
    void load(uint64_t id, Item& it, const std::string& url) {
        it.hop = url;
        it.view = host_.hidden_view ? host_.hidden_view(context_of(it), url) : nullptr;
        if (!it.view) return;  // the 30 seconds end it
        it.window = gtk_offscreen_window_new();
        gtk_container_add(reinterpret_cast<GtkContainer*>(it.window), reinterpret_cast<GtkWidget*>(it.view));
        gtk_widget_show_all(it.window);
        if (WebKitSettings* st = webkit_web_view_get_settings(it.view)) {
            webkit_settings_set_enable_javascript(st, 0);  // the answer is never shown
            const std::string agent = !it.agent.empty() ? it.agent : host_.agent ? host_.agent() : std::string();
            if (!agent.empty()) webkit_settings_set_user_agent(st, agent.c_str());
        }
        if (host_.dress) host_.dress(it.view, it.site, it.private_ || it.tor_whole);
        horeyeus_signal_connect(it.view, "decide-policy",
                                reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitPolicyDecision* d, WebKitPolicyDecisionType t, gpointer p) -> gboolean {
                                    if (!app_alive_flag()->load()) return 0;
                                    return instance().answer(id_of(p), v, d, t);
                                }),
                                as_data(id));
        horeyeus_signal_connect(it.view, "authenticate", reinterpret_cast<GCallback>(+[](WebKitWebView* v, void*, gpointer p) -> gboolean {
                                    if (app_alive_flag()->load() && instance().asking(id_of(p), v)) instance().no_answer(id_of(p), dl_pause::kRefused);
                                    return 1;
                                }),
                                as_data(id));
        horeyeus_signal_connect(it.view, "load-failed",
                                reinterpret_cast<GCallback>(+[](WebKitWebView* v, WebKitLoadEvent, gchar*, GError*, gpointer p) -> gboolean {
                                    // ignored once answered, and for the view of an address already left behind
                                    if (app_alive_flag()->load() && instance().asking(id_of(p), v)) instance().no_answer(id_of(p), nullptr);
                                    return 1;
                                }),
                                as_data(id));
        WebKitURIRequest* request = webkit_uri_request_new(url.c_str());
        if (SoupMessageHeaders* h = webkit_uri_request_get_http_headers(request)) {
            if (!it.whole) soup_message_headers_replace(h, "Range", download_resume::range_header(it.have).c_str());
            if (dl_pause::server_of(url) == dl_pause::server_of(it.url)) {
                // WebKit drops If-Range; the answer is checked here
                if (!it.whole) soup_message_headers_replace(h, "If-Range", it.validator.c_str());
                if (!it.referer.empty()) soup_message_headers_replace(h, "Referer", it.referer.c_str());
            }
        }
        webkit_web_view_load_request(it.view, request);
        g_object_unref(request);
    }

    // The hidden view's answer: only the matching missing part, or for a whole file an answer of success, becomes a
    // download. Nothing else is loaded.
    gboolean answer(uint64_t id, WebKitWebView* view, WebKitPolicyDecision* decision, WebKitPolicyDecisionType type) {
        Item* asked = asking(id, view);
        if (!asked) {
            webkit_policy_decision_ignore(decision);
            return 1;
        }
        Item& it = *asked;
        const bool waiting = !it.answered && (it.whole || it.state.phase == dl_pause::Phase::Asking);
        if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) {
            WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(
                reinterpret_cast<WebKitNavigationPolicyDecision*>(decision));
            if (action && !webkit_navigation_action_is_redirect(action)) return 0;  // our own request
            WebKitURIRequest* request = action ? webkit_navigation_action_get_request(action) : nullptr;
            const gchar* uri = request ? webkit_uri_request_get_uri(request) : nullptr;
            const std::string next = uri ? uri : "";
            // The engine follows no redirect by itself: the decision is always "ignore". It is said after the view was
            // left, so that the view's "load-failed" means nothing any more.
            if (waiting) {
                if (!may_follow(it, next)) {
                    no_answer(id, dl_pause::kBlocked);
                } else {
                    close_view(it);
                    load(id, it, next);  // asked anew, with the headers that server may see
                }
            }
            webkit_policy_decision_ignore(decision);
            return 1;
        }
        if (type != WEBKIT_POLICY_DECISION_TYPE_RESPONSE || !waiting) {
            webkit_policy_decision_ignore(decision);
            return 1;
        }
        WebKitURIResponse* response = webkit_response_policy_decision_get_response(reinterpret_cast<WebKitResponsePolicyDecision*>(decision));
        const int status = response ? static_cast<int>(webkit_uri_response_get_status_code(response)) : 0;
        std::map<std::string, std::string> h = headers_of(response);
        if (it.whole) {
            if (dl_pause::becomes_download(status) && row_of(id)) {
                it.answered = true;  // the timer runs on until the download begins
                webkit_policy_decision_download(decision);
                return 1;
            }
            webkit_policy_decision_ignore(decision);
            end_again(id, true);
            return 1;
        }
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

    // The hidden view got nothing. reason: it cannot be continued any more; nullptr: it may be tried again. For a whole
    // file the row stays as it was.
    void no_answer(uint64_t id, const char* reason) {
        const auto asked = again_.find(id);
        if (asked != again_.end()) {
            if (!asked->second.answered) end_again(id, true);  // a download that was accepted "fails" to load here
            return;
        }
        const auto found = items_.find(id);
        DownloadItemInfo* row = row_of(id);
        if (found == items_.end() || !row || found->second.state.phase != dl_pause::Phase::Asking) return;
        Item& it = found->second;
        drop_view(it);
        if (reason) {
            it.state = dl_pause::step(it.state, dl_pause::Event::Rejected);
            remove_files(it);  // only "Start again" is left, which loads the whole file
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
        close_view(it);
    }
    static void close_view(Item& it) {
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
        const uint64_t gen = ++it.gen, have = it.have, total = it.total;
        const std::string part = it.part, keep = dl_pause::keep_name(it.part);
        save();  // the saved length is in the file before the part grows
        std::thread([id, gen, have, total, part, keep]() {
            dl_pause::append_file(part, keep, have, total);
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
        if (it.total && it.have == it.total) complete(id);  // the connection broke behind the last byte
        else changed(id);
    }

    // The part holds the whole file and gets its final name. The state file says so before the name is made.
    bool publish(Item& it, std::string& final_path) {
        final_path = dl_pause::free_name(it.target, name_taken);  // never replaces a file that appeared meanwhile
        if (final_path.empty()) return false;
        it.target = final_path;
        it.have = it.total;
        it.all_there = true;
        it.state.phase = dl_pause::Phase::Joining;
        sync_path(it.part);
        save();
        sync_path(host_.data_root);
        if (!download_resume::publish_part(it.part, final_path)) return false;
        remove_files(it);
        return true;
    }

    // A whole part without a transfer of WebKit: the row is completed here.
    void complete(uint64_t id) {
        const auto found = items_.find(id);
        DownloadItemInfo* row = row_of(id);
        if (found == items_.end() || !row) return;
        std::string final_path;
        if (publish(found->second, final_path)) {
            finished_row(*row, final_path, found->second.total);
            items_.erase(found);
        } else {
            found->second.state.phase = dl_pause::Phase::Dead;
            row->status = dl_pause::kNotJoined;
            remove_files(found->second);
        }
        if (host_.live) host_.live->erase(id);
        save();
        refresh(id);
    }
    static void finished_row(DownloadItemInfo& row, const std::string& path, uint64_t total) {
        row.status = "completed";
        row.dest_path = path;
        row.filename = std::filesystem::path(path).filename().string();
        row.bytes = total;
        row.progress = 1.0;
    }

    void join(uint64_t id, Item& it, WebKitDownload* dl) {
        g_object_ref(dl);
        const std::string part = it.part, rest = dl_pause::rest_name(it.part);
        const uint64_t have = it.have, total = it.total;
        std::thread([id, dl, part, rest, have, total]() {
            const bool ok = size_of(rest) == total - have && dl_pause::append_file(part, rest, have, total) && size_of(part) == total;
            if (ok) remove_one(rest);
            on_main([id, dl, ok]() { instance().joined(id, dl, ok); });
        }).detach();
    }
    void joined(uint64_t id, WebKitDownload* dl, bool appended) {
        const auto found = items_.find(id);
        DownloadItemInfo* row = row_of(id);
        if (found != items_.end() && row) {
            Item& it = found->second;
            std::string final_path;
            if (appended && publish(it, final_path)) {
                row->status = "downloading";  // "finished" below completes it like any other
                row->dest_path = final_path;
                row->filename = std::filesystem::path(final_path).filename().string();
                it.state = dl_pause::step(it.state, dl_pause::Event::Joined);
            } else {
                row->status = dl_pause::kNotJoined;
                it.state = dl_pause::step(it.state, dl_pause::Event::NotJoined);
                remove_files(it);
            }
            if (host_.live) host_.live->erase(id);
            save();
        }
        g_signal_emit_by_name(dl, "finished");  // now the row, the message and the notification are those of any download
        g_object_unref(dl);
    }

    // ==================== KEPT FOR A RESTART ====================
    static std::filesystem::path store_file(const std::string& root) { return std::filesystem::path(root) / "downloads-paused.tsv"; }
    static std::filesystem::path mark_file(const std::string& root) { return std::filesystem::path(root) / "downloads-paused.cleared"; }

    // What the state file says about an item's part (download_resume_state.hpp); nullptr: there is no part to record.
    static const char* line_status(const Item& it) {
        using dl_pause::Phase;
        const Phase p = it.state.phase;
        if (it.part.empty() || p == Phase::Dead || p == Phase::Done || p == Phase::Cancelled) return nullptr;
        if (it.private_ || it.tor_whole) return "private";
        if (p == Phase::Pausing || p == Phase::Paused) return "paused";
        if (p == Phase::Breaking || p == Phase::Stopped) return it.state.part ? "stopped" : nullptr;
        if (p == Phase::Joining) return it.all_there ? "joining" : "continued";
        return p == Phase::Running && !it.continued ? "running" : "continued";
    }

    // The window closes: only what is paused or stopped, and what is being put together, stays. A running one stops.
    static bool kept_when_closing(const Item& it) {
        using dl_pause::Phase;
        const Phase p = it.state.phase;
        if (it.private_ || it.tor_whole) return false;
        if (p == Phase::Joining) return true;
        return (p == Phase::Pausing || p == Phase::Paused || p == Phase::Breaking || p == Phase::Stopped) && it.state.part;
    }

    void save() {
        if (host_.data_root.empty() || shut_) return;
        const long long self = platform::current_pid();
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        std::vector<dl_pause::Saved> mine;
        bool holding = false;
        for (const auto& [id, it] : items_) {
            const char* status = line_status(it);
            if (!status) continue;
            holding = true;
            const std::string word = status;
            // A part that another window deleted is not recorded again.
            if ((word == "paused" || word == "stopped") && !name_taken(it.part)) continue;
            if (word == "private") mine.push_back({self, 0, word, 0, 0, "", "", "", it.part});
            else
                mine.push_back({self, it.when ? it.when : now, word, it.have, it.total, it.validator,
                                download_log::clean_address(it.url), it.target, it.part});
        }
        if (holding && !timer_) {
            timer_ = g_timeout_add(
                2000,
                +[](gpointer p) -> gboolean {
                    if (!app_alive_flag()->load()) return 0;
                    auto* self_ = static_cast<DownloadResume*>(p);
                    self_->follow();
                    if (!self_->items_.empty()) return 1;
                    self_->timer_ = 0;
                    return 0;
                },
                this);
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

    // The lines of windows that are gone: what can be continued is taken over, the rest is cleaned up. Only files the
    // lines name are touched. Parts older than 30 days are removed.
    void load() {
        if (host_.data_root.empty()) return;
        const long long self = platform::current_pid();
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        std::vector<dl_pause::Saved> mine;
        {
            std::error_code ec;
            const std::filesystem::path file = store_file(host_.data_root);
            if (!std::filesystem::exists(file, ec)) return;
            const platform::FolderLock lock(host_.data_root);
            if (lock.busy()) return;  // they come back at the next start
            const std::string text = download_log::read_file(file);
            std::vector<dl_pause::Saved> others;
            for (auto& s : dl_pause::parse(text)) {
                if (s.pid != self && download_log::process_alive(s.pid)) {
                    others.push_back(s);
                    continue;
                }
                const bool whole = s.status != "private" && size_of(s.part) == s.total;
                if (s.status == "private" || (!whole && (s.status == "running" || dl_pause::too_old(s.when, now)))) {
                    clean_up(s);
                    continue;
                }
                s.pid = self;
                mine.push_back(s);
            }
            std::vector<dl_pause::Saved> all = mine;
            all.insert(all.end(), others.begin(), others.end());
            if (!all.empty()) platform::write_private_file(file, dl_pause::serialize(all), true);
            else if (!text.empty()) std::filesystem::remove(file, ec);  // an unreadable file is left alone
        }
        for (const auto& s : mine) adopt(s);
        save();
    }

    // The row of a line: the remembered one of that target, else a new one.
    DownloadItemInfo& row_for(const dl_pause::Saved& s) {
        for (auto at = host_.rows->rbegin(); at != host_.rows->rend(); ++at)
            if (!items_.count(at->id) && at->dest_path == s.target && at->status != "completed" && download_log::clean_address(at->url) == s.url)
                return *at;
        DownloadItemInfo added;
        added.id = (*host_.next_id)++;
        added.url = s.url;
        added.dest_path = s.target;
        added.filename = std::filesystem::path(s.target).filename().string();
        host_.rows->push_back(added);
        return host_.rows->back();
    }

    // One step of a crash is left behind at most: the whole file, or a part that can go on. Nothing finished is cut.
    void adopt(const dl_pause::Saved& s) {
        if (!host_.rows || !host_.next_id) return;
        const std::string rest = dl_pause::rest_name(s.part);
        remove_one(rest);
        remove_one(rest + ".wkdownload");
        remove_one(dl_pause::keep_name(s.part));
        std::error_code ec;
        const uint64_t size = std::filesystem::file_size(s.part, ec);
        const bool lost = static_cast<bool>(ec);
        if (lost && size_of(s.target) == s.total) {  // it has its name already
            if (s.status == "joining") finished_row(row_for(s), s.target, s.total);
            return;
        }
        DownloadItemInfo& row = row_for(s);
        if (lost) {
            row.status = dl_pause::kGone;
            return;
        }
        if (size == s.total) {  // all bytes are there: it only needs its name
            const std::string final_path = name_whole(s.part, s.target);
            if (final_path.empty()) row.status = dl_pause::kNotJoined;
            else finished_row(row, final_path, s.total);
            return;
        }
        Item it;
        it.state = {s.status == "stopped" ? dl_pause::Phase::Stopped : dl_pause::Phase::Paused, true};
        it.url = s.url;
        it.validator = s.validator;
        it.target = s.target;
        it.part = s.part;
        it.total = s.total;
        it.have = s.have;
        it.ranges = true;
        it.when = s.when;
        settle(it, size);  // the browser ended while appending
        row.status = s.status == "stopped" ? "stopped" : "paused";
        row.bytes = it.have;
        row.progress = static_cast<double>(it.have) / static_cast<double>(it.total);
        const uint64_t id = row.id;
        items_[id] = std::move(it);
        keep_live(id);
    }

public:
    ~DownloadResume() {
        if (timer_) g_source_remove(timer_);
    }
};

}  // namespace horeyeus
