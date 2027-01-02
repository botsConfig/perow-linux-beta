#pragma once
// Decides everything of "Your devices" (by roman a. s. arco): holds what the page shows, reads the lines of the helper
// perow-sync and the messages of the page, and says what is sent, taken over and asked. Pure: no GTK, no process, no
// timer; the platform gives it functions. In doubt it changes nothing and asks again.

#include "bookmarks.hpp"
#include "passkeys.hpp"
#include "sync_model.hpp"
#include "sync_view.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::sync_driver {

struct Bookmarks {
    enum class State { Ok, Missing, Bad } state = State::Bad;
    std::vector<PageBookmark> list;
};

struct Host {
    std::function<void(const std::string&)> send;  // one JSON line to the helper, without line end
    std::function<Bookmarks()> bookmarks;
    std::function<bool(const std::vector<PageBookmark>&, const std::vector<std::string>&)> apply_bookmarks;
    std::function<void()> backup;       // keeps a copy of the bookmarks now
    std::function<std::string()> tabs;  // sync_model::tabs_json of this window
    std::function<std::map<std::string, std::string>()> settings, setting_defaults;
    std::function<void(const std::vector<std::pair<std::string, std::string>>&)> apply_settings;
    std::function<std::set<std::string>()> load_listed;  // settings sent before
    std::function<void(const std::set<std::string>&)> store_listed;
    std::function<void(bool, bool, bool, bool)> store_switches;  // bookmarks, tabs, settings, by itself
    std::function<void()> changed;                               // the view changed
    std::function<void(const std::string& text, bool look)> toast;  // look: with the button "Look"
    std::function<int64_t()> now_ms;
    std::string app;  // version
};

class Driver {
public:
    static constexpr int64_t kSyncWaitMs = 40000;
    static constexpr size_t kNameCharacters = 40;

    explicit Driver(Host host) : host_(std::move(host)) {}

    const sync_view::View& view() const { return view_; }
    sync_view::View& view() { return view_; }
    bool alive() const { return alive_; }
    bool needed() const {
        return !view_.devices.empty() || !view_.code.empty() || view_.joining || show_wanted_ || !queued_.empty();
    }

    void line(const std::string& text) {
        Json j;
        if (!passkeys::json_parse(text, j) || !j.is_object()) return;
        begin();
        const std::string event = j.get_string("event");
        if (event == "ready") on_ready(j);
        else if (event == "error") on_error(j);
        else if (!alive_) return;
        else if (event == "devices") on_devices(j);
        else if (event == "code") on_code(j);
        else if (event == "paired") on_paired(j);
        else if (event == "listed") on_listed(j);
        else if (event == "pending") on_pending(j);
        else if (event == "synced") on_synced(j);
        else return;
        host_.changed();
    }

    void action(const std::string& message) {
        begin();
        if (message == "sync-show") show();
        else if (message.rfind("sync-join:", 0) == 0) join(message.substr(10));
        else if (message == "sync-cancel") cancel();
        else if (message == "sync-now") sync_now();
        else if (message.rfind("sync-remove:", 0) == 0) remove(message.substr(12));
        else if (message.rfind("sync-name:", 0) == 0) rename(message.substr(10));
        else if (message.rfind("sync-what:", 0) == 0) what(message.substr(10));
        else if (message.rfind("sync-answer:", 0) == 0) answer(message.substr(12));
        else return;
        host_.changed();
    }

    void ended() {
        begin();
        if (!alive_ && view_.off == sync_view::Off::No) view_.off = sync_view::Off::Missing;
        reset();
        host_.changed();
    }

    void files_changed() {
        begin();
        if (alive_) {
            const int batch = ++batches_;
            if (view_.bookmarks) send_bookmarks(batch);
            if (view_.settings && settings_seen_) send_settings(batch);
            // A change that already left with the list after a take-over is still to be synced.
            if (unsynced_ && view_.by_itself) sync_all(false);
        }
        host_.changed();
    }

    // Every few seconds: the helper keeps the open tabs of this window as they are, so that a sync another device starts
    // carries them too. Goes to the helper only, and only when they changed.
    void refresh_tabs() {
        if (alive_ && view_.tabs && !view_.devices.empty() && host_.tabs() != tabs_sent_) send_tabs();
    }

    void tick() {
        begin();
        if (alive_ && view_.by_itself) sync_all(false);
        host_.changed();
    }

private:
    using Json = passkeys::Json;
    using Map = std::map<std::string, std::string>;

    static std::string quote(const std::string& text) { return passkeys::json_quote(text); }

    static size_t number(const Json& j, const char* key) {
        const double n = j.get_number(key, 0);
        return n > 0 && n < 1e12 ? static_cast<size_t>(n) : 0;
    }
    static int64_t millis(const Json& j, const char* key) {
        const double n = j.get_number(key, 0);
        return n > 0 && n < 1e15 ? static_cast<int64_t>(n) : 0;
    }
    static std::string name_of(const Json& j) { return sync_model::limited(j.get_string("name"), kNameCharacters); }

    sync_view::Device* device(const std::string& id) {
        for (auto& d : view_.devices)
            if (d.id == id) return &d;
        return nullptr;
    }

    // Every call starts here: the time, and devices that did not answer.
    void begin() {
        view_.now_ms = host_.now_ms();
        std::vector<std::string> late;
        for (const auto& w : waiting_)
            if (view_.now_ms - w.second >= kSyncWaitMs) late.push_back(w.first);
        for (const auto& id : late) {
            if (auto* d = device(id)) d->error = "not-found";
            again_.erase(id);
            answered(id);
        }
    }

    // What belongs to one run of the helper.
    void reset() {
        alive_ = show_wanted_ = settings_seen_ = listed_once_ = unsynced_ = report_ = any_ok_ = false;
        first_sync_ = sync_after_take_ = tabs_leaving_ = false;
        listed_.clear();
        tabs_sent_.clear();
        lists_.clear();
        queued_.clear();
        waiting_.clear();
        again_.clear();
        held_.clear();
        agreed_.clear();
        view_.syncing = view_.joining = view_.ask = view_.many = false;
        view_.code.clear();
        view_.addresses.clear();
        view_.code_until_ms = 0;
    }

    // ---- what is sent ----

    void send_set() {
        std::string kinds;
        auto add = [&kinds](const char* k) { kinds += (kinds.empty() ? "" : ",") + quote(k); };
        if (view_.bookmarks) add("bookmark");
        if (view_.tabs || tabs_leaving_) add("tabs");
        if (view_.settings) add("setting");
        host_.send("{\"cmd\":\"set\",\"kinds\":[" + kinds + "],\"app\":" + quote(host_.app) + "}");
    }

    static Map listing(const std::vector<PageBookmark>& list) {
        Map out;
        for (const auto& b : list)
            if (sync_model::web_address(b.url)) out.emplace(b.url, sync_model::bookmark_data(b));
        return out;
    }

    // The list as it is here. A missing file is an empty one only as long as nothing was listed.
    bool read_bookmarks(Bookmarks& out) {
        out = host_.bookmarks();
        if (out.state == Bookmarks::State::Ok) return true;
        if (out.state != Bookmarks::State::Missing || listed_once_) return false;
        out.list.clear();
        return true;
    }

    // batch: the number of the files_changed() that asked for it, 0 otherwise.
    void send_list(const char* kind, const std::string& items, int batch) {
        lists_.push_back({kind, batch});
        host_.send("{\"cmd\":\"list\",\"kind\":\"" + std::string(kind) + "\",\"items\":" + items + "}");
    }

    void send_bookmarks(int batch, bool only_new = false) {
        const Bookmarks b = host_.bookmarks();
        if (b.state != Bookmarks::State::Ok) return;
        Map map = listing(b.list);
        if (only_new && listed_once_ && map == listed_) return;
        listed_ = std::move(map);
        listed_once_ = true;
        send_list("bookmark", sync_model::bookmark_items(b.list), batch);
    }

    void send_settings(int batch, bool only_new = false) {
        std::set<std::string> now;
        const std::string items = sync_model::setting_items(host_.settings(), host_.setting_defaults(),
                                                            host_.load_listed(), now);
        host_.store_listed(now);
        if (only_new && items == settings_sent_) return;
        settings_sent_ = items;
        send_list("setting", items, batch);
    }

    void send_tabs() {
        if (!view_.tabs && !tabs_leaving_) return;
        lists_.push_back({"tabs", 0});
        tabs_sent_ = view_.tabs ? host_.tabs() : std::string("[]");
        host_.send("{\"cmd\":\"tabs\",\"tabs\":" + tabs_sent_ + "}");
    }

    void send_changes() {
        send_tabs();
        if (view_.bookmarks) send_bookmarks(0, true);
        if (view_.settings && settings_seen_) send_settings(0, true);
    }

    void send_pending(const char* kind) { host_.send(std::string("{\"cmd\":\"pending\",\"kind\":\"") + kind + "\"}"); }

    // ---- syncing ----

    void sync(const std::vector<std::string>& ids, bool report) {
        if (!alive_ || ids.empty()) return;
        unsynced_ = false;
        if (report && !report_) {  // the numbers count from here on
            report_ = true;
            any_ok_ = view_.done = false;
            view_.done_in = view_.done_out = 0;
        }
        std::vector<std::string> free;
        for (const auto& id : ids) {
            if (waiting_.count(id)) again_.insert(id);
            else free.push_back(id);
        }
        if (free.empty()) return;
        send_changes();
        for (const auto& id : free) {
            waiting_[id] = view_.now_ms;
            if (auto* d = device(id)) d->error.clear();
        }
        view_.syncing = true;
        if (free.size() == view_.devices.size() && free.size() > 1) host_.send("{\"cmd\":\"sync\"}");
        else
            for (const auto& id : free) host_.send("{\"cmd\":\"sync\",\"id\":" + quote(id) + "}");
    }

    void sync_all(bool report) {
        std::vector<std::string> ids;
        for (const auto& d : view_.devices) ids.push_back(d.id);
        sync(ids, report);
    }

    void answered(const std::string& id) {
        if (!waiting_.erase(id)) return;
        if (again_.erase(id)) {
            sync({id}, false);
            return;
        }
        if (!waiting_.empty()) return;
        view_.syncing = false;
        if (report_ && any_ok_) view_.done = true;
        report_ = false;
        if (tabs_leaving_) {  // the others have the empty list now
            tabs_leaving_ = false;
            send_set();
        }
    }

    // ---- events ----

    void on_ready(const Json& j) {
        const std::vector<std::string> queued = queued_;
        const bool wanted = show_wanted_, joining = view_.joining;
        reset();
        show_wanted_ = wanted;
        view_.joining = joining;
        alive_ = true;
        if (view_.off == sync_view::Off::Elsewhere || view_.off == sync_view::Off::Missing) view_.off = sync_view::Off::No;
        view_.self_name = name_of(j);
        view_.self_platform = j.get_string("platform");
        send_set();
        for (const auto& command : queued) host_.send(command);
        // Settings are listed only after what another device sent was taken over.
        if (view_.bookmarks) send_bookmarks(0);
        send_tabs();
        if (view_.bookmarks) send_pending("bookmark");
        if (view_.settings) send_pending("setting");
        if (view_.tabs) send_pending("tabs");
        first_sync_ = true;  // sent once the devices are known
    }

    void first_sync() {
        if (!first_sync_ || view_.devices.empty() || (view_.settings && !settings_seen_)) return;
        first_sync_ = false;
        if (view_.by_itself) sync_all(false);
    }

    void on_devices(const Json& j) {
        if (const Json* self = j.find("self"); self && self->is_object()) {
            view_.self_name = name_of(*self);
            view_.self_platform = self->get_string("platform");
        }
        const Json* list = j.find("devices");
        if (!list || !list->is_array()) return;
        std::vector<sync_view::Device> next;
        for (const Json& e : list->items) {
            sync_view::Device d;
            d.id = e.get_string("id");
            if (d.id.empty()) continue;
            d.name = name_of(e);
            d.platform = e.get_string("platform");
            d.synced_ms = millis(e, "synced");
            if (const auto* old = device(d.id)) d.error = old->error;
            if (view_.ask && view_.ask_id == d.id && !e.get_bool("ask")) view_.ask = false;
            next.push_back(std::move(d));
        }
        view_.devices = std::move(next);
        if (view_.ask && !device(view_.ask_id)) view_.ask = false;
        auto& others = view_.others;
        others.erase(std::remove_if(others.begin(), others.end(),
                                    [this](const sync_view::OtherTabs& o) { return !device(o.id); }),
                     others.end());
        for (auto& o : others) {
            o.name = device(o.id)->name;
            o.time_ms = std::max(o.time_ms, device(o.id)->synced_ms);  // unchanged tabs are as new as the last sync
        }
        std::vector<std::string> gone;
        for (const auto& w : waiting_)
            if (!device(w.first)) gone.push_back(w.first);
        for (const auto& id : gone) {
            again_.erase(id);
            answered(id);
        }
        first_sync();
    }

    void on_code(const Json& j) {
        if (!show_wanted_) return;  // cancelled meanwhile
        view_.code = j.get_string("code");
        view_.code_until_ms = view_.now_ms + static_cast<int64_t>(number(j, "seconds")) * 1000;
        view_.addresses.clear();
        if (const Json* a = j.find("addresses"); a && a->is_array())
            for (const Json& e : a->items)
                if (e.is_string()) view_.addresses.push_back(sync_model::limited(e.string, 100));
        view_.show_error.clear();
    }

    void end_pairing() {
        view_.code.clear();
        view_.addresses.clear();
        view_.code_until_ms = 0;
        view_.joining = false;
        show_wanted_ = false;
    }

    void on_paired(const Json& j) {
        const std::string id = j.get_string("id");
        if (id.empty()) return;
        end_pairing();
        view_.show_error.clear();
        view_.join_error.clear();
        host_.toast("Connected with \xe2\x80\x9c" + name_of(j) + "\xe2\x80\x9d.", false);
        sync({id}, true);
    }

    void on_listed(const Json& j) {
        if (lists_.empty()) return;
        const int batch = lists_.front().second;
        lists_.erase(lists_.begin());
        const bool something = number(j, "added") || number(j, "changed") || number(j, "deleted");
        if (something && batch && batch != synced_batch_ && view_.by_itself) {
            synced_batch_ = batch;
            sync_all(false);
        }
    }

    void on_pending(const Json& j) {
        const std::string kind = j.get_string("kind");
        const Json* records = j.find("records");
        if (!records || !records->is_array()) return;
        if (kind == "bookmark" && view_.bookmarks) take_bookmarks(*records);
        else if (kind == "setting" && view_.settings) take_settings(*records);
        else if (kind == "tabs" && view_.tabs) take_tabs(*records);
    }

    void take_bookmarks(const Json& records) {
        Bookmarks here;
        if (!read_bookmarks(here)) return;
        const Map now = listing(here.list);
        const bool local_change = listed_once_ && now != listed_;
        sync_model::Changes changes = sync_model::take_bookmarks(records, here.list, listed_);

        // What the user agreed to goes; the rest is counted again.
        std::vector<std::string> gone, rest;
        for (const auto& url : changes.gone) (agreed_.count(url) ? gone : rest).push_back(url);
        agreed_.clear();
        const bool hold = !rest.empty() && (view_.many || sync_model::too_many(rest.size(), now.size()));
        if (hold) {
            const bool asked = view_.many;
            held_ = rest;
            view_.many = true;
            view_.many_count = rest.size();
            view_.many_id.clear();
            for (const Json& r : records.items)
                if (r.get_string("id") == rest.front()) view_.many_id = r.get_string("device");
            const auto* d = device(view_.many_id);
            view_.many_name = d ? d->name : "Another device";
            if (!asked) host_.toast(view_.many_name + " deleted many bookmarks.", true);
        } else {
            gone.insert(gone.end(), rest.begin(), rest.end());
            held_.clear();
            view_.many = false;
        }

        if ((!changes.put.empty() || !gone.empty()) && host_.apply_bookmarks(changes.put, gone)) {
            if (local_change) unsynced_ = true;
            send_bookmarks(0);
        }
        if (sync_after_take_) {
            sync_after_take_ = false;
            sync_all(false);
        }
    }

    void take_settings(const Json& records) {
        const bool first = !settings_seen_;
        settings_seen_ = true;
        const Map now = host_.settings();
        std::vector<std::pair<std::string, std::string>> take;
        for (auto& kv : sync_model::take_settings(records)) {
            const auto it = now.find(kv.first);
            if (it == now.end() || it->second != kv.second) take.push_back(std::move(kv));
        }
        if (!take.empty()) host_.apply_settings(take);
        if (first || !take.empty()) send_settings(0);
        first_sync();
    }

    void take_tabs(const Json& records) {
        std::vector<sync_view::OtherTabs> next;
        for (const Json& r : records.items) {
            const auto* d = device(r.get_string("id"));
            if (!d || r.get_bool("deleted")) continue;
            sync_view::OtherTabs tabs = sync_model::tabs_from(r);
            tabs.id = d->id;
            tabs.name = d->name;
            tabs.time_ms = std::max(tabs.time_ms ? tabs.time_ms : millis(r, "time"), d->synced_ms);
            next.push_back(std::move(tabs));
        }
        std::stable_sort(next.begin(), next.end(),
                         [](const sync_view::OtherTabs& a, const sync_view::OtherTabs& b) { return a.time_ms > b.time_ms; });
        view_.others = std::move(next);
    }

    void on_synced(const Json& j) {
        const std::string id = j.get_string("id");
        auto* d = device(id);
        if (!d) return;
        d->error.clear();
        const bool ask = j.get_bool("ask");
        const size_t in = number(j, "in"), out = number(j, "out");
        if (!ask && view_.ask && view_.ask_id == id) view_.ask = false;
        if (ask && view_.bookmarks && !view_.ask) {
            Bookmarks here;
            if (read_bookmarks(here)) {
                view_.ask = true;
                view_.ask_id = id;
                view_.ask_name = d->name;
                view_.ask_here = listing(here.list).size();
                view_.ask_there = number(j, "bookmarks");
            }
        }
        if (waiting_.count(id)) {
            // Before the question is answered nothing was compared.
            if (!ask) any_ok_ = true;
            view_.done_in += in;
            view_.done_out += out;
            if (report_ && in)
                host_.toast(std::to_string(in) + (in == 1 ? " bookmark" : " bookmarks") + " came from \xe2\x80\x9c" +
                                d->name + "\xe2\x80\x9d.",
                            false);
        }
        answered(id);
    }

    void on_error(const Json& j) {
        const std::string cmd = j.get_string("cmd"), code = j.get_string("code"), id = j.get_string("id");
        if (!alive_) {
            if (cmd.empty()) {
                view_.off = code == "busy" ? sync_view::Off::Elsewhere : sync_view::Off::Missing;
                reset();
            }
            return;
        }
        if (cmd == "pair-show") {
            view_.code.clear();
            view_.addresses.clear();
            view_.code_until_ms = 0;
            show_wanted_ = false;
            view_.show_error = code;
        } else if (cmd == "pair-join") {
            view_.joining = false;
            view_.join_error = code;
        } else if (cmd == "sync") {
            if (!id.empty()) {
                if (auto* d = device(id)) d->error = code;
                again_.erase(id);
                answered(id);
            } else {
                again_.clear();
                std::vector<std::string> all;
                for (const auto& w : waiting_) all.push_back(w.first);
                for (const auto& each : all) {
                    if (auto* d = device(each)) d->error = code;
                    answered(each);
                }
            }
        } else if (cmd == "forget") {
            view_.forget_failed_name = removing_;
        } else if ((cmd == "list" || cmd == "tabs") && !lists_.empty()) {
            // The helper does not have this list: nothing may pass for "sent".
            if (lists_.front().first == "bookmark") listed_.clear();
            if (lists_.front().first == "setting") settings_sent_.clear();
            lists_.erase(lists_.begin());
        }
    }

    // ---- messages of the page ----

    // Before "ready" the command waits.
    void pairing_command(const std::string& command) {
        if (alive_) {
            host_.send(command);
            return;
        }
        if (command.find("\"pair-") != std::string::npos) drop_queued_pairing();
        queued_.push_back(command);
    }

    void drop_queued_pairing() {
        queued_.erase(std::remove_if(queued_.begin(), queued_.end(),
                                     [](const std::string& c) { return c.find("{\"cmd\":\"pair-") == 0; }),
                      queued_.end());
    }

    void show() {
        if (view_.joining) cancel();
        view_.show_error.clear();
        view_.join_error.clear();
        show_wanted_ = true;
        pairing_command("{\"cmd\":\"pair-show\"}");
    }

    void join(const std::string& argument) {
        Json j;
        if (!passkeys::json_parse(argument, j, 4) || !j.is_object()) return;
        const std::string code = sync_model::limited(j.get_string("code"), 40);
        const std::string address = sync_model::limited(j.get_string("address"), 100);
        if (code.empty() || view_.joining) return;
        if (show_wanted_ || !view_.code.empty()) cancel();
        view_.show_error.clear();
        view_.join_error.clear();
        view_.joining = true;
        pairing_command("{\"cmd\":\"pair-join\",\"code\":" + quote(code) +
                        (address.empty() ? std::string() : ",\"address\":" + quote(address)) + "}");
    }

    void cancel() {
        drop_queued_pairing();
        end_pairing();
        if (alive_) host_.send("{\"cmd\":\"pair-cancel\"}");
    }

    void sync_now() {
        if (!view_.syncing) sync_all(true);
    }

    void remove(const std::string& id) {
        const auto* d = device(id);
        if (!alive_ || !d) return;
        removing_ = d->name;
        view_.forget_failed_name.clear();
        host_.send("{\"cmd\":\"forget\",\"id\":" + quote(d->id) + "}");
    }

    void rename(const std::string& argument) {
        Json j;
        if (!passkeys::json_parse(argument, j, 4) || !j.is_object()) return;
        const Json *id = j.find("id"), *name = j.find("name");
        if (!id || !id->is_string() || !name || !name->is_string()) return;
        const std::string text = sync_model::limited(name->string, kNameCharacters);
        if (id->string.empty()) {
            if (!text.empty()) pairing_command("{\"cmd\":\"name\",\"name\":" + quote(text) + "}");
        } else if (alive_ && device(id->string)) {
            host_.send("{\"cmd\":\"name\",\"id\":" + quote(id->string) + ",\"name\":" + quote(text) + "}");
        }
    }

    void store() { host_.store_switches(view_.bookmarks, view_.tabs, view_.settings, view_.by_itself); }

    void drop_questions() {
        view_.ask = view_.many = sync_after_take_ = false;
        held_.clear();
        agreed_.clear();
    }

    void what(const std::string& argument) {
        const size_t eq = argument.find('=');
        if (eq == std::string::npos) return;
        const std::string key = argument.substr(0, eq), value = argument.substr(eq + 1);
        if (value != "0" && value != "1") return;
        bool* flag = key == "bookmarks" ? &view_.bookmarks
                     : key == "tabs"    ? &view_.tabs
                     : key == "settings" ? &view_.settings
                     : key == "auto"    ? &view_.by_itself
                                        : nullptr;
        const bool on = value == "1";
        if (!flag || *flag == on) return;
        *flag = on;
        store();
        if (key == "tabs") {
            tabs_leaving_ = !on && alive_ && !view_.devices.empty();
            if (!on) view_.others.clear();
        }
        if (key == "bookmarks" && !on) drop_questions();
        if (key == "settings") settings_seen_ = false;
        if (!alive_) return;
        if (key == "auto") {
            if (on) sync_all(false);
            return;
        }
        if (key == "tabs" && !on) {
            if (tabs_leaving_) sync_all(false);  // "set" follows when it ended
            else send_set();
            return;
        }
        send_set();
        if (!on) return;
        if (key == "bookmarks") {
            send_bookmarks(0);
            send_pending("bookmark");
        } else if (key == "settings") {
            send_pending("setting");
        } else {
            send_pending("tabs");
        }
        sync_all(false);
    }

    void answer(const std::string& which) {
        if (!alive_) return;
        if (which == "later" && view_.ask) {
            view_.bookmarks = false;
            drop_questions();
            store();
            send_set();
            return;
        }
        const bool bring = which == "bring" && view_.ask;
        const bool remove = which == "delete" && view_.many;
        const bool keep = which == "keep" && view_.many;
        if (!bring && !remove && !keep) return;
        Bookmarks here;
        if (!read_bookmarks(here)) return;  // the question stays
        if (bring) {
            if (!device(view_.ask_id)) return;
            host_.backup();
            view_.ask = false;
            host_.send("{\"cmd\":\"bring\",\"id\":" + quote(view_.ask_id) + "}");
            sync({view_.ask_id}, true);
        } else if (remove) {
            host_.backup();
            view_.many = false;
            agreed_ = std::set<std::string>(held_.begin(), held_.end());
            held_.clear();
            sync_after_take_ = true;
            send_pending("bookmark");
        } else {
            const std::set<std::string> held(held_.begin(), held_.end());
            std::vector<PageBookmark> kept;
            for (const auto& b : here.list)
                if (held.count(b.url)) kept.push_back(b);
            view_.many = false;
            held_.clear();
            host_.send("{\"cmd\":\"restore\",\"kind\":\"bookmark\",\"items\":" + sync_model::bookmark_items(kept) + "}");
            send_bookmarks(0);
            sync_all(false);
        }
    }

    Host host_;
    sync_view::View view_;

    bool alive_ = false;
    bool show_wanted_ = false;      // a code was asked for
    bool settings_seen_ = false;    // "pending" of the settings was answered
    bool listed_once_ = false;      // bookmarks were listed in this run
    bool unsynced_ = false;         // a change of ours left with a list after a take-over
    bool first_sync_ = false;
    bool report_ = false, any_ok_ = false;
    bool sync_after_take_ = false;  // "Delete here too"
    bool tabs_leaving_ = false;     // the empty tab list is on its way

    Map listed_;  // address -> data, as last sent
    std::string settings_sent_, tabs_sent_, removing_;
    std::vector<std::pair<std::string, int>> lists_;  // lists not yet answered: kind, batch
    int batches_ = 0, synced_batch_ = 0;
    std::vector<std::string> queued_, held_;
    std::set<std::string> agreed_, again_;
    std::map<std::string, int64_t> waiting_;  // device -> since when
};

}  // namespace horeyeus::sync_driver
