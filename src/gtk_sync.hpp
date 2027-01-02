#pragma once
// "Your devices" on Linux (by roman a. s. arco): runs the helper perow-sync for sync_driver.hpp, which decides
// everything. One window of a profile runs it. With Tor for the whole browser there is no helper at all. Nothing here
// blocks the window. Included by browser_ui.cpp only, after the other gtk_ headers.

#include "app_alive.hpp"
#include "app_window.hpp"
#include "bookmark_backups.hpp"
#include "browser_ui.hpp"
#include "changed_settings.hpp"
#include "gtk_committed_uri.hpp"
#include "gtk_settings_follow.hpp"
#include "gtk_webkit_abi.hpp"
#include "sync_driver.hpp"
#include "sync_page.hpp"
#include "ui_i18n.hpp"
#include "updater.hpp"

#include <dlfcn.h>
#include <sys/stat.h>

#include <chrono>
#include <csignal>
#include <ctime>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Not in gtk_webkit_abi.hpp: the helper is read in pieces, so that a line has a longest length.
extern "C" {
void g_input_stream_read_bytes_async(GInputStream* stream, gsize count, int io_priority, GCancellable* cancellable,
                                     GAsyncReadyCallback callback, gpointer user_data);
GBytes* g_input_stream_read_bytes_finish(GInputStream* stream, GAsyncResult* result, GError** error);
const void* g_bytes_get_data(GBytes* bytes, gsize* size);
}

namespace horeyeus::gtk_sync {

// What the window lends.
struct Host {
    BrowserApp* app = nullptr;
    UserConfig* config = nullptr;
    BookmarkManager* bookmarks = nullptr;
    std::function<std::vector<BrowserTab*>()> tabs;
    std::function<void()> bookmarks_changed;
    std::function<void()> open_page;  // perow://devices/ in a new tab
};

namespace detail {

inline constexpr size_t kMaxLineBytes = 64u * 1024 * 1024;
inline constexpr gsize kReadBytes = 65536;

struct Session {
    GSubprocess* process = nullptr;
    GOutputStream* input = nullptr;
    GInputStream* output = nullptr;  // owned by the process
    std::string buffer;
    std::deque<std::string> pending;
    bool writing = false, closing = false, stopped = false;

    ~Session() {
        if (process) g_object_unref(process);
    }
};
using SessionPtr = std::shared_ptr<Session>;

struct State {
    Host host;
    std::unique_ptr<sync_driver::Driver> driver;
    SessionPtr session;
    void* data_monitor = nullptr;
    void* sync_monitor = nullptr;
    guint redraw = 0, idle_stop = 0, files = 0, late = 0, ticker = 0, retry = 0, take = 0, fresh_tabs = 0;
    bool stopped = false;
    bool page_wants = false;   // sync-show, sync-join, sync-name or "Use it here"
    bool following = false;    // the switches are being read from the config: nothing is stored back
    int64_t no_retry_until = 0, take_until = 0;
    unsigned wants = 0;        // counter of "Use it here" of this window
    std::string want_seen;     // sync/want as last read
    std::string bookmarks_stamp, config_stamp;
};

inline State* g_state = nullptr;

inline bool alive() {
    return g_state && !g_state->stopped && app_alive_flag() && app_alive_flag()->load();
}

inline int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

inline std::filesystem::path sync_dir() { return std::filesystem::path(UserConfig::data_root_dir()) / "sync"; }

inline std::filesystem::path bookmarks_file() {
    return std::filesystem::path(g_state->host.bookmarks->storage_dir()) / "bookmarks.tsv";
}

inline std::string text_of(const std::filesystem::path& file) {
    std::string out;
    if (bookmark_backups::read_file(file, out) != bookmark_backups::Read::Ok) out.clear();
    return out;
}

inline std::string stamp_of(const std::filesystem::path& file) {
    struct stat st {};
    if (::stat(file.c_str(), &st) != 0) return {};
    return std::to_string(st.st_ino) + ":" + std::to_string(st.st_size) + ":" + std::to_string(st.st_mtim.tv_sec) + "." +
           std::to_string(st.st_mtim.tv_nsec);
}

inline bool has_device() {
    passkeys::Json j;
    if (!passkeys::json_parse(text_of(sync_dir() / "devices.json"), j) || !j.is_object()) return false;
    const passkeys::Json* list = j.find("devices");
    return list && list->is_array() && !list->items.empty();
}

// Why this window may not sync at all, or No.
inline sync_view::Off forbidden() {
    if (app_window::active()) return sync_view::Off::AppWindow;
    if (g_state->host.config->tor_whole_browser) return sync_view::Off::Tor;
    return sync_view::Off::No;
}

inline void refresh_off() {
    sync_view::Off& off = g_state->driver->view().off;
    const sync_view::Off no = forbidden();
    if (no != sync_view::Off::No) off = no;
    else if (off == sync_view::Off::Tor || off == sync_view::Off::AppWindow) off = sync_view::Off::No;
}

inline bool wanted() {
    return forbidden() == sync_view::Off::No && (g_state->page_wants || has_device());
}

inline void changed();
inline void ensure();

inline void remove_timer(guint& timer) {
    if (timer) g_source_remove(timer);
    timer = 0;
}

// ==================== THE PROCESS ====================
// now = killed at once (Tor, the window goes away). Otherwise EOF first, so that it can store what it has.
inline void end_process(const SessionPtr& s, bool now);

inline void pump(const SessionPtr& s) {
    if (s->writing || !s->input) return;
    if (s->pending.empty()) {
        if (s->closing) {
            g_output_stream_close(s->input, nullptr, nullptr);
            s->input = nullptr;
        }
        return;
    }
    s->writing = true;
    g_output_stream_write_all_async(s->input, s->pending.front().data(), s->pending.front().size(), 0, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer data) {
            std::unique_ptr<SessionPtr> held(static_cast<SessionPtr*>(data));
            const SessionPtr s = *held;
            gsize written = 0;
            const bool ok = g_output_stream_write_all_finish(reinterpret_cast<GOutputStream*>(source), result, &written, nullptr);
            s->writing = false;
            s->pending.pop_front();
            if (!ok) s->pending.clear();
            pump(s);
        },
        new SessionPtr(s));
}

inline void end_process(const SessionPtr& s, bool now) {
    s->stopped = true;
    if (now) {
        g_subprocess_force_exit(s->process);
        return;
    }
    s->closing = true;
    pump(s);
    g_timeout_add(3000, +[](gpointer data) -> gboolean {
        std::unique_ptr<SessionPtr> held(static_cast<SessionPtr*>(data));
        g_subprocess_force_exit((*held)->process);
        return 0;
    }, new SessionPtr(s));
}

// Ends the helper of this window and tells the driver. Why it is off stays as it was.
inline void close(bool now) {
    State& st = *g_state;
    if (!st.session) return;
    end_process(st.session, now);
    st.session.reset();
    remove_timer(st.idle_stop);
    const sync_view::Off off = st.driver->view().off;
    st.driver->view().off = off == sync_view::Off::No ? sync_view::Off::Elsewhere : off;  // not "Missing"
    st.driver->ended();
    st.driver->view().off = off;
}

// The helper ended by itself, or wrote a line that is too long.
inline void lost(const SessionPtr& s) {
    if (!alive() || s->stopped || g_state->session != s) return;
    end_process(s, true);
    g_state->session.reset();
    g_state->driver->ended();
}

inline void read(const SessionPtr& s) {
    g_input_stream_read_bytes_async(s->output, kReadBytes, 0, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer data) {
            std::unique_ptr<SessionPtr> held(static_cast<SessionPtr*>(data));
            const SessionPtr s = *held;
            GBytes* bytes = g_input_stream_read_bytes_finish(reinterpret_cast<GInputStream*>(source), result, nullptr);
            gsize size = 0;
            const char* chunk = bytes ? static_cast<const char*>(g_bytes_get_data(bytes, &size)) : nullptr;
            if (!alive() || s->stopped || !size) {
                if (bytes) g_bytes_unref(bytes);
                lost(s);
                return;
            }
            size_t scanned = s->buffer.size(), start = 0;
            s->buffer.append(chunk, size);
            g_bytes_unref(bytes);
            for (size_t end; !s->stopped && (end = s->buffer.find('\n', scanned)) != std::string::npos; scanned = start = end + 1) {
                if (forbidden() != sync_view::Off::No) {
                    close(true);
                    changed();
                    return;
                }
                g_state->driver->line(s->buffer.substr(start, end - start));
            }
            if (s->stopped) return;
            s->buffer.erase(0, start);
            if (s->buffer.size() > kMaxLineBytes) {
                lost(s);
                return;
            }
            read(s);
        },
        new SessionPtr(s));
}

inline void send(const std::string& line) {
    State& st = *g_state;
    if (!st.session || forbidden() != sync_view::Off::No) return;
    st.session->pending.push_back(line + "\n");
    pump(st.session);
}

// ==================== FILES ====================
inline void* watch(const std::filesystem::path& folder, GCallback on_change) {
    using MonitorFn = void* (*)(GFile*, int, GCancellable*, GError**);
    static const auto monitor_of = reinterpret_cast<MonitorFn>(dlsym(RTLD_DEFAULT, "g_file_monitor_directory"));
    if (!monitor_of) return nullptr;
    GFile* file = g_file_new_for_path(folder.c_str());
    void* monitor = monitor_of(file, 0, nullptr, nullptr);
    g_object_unref(file);
    if (monitor) g_signal_connect_data(monitor, "changed", on_change, nullptr, nullptr, 0);
    return monitor;
}

// The bookmarks or the settings are another file than before: 10 seconds later they are listed.
inline void data_changed() {
    if (!alive()) return;
    State& st = *g_state;
    if (st.session && forbidden() != sync_view::Off::No) {  // Tor came in with a config that was read or imported
        close(true);
        changed();
    }
    const std::string bookmarks = stamp_of(bookmarks_file()), config = stamp_of(st.host.config->config_path());
    if (bookmarks == st.bookmarks_stamp && config == st.config_stamp) return;
    st.bookmarks_stamp = bookmarks;
    st.config_stamp = config;
    if (!st.session || st.files) return;
    st.files = g_timeout_add(10000, +[](gpointer) -> gboolean {
        if (!alive()) return 0;
        g_state->files = 0;
        if (g_state->session) g_state->driver->files_changed();
        return 0;
    }, nullptr);
}

// Another window asks for the sync: this one lets go.
inline void want_changed() {
    if (!alive()) return;
    State& st = *g_state;
    const std::string want = text_of(sync_dir() / "want");
    if (want.empty() || want == st.want_seen) return;
    st.want_seen = want;
    if (!st.session || want.rfind(std::to_string(platform::current_pid()) + " ", 0) == 0) return;
    st.page_wants = false;
    st.no_retry_until = now_ms() + 15000;
    close(false);
    st.driver->view().off = sync_view::Off::Elsewhere;
    changed();
}

// ==================== START AND RETRY ====================
inline void ensure() {
    if (!alive()) return;
    State& st = *g_state;
    refresh_off();
    if (st.session || !wanted()) return;
    const std::filesystem::path dir = sync_dir();
    const auto fail = [&st]() {
        st.driver->view().off = sync_view::Off::Missing;
        st.driver->ended();
    };
    const std::string helper = find_go_file("perow-sync");
    if (helper.empty() || !platform::ensure_private_dir(dir)) {
        fail();
        return;
    }
    // A lost bookmark list must not look like "all deleted": without its state the helper only unites.
    std::error_code ec;
    if (std::filesystem::status(bookmarks_file(), ec).type() == std::filesystem::file_type::not_found &&
        text_of(dir / "state.json").find("\"bookmark\"") != std::string::npos) {
        std::filesystem::remove(dir / "state.json", ec);
        if (ec) {
            fail();
            return;
        }
    }
    std::signal(SIGPIPE, SIG_IGN);  // a helper that died must not take the browser with it
    const std::string folder = dir.string();
    const gchar* argv[] = {helper.c_str(), folder.c_str(), nullptr};
    auto s = std::make_shared<Session>();
    s->process = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE, nullptr);
    if (!s->process) {
        fail();
        return;
    }
    s->input = g_subprocess_get_stdin_pipe(s->process);
    s->output = g_subprocess_get_stdout_pipe(s->process);
    st.session = s;
    st.want_seen = text_of(dir / "want");
    st.bookmarks_stamp = stamp_of(bookmarks_file());
    st.config_stamp = stamp_of(st.host.config->config_path());
    if (!st.sync_monitor)
        st.sync_monitor = watch(dir, reinterpret_cast<GCallback>(+[](void*, void*, void*, int, gpointer) { want_changed(); }));
    read(s);
}

// "Use it here": the window that has the sync is asked, then this one tries for at most 10 seconds.
inline void take_over() {
    State& st = *g_state;
    st.page_wants = true;
    if (!platform::ensure_private_dir(sync_dir())) return;
    bookmark_backups::write_whole(sync_dir() / "want",
                                  std::to_string(platform::current_pid()) + " " + std::to_string(++st.wants) + "\n");
    st.take_until = now_ms() + 10000;
    if (st.take) return;
    st.take = g_timeout_add(300, +[](gpointer) -> gboolean {
        if (!alive()) return 0;
        State& st = *g_state;
        if ((st.session && st.driver->alive()) || now_ms() > st.take_until) {
            st.take = 0;
            return 0;
        }
        ensure();
        return 1;
    }, nullptr);
}

// ==================== WHAT THE DRIVER ASKS FOR ====================
inline void changed() {
    if (!alive() || g_state->redraw) return;
    g_state->redraw = g_idle_add(+[](gpointer) -> gboolean {
        if (!alive()) return 0;
        State& st = *g_state;
        st.redraw = 0;
        refresh_off();
        st.driver->view().now_ms = now_ms();
        const std::string js = only_internal(sync_page::update_script(st.driver->view(), st.host.config->palette().is_light));
        for (BrowserTab* t : st.host.tabs()) {
            if (!t->web_view || t->udp || t->uri.rfind("perow://devices", 0) != 0) continue;
            webkit_web_view_evaluate_javascript(t->web_view, js.c_str(), -1, nullptr, nullptr, nullptr, nullptr, nullptr);
        }
        // A device that does not answer is noticed at the next call: make one.
        if (st.driver->view().syncing && !st.late)
            st.late = g_timeout_add(static_cast<guint>(sync_driver::Driver::kSyncWaitMs) + 1000, +[](gpointer) -> gboolean {
                if (!alive()) return 0;
                g_state->late = 0;
                g_state->driver->action("");
                changed();
                return 0;
            }, nullptr);
        if (!st.session || st.driver->needed()) {
            remove_timer(st.idle_stop);
        } else if (!st.idle_stop) {
            st.idle_stop = g_timeout_add(5000, +[](gpointer) -> gboolean {
                if (!alive()) return 0;
                State& st = *g_state;
                st.idle_stop = 0;
                if (st.session && !st.driver->needed()) {
                    st.page_wants = false;
                    close(false);
                }
                return 0;
            }, nullptr);
        }
        return 0;
    }, nullptr);
}

inline sync_driver::Host driver_host() {
    sync_driver::Host h;
    h.app = updater::kHorEyeUsVersion;
    h.now_ms = [] { return now_ms(); };
    h.send = [](const std::string& line) { send(line); };
    h.changed = [] { changed(); };
    h.bookmarks = [] {
        sync_driver::Bookmarks out;
        if (auto list = g_state->host.bookmarks->current()) {
            out.state = sync_driver::Bookmarks::State::Ok;
            out.list = std::move(*list);
        } else {
            std::error_code ec;
            if (std::filesystem::status(bookmarks_file(), ec).type() == std::filesystem::file_type::not_found)
                out.state = sync_driver::Bookmarks::State::Missing;
        }
        return out;
    };
    h.apply_bookmarks = [](const std::vector<PageBookmark>& put, const std::vector<std::string>& gone) {
        const bool ok = g_state->host.bookmarks->apply_synced(put, gone);
        g_state->host.bookmarks_changed();
        return ok;
    };
    h.backup = [] {
        const auto dir = bookmark_backups::folder(g_state->host.bookmarks->storage_dir());
        const std::string made = bookmark_backups::keep(dir, text_of(bookmarks_file()), std::time(nullptr));
        if (!made.empty()) bookmark_backups::prune(dir, bookmark_backups::kKeep, made);
    };
    h.tabs = [] {
        std::vector<sync_model::TabIn> in;
        for (BrowserTab* t : g_state->host.tabs())
            in.push_back({t->uri, t->title == "New Tab" ? std::string() : t->title, t->isolated, t->tor_enabled, t->udp != nullptr});
        return sync_model::tabs_json(in, g_state->host.config->tor_whole_browser);
    };
    h.settings = [] { return changed_settings::config_values(*g_state->host.config); };
    h.setting_defaults = [] { return changed_settings::config_values(UserConfig{}); };
    h.apply_settings = [](const std::vector<std::pair<std::string, std::string>>& taken) {
        if (taken.empty()) return;
        UserConfig& cfg = *g_state->host.config;
        std::string lines;
        std::vector<std::string> keys;
        for (const auto& [key, value] : taken) {
            lines += key + "=" + value + "\n";
            keys.push_back(key);
        }
        // a text without the mode would set the bookmarks bar from the switch alone
        lines += "bookmarks_bar_mode=" + cfg.bookmarks_bar_mode_effective() + "\n";
        cfg.import_config_text(lines);
        cfg.save();
        gtk_settings_follow::apply_keys(keys);
    };
    h.load_listed = [] {
        std::set<std::string> out;
        std::istringstream in(text_of(sync_dir() / "listed"));
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) out.insert(line);
        return out;
    };
    h.store_listed = [](const std::set<std::string>& keys) {
        std::string text;
        for (const auto& key : keys) text += key + "\n";
        if (platform::ensure_private_dir(sync_dir())) bookmark_backups::write_whole(sync_dir() / "listed", text);
    };
    h.store_switches = [](bool bookmarks, bool tabs, bool settings, bool by_itself) {
        if (g_state->following) return;
        UserConfig& cfg = *g_state->host.config;
        cfg.sync_bookmarks = bookmarks;
        cfg.sync_tabs = tabs;
        cfg.sync_settings = settings;
        cfg.sync_auto = by_itself;
        cfg.save();
    };
    h.toast = [](const std::string& text, bool look) {
        if (!alive()) return;
        BrowserApp* app = g_state->host.app;
        if (look) app->show_status_toast_action(ui_i18n::say(text), "Look", [open = g_state->host.open_page]() { open(); }, 12000);
        else app->show_status_toast(ui_i18n::say(text), 7500);
    };
    return h;
}

// The switches as the config has them. Nothing is stored back.
inline void follow_switches() {
    State& st = *g_state;
    const UserConfig& cfg = *st.host.config;
    const std::pair<const char*, bool> now[] = {{"bookmarks", cfg.sync_bookmarks}, {"tabs", cfg.sync_tabs},
                                                {"settings", cfg.sync_settings}, {"auto", cfg.sync_auto}};
    st.following = true;
    for (const auto& [key, on] : now) st.driver->action(std::string("sync-what:") + key + (on ? "=1" : "=0"));
    st.following = false;
}

}  // namespace detail

// What the page shows, as of now.
inline const sync_view::View& view() {
    static const sync_view::View none;
    if (!detail::g_state) return none;
    detail::refresh_off();
    detail::g_state->driver->view().now_ms = detail::now_ms();
    return detail::g_state->driver->view();
}

// Config or Tor changed. With Tor for the whole browser the helper is killed before this returns.
inline void follow() {
    if (!detail::alive()) return;
    detail::State& st = *detail::g_state;
    if (detail::forbidden() != sync_view::Off::No) detail::close(true);
    detail::refresh_off();
    detail::follow_switches();
    detail::ensure();
    detail::changed();
}

// A message of perow://devices/ that begins with "sync-".
inline void action(const std::string& message) {
    if (!detail::alive() || detail::forbidden() != sync_view::Off::No) return;
    detail::State& st = *detail::g_state;
    if (message == "sync-here") {
        detail::take_over();
        detail::ensure();
    } else {
        const bool wants = message == "sync-show" || message.rfind("sync-join:", 0) == 0 || message.rfind("sync-name:", 0) == 0;
        if (wants) st.page_wants = true;
        st.driver->action(message);  // before "ready" it waits
        if (wants) detail::ensure();
    }
    detail::changed();
}

// Once, after the window is made.
inline void start(Host host) {
    static detail::State state;
    state.host = std::move(host);
    state.stopped = false;
    state.driver = std::make_unique<sync_driver::Driver>(detail::driver_host());
    detail::g_state = &state;
    sync_view::View& v = state.driver->view();
    const UserConfig& cfg = *state.host.config;
    v.bookmarks = cfg.sync_bookmarks;
    v.tabs = cfg.sync_tabs;
    v.settings = cfg.sync_settings;
    v.by_itself = cfg.sync_auto;
    gtk_settings_follow::on_sync_keys = [] { follow(); };
    if (app_window::active()) {
        detail::refresh_off();
        return;
    }
    state.data_monitor = detail::watch(UserConfig::data_root_dir(),
                                       reinterpret_cast<GCallback>(+[](void*, void*, void*, int, gpointer) { detail::data_changed(); }));
    state.ticker = g_timeout_add(600000, +[](gpointer) -> gboolean {
        if (detail::alive() && detail::g_state->session && detail::g_state->driver->view().by_itself)
            detail::g_state->driver->tick();
        return 1;
    }, nullptr);
    state.fresh_tabs = g_timeout_add(20000, +[](gpointer) -> gboolean {
        if (detail::alive() && detail::g_state->session) detail::g_state->driver->refresh_tabs();
        return 1;
    }, nullptr);
    // Another window had the sync, or the helper died: try again.
    state.retry = g_timeout_add(60000, +[](gpointer) -> gboolean {
        if (detail::alive() && !detail::g_state->session && detail::now_ms() >= detail::g_state->no_retry_until &&
            detail::g_state->driver->view().off != sync_view::Off::Missing)
            detail::ensure();
        return 1;
    }, nullptr);
    detail::ensure();
}

// When the window goes away: no helper, no timer and no watch afterwards.
inline void stop() {
    detail::State* s = detail::g_state;
    if (!s) return;
    s->stopped = true;
    if (s->session) detail::end_process(s->session, true);
    s->session.reset();
    for (guint* timer : {&s->redraw, &s->idle_stop, &s->files, &s->late, &s->ticker, &s->retry, &s->take, &s->fresh_tabs}) detail::remove_timer(*timer);
    for (void** monitor : {&s->data_monitor, &s->sync_monitor}) {
        if (*monitor) g_object_unref(*monitor);
        *monitor = nullptr;
    }
    gtk_settings_follow::on_sync_keys = nullptr;
}

}  // namespace horeyeus::gtk_sync
