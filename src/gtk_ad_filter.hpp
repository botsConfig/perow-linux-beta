#pragma once
// The ad blocker on Linux (by roman a. s. arco): loads the lists of ad_lists.hpp, starts the compile process of
// make_filter.hpp and loads the compiled filters. All decisions are made on the UI thread; files, curl and the compile
// process run on worker threads. Nothing is requested and no folder is made before the user said yes. The decisions at
// the top are pure and unit-tested; the rest is Linux only.

#include "ad_lists.hpp"
#include "make_filter.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::ad_filter {

// ==================== DECISIONS ====================
enum class PassKind { Start, Tick, Now };  // a start or a change of the setting, the timer, "Renew now"

// A request goes out only for the kept lists, and with Tor for the whole browser only through a Tor that runs.
inline bool may_request(const UserConfig& cfg, bool tor_ready) {
    return ad_lists::mode(cfg) == ad_lists::Mode::Auto && (!cfg.tor_whole_browser || tor_ready);
}

// Missing lists are loaded at once at a start; the timer keeps the wait after a failure.
inline bool wants_download(PassKind kind, bool missing, const ad_lists::State& state, int64_t now) {
    if (kind == PassKind::Now) return true;
    if (missing && (kind == PassKind::Start || state.problem.empty())) return true;
    return kind == PassKind::Tick && ad_lists::due(state, now);
}

// What curl brought for one list.
enum class Fetched { Failed, TooLarge, Text };

// Says whether the new file takes the place of the old one, and keeps what is known about the list. `problem` is the
// worst of the answers so far: "offline" before "refused".
inline bool settle(ad_lists::Stored& stored, bool have_old, Fetched fetched, const std::string& text, std::string& problem) {
    if (fetched == Fetched::Failed) {
        problem = "offline";
        return false;
    }
    const size_t lines = ad_lists::rule_lines(text);
    const ad_lists::Verdict verdict = fetched == Fetched::TooLarge
                                          ? ad_lists::Verdict::Refuse
                                          : ad_lists::check(text, lines, have_old ? stored.lines : 0, stored.halves);
    if (verdict != ad_lists::Verdict::Take) {
        if (problem.empty()) problem = "refused";
        return false;
    }
    stored.lines = lines;
    stored.hash = ad_lists::content_hash(text);
    return true;
}

// The end of one download. `all` says that every list was asked for.
inline void close_download(ad_lists::State& state, const std::string& problem, bool all, int64_t now, uint32_t random) {
    state.tried = now;
    state.problem = problem;
    if (problem.empty() && (all || state.renewed == 0)) {
        state.renewed = now;
        state.due = ad_lists::next_due(now, random);
    }
}

// State::rules_for holds what each compiled filter took: "<name>=<rules>/<left out>;".
inline bool counts_of(const std::string& rules_for, const std::string& name, size_t& rules, size_t& left_out) {
    size_t at = 0;
    while (at < rules_for.size()) {
        size_t end = rules_for.find(';', at);
        if (end == std::string::npos) end = rules_for.size();
        const std::string part = rules_for.substr(at, end - at);
        at = end + 1;
        if (part.rfind(name + "=", 0) != 0) continue;
        const size_t slash = part.find('/', name.size() + 1);
        if (slash == std::string::npos) return false;
        rules = static_cast<size_t>(std::strtoull(part.c_str() + name.size() + 1, nullptr, 10));
        left_out = static_cast<size_t>(std::strtoull(part.c_str() + slash + 1, nullptr, 10));
        return true;
    }
    return false;
}

}  // namespace horeyeus::ad_filter

#if defined(__linux__)

#include "app_alive.hpp"
#include "feed_fetch.hpp"
#include "filter_hosts.hpp"
#include "gtk_site_blocking.hpp"
#include "gtk_webkit_abi.hpp"

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <random>
#include <set>
#include <thread>

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace horeyeus::ad_filter {

// What the browser gives; every pointer lives as long as the program.
struct Host {
    gtk_blocking::FilterSet* filter = nullptr;
    FilterHosts* hosts = nullptr;
    std::function<void(bool changed, const std::string& message)>* loaded = nullptr;
    uint64_t* generation = nullptr;
    std::function<std::string()> user_agent, tor_proxy;
    std::function<void(const std::string& js)> send;  // to the open pages that show the state
};

namespace detail {

namespace fs = std::filesystem;
using Stop = std::shared_ptr<std::atomic<bool>>;

constexpr int kTickSeconds = 30 * 60;
constexpr int kBusySeconds = 10;
constexpr int kBusyTries = 30;
constexpr int kDownloadSeconds = 120;
constexpr size_t kMaxOwnBytes = make_filter::kMaxListBytes;

struct Engine {
    Host host;
    const UserConfig* cfg = nullptr;
    Stop stop = std::make_shared<std::atomic<bool>>(false);
    unsigned int timer = 0;
    bool running = false, downloading = false, renew_asked = false, looked = false, announce_next = false;
    std::string ads_name, trackers_name;  // of the filters in use
    std::set<std::string> refused;        // names that did not compile: not tried again until the setting changes
};
inline Engine& engine() {
    static Engine e;
    return e;
}

struct Target {
    std::string kind, name;
    std::vector<std::string> files;
    WebKitUserContentFilter* filter = nullptr;
    HostIndex hosts;
    bool compiled = false, failed = false;
    size_t rules = 0, left_out = 0, unsupported = 0;
    Target() = default;
    Target(const Target&) = delete;
    ~Target() { if (filter) webkit_user_content_filter_unref(filter); }
};

struct Pass {
    uint64_t gen = 0;
    PassKind kind = PassKind::Start;
    Stop stop;
    bool own = false, announce = false, downloaded = false, missing = false;
    int waits = 0;
    int64_t renewed_before = -1;
    std::vector<std::unique_ptr<Target>> targets;
};
using PassPtr = std::shared_ptr<Pass>;

inline fs::path folder() { return fs::path(UserConfig::data_root_dir()) / "adblock"; }
inline std::string store_dir() { return (folder() / "compiled").string(); }

inline bool current(uint64_t gen) {
    const Engine& e = engine();
    return app_alive_flag() && app_alive_flag()->load() && e.host.generation && *e.host.generation == gen;
}

// `work` runs on a thread of its own and gets plain data only; `then` runs on the UI thread, unless the setting changed.
template <class Work, class Then>
void background(uint64_t gen, Work work, Then then) {
    std::thread([gen, work = std::move(work), then = std::move(then)]() mutable {
        auto result = work();
        auto* task = new std::function<void()>(
            [gen, then = std::move(then), result = std::move(result)]() mutable { if (current(gen)) then(result); });
        g_idle_add(+[](gpointer d) -> gboolean {
            std::unique_ptr<std::function<void()>> t(static_cast<std::function<void()>*>(d));
            (*t)();
            return 0;
        }, task);
    }).detach();
}

inline std::string read_file(const fs::path& path, size_t limit) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size > limit) return {};
    std::ifstream in(path, std::ios::binary);
    std::string text(static_cast<size_t>(size), '\0');
    if (!in.read(text.data(), static_cast<std::streamsize>(text.size()))) return {};
    return text;
}

inline ad_lists::State read_state_file() { return ad_lists::read_state(read_file(folder() / "state.json", 64 * 1024)); }

inline bool write_state_file(const ad_lists::State& state) {
    return make_filter::detail::write_file((folder() / "state.json").string(), ad_lists::write_state(state));
}

// One window at a time downloads and compiles. Makes the folder.
struct Lock {
    int fd = -1;
    bool held = false;
    Lock() {
        std::error_code ec;
        fs::create_directories(folder(), ec);
        fd = ::open((folder() / "lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        held = fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) == 0;
    }
    Lock(const Lock&) = delete;
    ~Lock() { if (fd >= 0) ::close(fd); }
};

inline std::string engine_version() {
    std::string out;
    for (const char* name : {"webkit_get_major_version", "webkit_get_minor_version", "webkit_get_micro_version"}) {
        const auto get = reinterpret_cast<unsigned int (*)()>(dlsym(RTLD_DEFAULT, name));
        out += std::to_string(get ? get() : 0u) + ".";
    }
    return out;
}

// ---- what the pages show ----
inline void push() {
    const Engine& e = engine();
    if (e.cfg && e.host.send) e.host.send(ad_lists::view_js(ad_lists::view(*e.cfg, ad_lists::live(), e.cfg->ui_language)));
}

inline void tell(bool changed, const std::string& message) {
    const Engine& e = engine();
    if (e.host.loaded && *e.host.loaded) (*e.host.loaded)(changed, message);
}

// ---- compiled filters ----
using LoadFn = void (*)(WebKitUserContentFilterStore*, const gchar*, GCancellable*, GAsyncReadyCallback, gpointer);
using LoadedFn = WebKitUserContentFilter* (*)(WebKitUserContentFilterStore*, GAsyncResult*, GError**);
using RemovedFn = gboolean (*)(WebKitUserContentFilterStore*, GAsyncResult*, GError**);

struct Loading {
    WebKitUserContentFilterStore* store;
    std::function<void(WebKitUserContentFilter*)> done;
};

// `done` gets a filter it has to unref, or nothing.
inline void load_filter(const std::string& name, std::function<void(WebKitUserContentFilter*)> done) {
    static const auto load = reinterpret_cast<LoadFn>(dlsym(RTLD_DEFAULT, "webkit_user_content_filter_store_load"));
    if (!load) {
        done(nullptr);
        return;
    }
    auto* loading = new Loading{webkit_user_content_filter_store_new(store_dir().c_str()), std::move(done)};
    load(loading->store, name.c_str(), nullptr, +[](GObject*, GAsyncResult* result, gpointer data) {
        static const auto finish = reinterpret_cast<LoadedFn>(dlsym(RTLD_DEFAULT, "webkit_user_content_filter_store_load_finish"));
        std::unique_ptr<Loading> l(static_cast<Loading*>(data));
        GError* err = nullptr;
        WebKitUserContentFilter* filter = finish ? finish(l->store, result, &err) : nullptr;
        if (err) g_error_free(err);
        g_object_unref(l->store);
        l->done(filter);
    }, loading);
}

inline void remove_filter(const std::string& store_path, const std::string& name, std::function<void()> done) {
    static const auto remove = reinterpret_cast<LoadFn>(dlsym(RTLD_DEFAULT, "webkit_user_content_filter_store_remove"));
    if (!remove) return;
    struct Removing {
        WebKitUserContentFilterStore* store;
        std::function<void()> done;
    };
    auto* removing = new Removing{webkit_user_content_filter_store_new(store_path.c_str()), std::move(done)};
    remove(removing->store, name.c_str(), nullptr, +[](GObject*, GAsyncResult* result, gpointer data) {
        static const auto finish = reinterpret_cast<RemovedFn>(dlsym(RTLD_DEFAULT, "webkit_user_content_filter_store_remove_finish"));
        std::unique_ptr<Removing> r(static_cast<Removing*>(data));
        GError* err = nullptr;
        if (finish) finish(r->store, result, &err);
        if (err) g_error_free(err);
        g_object_unref(r->store);
        if (r->done) r->done();
    }, removing);
}

// Compiled filters of other names, and the folder that versions before 2.12 used.
inline void clean_up(uint64_t gen, std::set<std::string> keep) {
    background(gen,
        [keep]() {
            std::vector<std::string> stale;
            Lock lock;
            if (!lock.held) return stale;
            std::error_code ec;
            for (fs::directory_iterator it(store_dir(), ec), end; !ec && it != end; it.increment(ec)) {
                const fs::path p = it->path();
                if (p.extension() == ".hosts" && !keep.count(p.stem().string()) && make_filter::valid_name(p.stem().string()))
                    stale.push_back(p.stem().string());
            }
            return stale;
        },
        [](std::vector<std::string>& stale) {
            for (const auto& name : stale) {
                std::error_code ec;
                fs::remove(fs::path(store_dir()) / (name + ".hosts"), ec);
                remove_filter(store_dir(), name, {});
            }
            const std::string old = (fs::path(UserConfig::data_root_dir()) / "filters").string();
            std::error_code ec;
            if (!fs::is_directory(old, ec)) return;
            remove_filter(old, "perow-list", [old]() {
                std::error_code rm;
                if (fs::is_empty(old, rm) && !rm) fs::remove(old, rm);
            });
        });
}

// ---- one pass: read what is there, load or compile, download when wanted ----
inline void read_pass(const PassPtr& p);
inline void build(const PassPtr& p, size_t i);
inline void start_pass(PassKind kind);

inline void schedule(int seconds) {
    Engine& e = engine();
    if (e.timer) g_source_remove(e.timer);
    e.timer = g_timeout_add(static_cast<unsigned int>(seconds) * 1000u, +[](gpointer) -> gboolean {
        engine().timer = 0;
        if (!engine().running) start_pass(PassKind::Tick);
        return 0;
    }, nullptr);
}

inline void finish(const PassPtr& p) {
    Engine& e = engine();
    e.running = e.downloading = false;
    ad_lists::live().loading = false;
    push();
    if (!p->own) {
        const bool first = !e.looked;
        e.looked = true;
        schedule(first ? ad_lists::first_wait_seconds(std::random_device{}()) : kTickSeconds);
        if (std::exchange(e.renew_asked, false) && !p->downloaded) start_pass(PassKind::Now);
    }
}

// Another window has the folder: look again later, and load what it made.
inline void wait_for_other(const PassPtr& p) {
    if (++p->waits > kBusyTries) {
        finish(p);
        return;
    }
    p->targets.clear();
    auto* again = new PassPtr(p);
    g_timeout_add(kBusySeconds * 1000, +[](gpointer d) -> gboolean {
        std::unique_ptr<PassPtr> pass(static_cast<PassPtr*>(d));
        if (current((*pass)->gen)) read_pass(*pass);
        return 0;
    }, again);
}

struct Downloaded {
    bool busy = false, stopped = false;
    ad_lists::State state;
};

inline void download(const PassPtr& p) {
    Engine& e = engine();
    e.downloading = true;
    ad_lists::live().loading = true;
    push();

    const UserConfig& cfg = *e.cfg;
    feeds::fetch::Policy policy;
    policy.user_agent = e.host.user_agent ? e.host.user_agent() : std::string();
    policy.tor = cfg.tor_whole_browser;
    policy.tor_proxy = e.host.tor_proxy ? e.host.tor_proxy() : std::string();
    policy.stop = p->stop;
    const bool allowed = may_request(cfg, true);
    const std::vector<ad_lists::List> lists = ad_lists::lists_for(cfg.ui_language);
    const char* base = std::getenv("PEROW_ADLIST_BASE");
    const std::string test_base = base ? base : "";
    const bool only_missing = p->kind == PassKind::Start;
    const int64_t renewed_before = p->renewed_before;

    background(p->gen,
        [policy, lists, test_base, only_missing, renewed_before, allowed]() {
            Downloaded out;
            if (!allowed) {
                out.stopped = true;
                return out;
            }
            Lock lock;
            if (!lock.held) {
                out.busy = true;
                return out;
            }
            ad_lists::State state = read_state_file();
            if (state.renewed > renewed_before) {  // another window did it meanwhile
                out.state = state;
                return out;
            }
            std::string problem;
            bool all = true;
            for (const auto& list : lists) {
                const fs::path file = folder() / list.file, fresh = folder() / (std::string(list.file) + ".new");
                std::error_code ec;
                const bool have_old = fs::is_regular_file(file, ec);
                if (only_missing && have_old) {
                    all = false;
                    continue;
                }
                ad_lists::Stored* stored = nullptr;
                for (auto& s : state.lists)
                    if (s.id == list.id) stored = &s;
                if (!stored) {
                    state.lists.push_back({list.id, "", 0, 0});
                    stored = &state.lists.back();
                }
                if (policy.stopped()) break;
                if (!feeds::fetch::tor_ready(policy)) {  // looked at again before each request
                    problem = "offline";
                    break;
                }
                fs::remove(fresh, ec);
                const std::string proxy = policy.tor ? feeds::fetch::socks_proxy(policy.tor_proxy) : std::string();
                int code = -1;
                std::string said;
                const bool ran = updater::detail::run_argv(
                    ad_lists::curl_args(ad_lists::address(list, test_base), policy.user_agent, proxy, fresh.string(), kDownloadSeconds),
                    &said, &code, policy.stop.get());
                if (policy.stopped()) {
                    fs::remove(fresh, ec);
                    break;
                }
                const auto size = fs::file_size(fresh, ec);
                Fetched fetched = ran ? Fetched::Text : Fetched::Failed;
                if (code == 63 || (ran && !ec && size > ad_lists::kMaxBytes)) fetched = Fetched::TooLarge;  // 63: --max-filesize
                const std::string text = fetched == Fetched::Text ? read_file(fresh, ad_lists::kMaxBytes) : std::string();
                if (settle(*stored, have_old, fetched, text, problem) &&
                    !make_filter::detail::write_file(file.string(), text))
                    problem = "offline";
                fs::remove(fresh, ec);
            }
            if (policy.stopped()) {
                out.stopped = true;
                return out;
            }
            close_download(state, problem, all, std::time(nullptr), std::random_device{}());
            write_state_file(state);
            out.state = state;
            return out;
        },
        [p](Downloaded& got) {
            engine().downloading = false;
            if (got.busy) {
                wait_for_other(p);
                return;
            }
            if (got.stopped) {  // thrown away
                finish(p);
                return;
            }
            ad_lists::live().state = got.state;
            p->downloaded = true;
            p->targets.clear();
            read_pass(p);
        });
}

struct Found {
    ad_lists::State state;
    std::vector<std::pair<std::string, std::vector<std::string>>> files;  // kind, its list files
    std::vector<std::string> hashes;                                     // one per kind
    bool missing = false, too_large = false;
};

inline void after_build(const PassPtr& p) {
    if (!p->own && !p->downloaded &&
        wants_download(p->kind, p->missing, ad_lists::live().state, std::time(nullptr)))
        download(p);
    else
        finish(p);
}

// Every filter is loaded or given up: put the new ones in the place of the old ones.
inline void commit(const PassPtr& p) {
    Engine& e = engine();
    ad_lists::Live& live = ad_lists::live();
    bool failed = false, newly = false, changed = false;
    size_t rules = 0, left_out = 0, unsupported = 0;
    std::string rules_for;
    std::set<std::string> keep;
    for (auto& t : p->targets) {
        keep.insert(t->name);
        if (t->failed) {
            failed = true;
            if (t->compiled) newly = true, e.refused.insert(t->name);
            continue;
        }
        size_t r = t->rules, l = t->left_out;
        if (t->compiled || counts_of(live.state.rules_for, t->name, r, l)) {
            rules += r;
            left_out += l;
            rules_for += t->name + "=" + std::to_string(r) + "/" + std::to_string(l) + ";";
        }
        unsupported += t->unsupported;
        const bool trackers = t->kind == "trackers";
        WebKitUserContentFilter*& slot = trackers ? e.host.filter->trackers : e.host.filter->ads;
        if (slot) webkit_user_content_filter_unref(slot);
        slot = std::exchange(t->filter, nullptr);
        (trackers ? e.host.hosts->trackers : e.host.hosts->ads) = std::move(t->hosts);
        (trackers ? e.trackers_name : e.ads_name) = t->name;
        changed = true;
    }
    std::string toast;
    if (p->own) {
        if (changed && e.host.filter->trackers) {
            webkit_user_content_filter_unref(e.host.filter->trackers);
            e.host.filter->trackers = nullptr;
            e.host.hosts->trackers = HostIndex();
            e.trackers_name.clear();
        }
        if (failed) live.own_problem = "The filter list was refused.";
        if (p->announce)
            toast = failed ? live.own_problem
                           : "Filter list loaded: " + std::to_string(rules) + " rules" +
                                 (unsupported + left_out ? ", " + std::to_string(unsupported + left_out) + " not supported" : std::string());
    } else {
        if (failed) {
            live.state.problem = "refused";
            if (newly) live.state.tried = std::time(nullptr);  // only then: the wait for the next try must end
        }
        live.state.rules = rules;
        live.state.left_out = left_out;
        live.state.rules_for = rules_for;
        const ad_lists::State now = live.state;
        background(p->gen,
            [now, failed]() {
                Lock lock;
                if (!lock.held) return false;
                ad_lists::State stored = read_state_file();
                stored.rules = now.rules;
                stored.left_out = now.left_out;
                stored.rules_for = now.rules_for;
                if (failed) stored.problem = now.problem, stored.tried = now.tried;
                return write_state_file(stored);
            },
            [](bool&) {});
    }
    live.ready = static_cast<bool>(*e.host.filter);
    if (changed || !toast.empty()) tell(changed, toast);
    if (changed && !failed) clean_up(p->gen, keep);
    after_build(p);
}

inline void compile(const PassPtr& p, size_t i) {
    struct Compiled {
        bool busy = false, ok = false;
        make_filter::Result result;
    };
    const make_filter::Request request{p->targets[i]->files, store_dir(), p->targets[i]->name};
    const Stop stop = p->stop;
    background(p->gen,
        [request, stop]() {
            Compiled out;
            Lock lock;
            if (!lock.held) {
                out.busy = true;
                return out;
            }
            std::string said;
            int code = -1;
            out.ok = updater::detail::run_argv(make_filter::command(request), &said, &code, stop.get()) &&
                     make_filter::parse_ok(said, out.result);
            return out;
        },
        [p, i](Compiled& done) {
            if (done.busy) {
                wait_for_other(p);
                return;
            }
            Target& t = *p->targets[i];
            t.compiled = true;
            t.failed = !done.ok;
            t.rules = done.result.rules;
            t.left_out = done.result.left_out;
            t.unsupported = done.result.unsupported;
            build(p, t.failed ? i + 1 : i);
        });
}

// Load the stored filter; when it is not there or broken, compile it once and load again.
inline void build(const PassPtr& p, size_t i) {
    if (i >= p->targets.size()) {
        commit(p);
        return;
    }
    Target& t = *p->targets[i];
    if (!t.compiled && engine().refused.count(t.name)) {
        t.failed = true;
        build(p, i + 1);
        return;
    }
    if (p->announce && !t.compiled) {  // a newly chosen file is read, so that its numbers can be told
        compile(p, i);
        return;
    }
    const uint64_t gen = p->gen;
    load_filter(t.name, [p, i, gen](WebKitUserContentFilter* filter) {
        if (!current(gen) || i >= p->targets.size()) {
            if (filter) webkit_user_content_filter_unref(filter);
            return;
        }
        Target& target = *p->targets[i];
        const auto broken = [p, i]() {
            if (!p->targets[i]->compiled) {
                compile(p, i);
                return;
            }
            p->targets[i]->failed = true;
            build(p, i + 1);
        };
        if (!filter) {
            broken();
            return;
        }
        target.filter = filter;
        const std::string hosts = (fs::path(store_dir()) / (target.name + ".hosts")).string();
        background(gen,
            [hosts]() { return read_file(hosts, 32u * 1024u * 1024u); },
            [p, i, broken](std::string& data) {
                Target& loaded = *p->targets[i];
                if (data.empty()) {
                    webkit_user_content_filter_unref(std::exchange(loaded.filter, nullptr));
                    broken();
                    return;
                }
                loaded.hosts = HostIndex::from_serialized(std::move(data));
                build(p, i + 1);
            });
    });
}

inline void after_read(const PassPtr& p, Found& found) {
    Engine& e = engine();
    ad_lists::Live& live = ad_lists::live();
    const std::string version = engine_version();
    if (p->own) {
        if (found.too_large || found.files.empty()) {
            live.own_problem = found.too_large ? "The filter list is larger than 20 MB." : "The filter list could not be read.";
            if (p->announce) tell(false, live.own_problem);
            finish(p);
            return;
        }
    } else {
        live.state = found.state;
        p->missing = found.missing;
        if (p->renewed_before < 0) p->renewed_before = found.state.renewed;
        else if (found.state.renewed > p->renewed_before && !p->downloaded) p->downloaded = true;  // another window did it
    }
    p->targets.clear();
    bool same = static_cast<bool>(*e.host.filter);
    for (size_t k = 0; k < found.files.size(); ++k) {
        auto t = std::make_unique<Target>();
        t->kind = found.files[k].first;
        t->files = found.files[k].second;
        t->name = ad_lists::filter_name(t->kind, found.hashes[k], version);
        if (t->name != (t->kind == "trackers" ? e.trackers_name : e.ads_name)) same = false;
        p->targets.push_back(std::move(t));
    }
    if (same || p->targets.empty()) {
        p->targets.clear();
        live.ready = static_cast<bool>(*e.host.filter);
        after_build(p);
        return;
    }
    live.loading = true;
    push();
    build(p, 0);
}

inline void read_pass(const PassPtr& p) {
    const UserConfig& cfg = *engine().cfg;
    const bool own = p->own;
    const std::string path = cfg.filter_list_path;
    const std::vector<ad_lists::List> lists = ad_lists::lists_for(cfg.ui_language);
    background(p->gen,
        [own, path, lists]() {
            Found found;
            if (own) {
                struct stat st{};
                if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return found;
                if (static_cast<size_t>(st.st_size) > kMaxOwnBytes) {
                    found.too_large = true;
                    return found;
                }
                const auto when = [](const timespec& t) { return std::to_string(t.tv_sec) + "." + std::to_string(t.tv_nsec); };
                found.files = {{"own", {path}}};
                found.hashes = {ad_lists::content_hash(path + "\n" + std::to_string(st.st_size) + "\n" + when(st.st_mtim) + "\n" +
                                                       when(st.st_ctim))};
                return found;
            }
            found.state = read_state_file();
            std::vector<std::string> ads, trackers;
            std::string ads_hash, trackers_hash;
            for (const auto& list : lists) {
                const fs::path file = folder() / list.file;
                std::error_code ec;
                if (!fs::is_regular_file(file, ec)) {
                    found.missing = true;
                    continue;
                }
                std::string hash;
                for (const auto& s : found.state.lists)
                    if (s.id == list.id) hash = s.hash;
                if (hash.empty()) hash = ad_lists::content_hash(read_file(file, ad_lists::kMaxBytes));
                (list.tracker ? trackers : ads).push_back(file.string());
                (list.tracker ? trackers_hash : ads_hash) += hash + "\n";
            }
            if (!ads.empty()) found.files.emplace_back("ads", ads), found.hashes.push_back(ads_hash);
            if (!trackers.empty()) found.files.emplace_back("trackers", trackers), found.hashes.push_back(trackers_hash);
            return found;
        },
        [p](Found& found) { after_read(p, found); });
}

inline void start_pass(PassKind kind) {
    Engine& e = engine();
    if (!e.cfg || !e.host.generation) return;
    const ad_lists::Mode mode = ad_lists::mode(*e.cfg);
    if (mode != ad_lists::Mode::Auto && mode != ad_lists::Mode::Own) return;
    auto p = std::make_shared<Pass>();
    p->gen = *e.host.generation;
    p->kind = kind;
    p->stop = e.stop;
    p->own = mode == ad_lists::Mode::Own;
    p->announce = p->own && std::exchange(e.announce_next, false);
    e.running = true;
    read_pass(p);
}

// Ends the timer and whatever runs; its result is not looked at.
inline void halt() {
    Engine& e = engine();
    if (e.host.generation) ++*e.host.generation;
    e.stop->store(true);
    e.stop = std::make_shared<std::atomic<bool>>(false);
    if (e.timer) g_source_remove(e.timer);
    e.timer = 0;
    e.running = e.downloading = e.renew_asked = e.looked = false;
    e.refused.clear();
}

}  // namespace detail

inline void attach(Host host) { detail::engine().host = std::move(host); }

// The user chose a list file: the next load says how it went.
inline void user_changed_file() { detail::engine().announce_next = true; }

// The setting is new or changed. `cfg` is the browser's own and lives as long as it does.
inline void reload(const UserConfig& cfg) {
    detail::Engine& e = detail::engine();
    if (!e.host.generation) return;
    detail::halt();
    e.cfg = &cfg;
    ad_lists::Live& live = ad_lists::live();
    live.loading = false;
    live.own_problem.clear();
    const ad_lists::Mode mode = ad_lists::mode(cfg);
    if (mode == ad_lists::Mode::Off || mode == ad_lists::Mode::OwnMissing) {
        const bool had = static_cast<bool>(*e.host.filter);
        e.host.filter->clear();
        *e.host.hosts = FilterHosts();
        e.ads_name.clear();
        e.trackers_name.clear();
        e.announce_next = false;
        live.ready = false;
        const bool missing = mode == ad_lists::Mode::OwnMissing;
        if (had) detail::tell(true, missing ? "Filter list: file not found, blocking is off." : "");
        else if (missing && !cfg.filter_list_path.empty()) detail::tell(false, "Filter list: choose a file that exists in Settings -> Privacy.");
        detail::push();
        // Stored lists are known also while off, so that Settings can offer to delete them. Nothing is made.
        detail::background(*e.host.generation, []() { return detail::read_state_file(); }, [](ad_lists::State& state) {
            ad_lists::live().state = state;
            detail::push();
        });
        return;
    }
    live.ready = static_cast<bool>(*e.host.filter);
    live.loading = !live.ready;
    detail::push();
    detail::start_pass(PassKind::Start);
}

// "Renew now" and "Try again".
inline void renew() {
    detail::Engine& e = detail::engine();
    if (!e.cfg || ad_lists::mode(*e.cfg) != ad_lists::Mode::Auto) return;
    if (!e.running) {
        ad_lists::live().loading = true;
        detail::push();
        detail::start_pass(PassKind::Now);
    } else if (!e.downloading) {
        e.renew_asked = true;
    }
}

// A page of PEROW has just been loaded: what it was made with can be old by now.
inline void page_loaded() { detail::push(); }

// Tor for the whole browser was switched on: a download that runs without it ends, and what it brought is dropped.
inline void tor_switched_on() {
    detail::Engine& e = detail::engine();
    if (!e.downloading) return;
    e.stop->store(true);
    e.stop = std::make_shared<std::atomic<bool>>(false);
}

// "Delete the lists", only while PEROW does not keep them.
inline void delete_lists() {
    detail::Engine& e = detail::engine();
    if (!e.cfg || !e.host.generation || ad_lists::mode(*e.cfg) == ad_lists::Mode::Auto) return;
    const bool all = ad_lists::mode(*e.cfg) != ad_lists::Mode::Own;  // an own list keeps its compiled filter
    const std::vector<ad_lists::List> lists = ad_lists::lists_for("de");
    ad_lists::live().state = ad_lists::State();
    std::thread([all, lists]() {
        namespace fs = std::filesystem;
        std::error_code ec;
        if (!fs::is_directory(detail::folder(), ec)) return;
        if (all) {
            fs::remove_all(detail::folder(), ec);
            return;
        }
        for (const auto& list : lists) fs::remove(detail::folder() / list.file, ec);
        fs::remove(detail::folder() / "state.json", ec);
    }).detach();
    detail::push();
}

// The window closes.
inline void shutdown() {
    detail::halt();
    detail::engine().host = Host();
    detail::engine().cfg = nullptr;
}

}  // namespace horeyeus::ad_filter

#endif
