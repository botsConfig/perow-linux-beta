#pragma once
// Writes that could not happen because another window held the folder lock (platform::FolderLock). Such a write waits
// here and runs again, in the order it came (by roman a. s. arco). No GTK: the owner of a timer starts the queue and
// calls run(). Without a queue (start() not called) nothing waits and every write happens at once, lock or no lock.
// Main thread only.

#include "platform.hpp"

#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace horeyeus::save_later {

struct Entry {
    std::string store;            // the files it writes: within one store the order is kept
    std::string name;             // the newest entry of a name replaces the older one; "": never replaced
    std::function<bool()> job;    // false: the lock is still busy
    const void* owner = nullptr;  // the object whose change in memory waits here
    bool deletion = false;        // it removes data the user wants gone
    unsigned long long id = 0;
};

struct Queue {
    std::vector<Entry> entries;
    std::function<void()> wake;  // set while there is a queue; called when something waits
    unsigned long long last_id = 0;
    bool running = false;
    bool last_try = false;  // the window closes: deletions go on without the lock
    std::function<void(const std::string&)> failed;  // tells the user that a store could not be written
    std::set<std::string> told;                      // stores that were told and have not been written since
    std::function<void(const std::string&)> said;    // shows the sentence a write ended with when it ran later
};

inline Queue& queue() {
    static Queue q;
    return q;
}

inline bool active() { return static_cast<bool>(queue().wake); }
inline void start(std::function<void()> wake) { queue().wake = std::move(wake); }
inline bool empty() { return queue().entries.empty(); }

inline bool waiting(const std::string& store) {
    for (const Entry& e : queue().entries)
        if (e.store == store) return true;
    return false;
}
inline bool waiting_for(const void* owner) {
    for (const Entry& e : queue().entries)
        if (e.owner == owner) return true;
    return false;
}
inline bool is_settings(const std::string& store) { return store.rfind("config:", 0) == 0; }

// True while the queue runs a job: nobody reads what the job answers.
inline bool in_queue() { return queue().running || queue().last_try; }

// A write of the store really failed (a busy lock is not that). Told once, then again only after a success.
inline void note_failure(const std::string& store) {
    Queue& q = queue();
    if (q.failed && q.told.insert(store).second) q.failed(store);
}
inline void note_success(const std::string& store) { queue().told.erase(store); }

// A write that ran later has nobody to answer: the sentence it ends with goes to the window. A direct call returns it.
inline void tell_result(const std::string& text) {
    Queue& q = queue();
    if (in_queue() && q.said && !text.empty()) q.said(text);
}

// What the user is told; "" for a store nobody is told about.
inline std::string failure_text(const std::string& store) {
    if (store.rfind("highlights:", 0) == 0) return "A highlight could not be saved. Check the free space on your disk.";
    if (store.rfind("site_prefs:", 0) == 0) return "Your choice for a website could not be saved. Check the free space on your disk.";
    if (store.rfind("history:", 0) == 0) return "The history could not be changed.";  // a removal, history_keep.hpp
    if (is_settings(store)) return "Your settings could not be saved. Check the free space on your disk.";
    return "";
}
// A choice in config.ini is not written yet: what depends on it on disk waits too.
inline bool settings_waiting() {
    if (queue().last_try) return false;
    for (const Entry& e : queue().entries)
        if (is_settings(e.store)) return true;
    return false;
}

// Asked right after taking the lock: true when nothing may be written now.
inline bool must_wait(const platform::FolderLock& lock) { return lock.busy() && active() && !queue().last_try; }

// Takes the named entry out; true when it removed data.
inline bool drop(const std::string& store, const std::string& name) {
    bool deletion = false;
    auto& entries = queue().entries;
    for (std::size_t i = 0; i < entries.size();) {
        if (!name.empty() && entries[i].store == store && entries[i].name == name) {
            deletion = deletion || entries[i].deletion;
            entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
    return deletion;
}

// Puts a job at the end of the queue.
inline void defer(const std::string& store, const std::string& name, std::function<bool()> job, const void* owner = nullptr,
                  bool deletion = false) {
    Queue& q = queue();
    deletion = drop(store, name) || deletion;
    q.entries.push_back(Entry{store, name, std::move(job), owner, deletion, ++q.last_id});
    if (q.wake) q.wake();
}

// One pass over what waits, in order; with `only`, over that store and config.ini (what a direct write of that store
// has to let go first). Only the first busy lock is waited for. True when nothing at all is left.
inline bool run(const std::string& only = std::string()) {
    Queue& q = queue();
    if (q.running) return q.entries.empty();
    q.running = true;
    const auto patience = platform::lock_deadline();
    std::set<std::string> blocked;  // stores with an older job that could not run
    for (std::size_t i = 0; i < q.entries.size();) {
        const Entry e = q.entries[i];
        if ((only.empty() || e.store == only || is_settings(e.store)) && !blocked.count(e.store)) {
            if (e.job()) {
                for (std::size_t k = 0; k < q.entries.size(); ++k)
                    if (q.entries[k].id == e.id) {
                        q.entries.erase(q.entries.begin() + static_cast<std::ptrdiff_t>(k));
                        break;
                    }
                continue;
            }
            blocked.insert(e.store);
            platform::lock_deadline() = std::chrono::steady_clock::now();
        }
        ++i;
    }
    platform::lock_deadline() = patience;
    q.running = false;
    return q.entries.empty();
}

// Runs `op` now, unless older writes of the store still wait (they go first) or op answers std::nullopt: the lock is
// busy. Then it is kept for later and `queued` is the answer.
template <class T, class Op>
T write(const std::string& store, const std::string& name, Op op, T queued, const void* owner = nullptr, bool deletion = false) {
    // Only these: a change that waits elsewhere must not alter what a caller of this write is looking at.
    if (active()) run(store);
    if (!waiting(store)) {
        if (std::optional<T> done = op()) {
            drop(store, name);
            return std::move(*done);
        }
    }
    defer(store, name, [op]() mutable { return op().has_value(); }, owner, deletion);
    return queued;
}

// The window closes: what waits gets one longer wait, `patience` for all together. What is still there then is dropped,
// but a deletion is done first, without the lock. After this there is no queue any more.
inline void stop(std::chrono::milliseconds patience = std::chrono::milliseconds(2000)) {
    Queue& q = queue();
    if (!active()) return;
    const auto before = platform::lock_deadline();
    const auto until = std::chrono::steady_clock::now() + patience;
    for (;;) {
        platform::lock_deadline() = until;
        if (run() || std::chrono::steady_clock::now() >= until) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    platform::lock_deadline() = std::chrono::steady_clock::now();
    q.last_try = true;
    const std::vector<Entry> left = q.entries;
    for (const Entry& e : left)
        if (e.deletion) e.job();
    q.last_try = false;
    q.entries.clear();
    q.wake = nullptr;
    platform::lock_deadline() = before;
}

}  // namespace horeyeus::save_later
