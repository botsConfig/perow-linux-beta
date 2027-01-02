#pragma once
// What "Your devices" (perow://devices/) shows, as plain data (by roman a. s. arco). The part that talks to the helper
// fills it, sync_page.hpp draws it. Pure: no files, no clock, no window.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace horeyeus::sync_view {

// Everything that came from another device (names, titles, addresses) is limited already, but not escaped.
struct Device {
    std::string id, name, platform;  // platform: linux, windows, macos, android, ios
    int64_t synced_ms = 0;           // 0 = never
    std::string error;               // code of the last sync that failed, "" after one that worked
};

struct OpenTab {
    std::string url, title;
};

// The open tabs of another device, as of its last sync.
struct OtherTabs {
    std::string id, name;
    int64_t time_ms = 0;
    std::vector<OpenTab> tabs;
};

enum class Off {
    No,
    Tor,        // the whole browser uses Tor
    AppWindow,
    Elsewhere,  // another window of this profile runs the sync
    Missing,    // the helper program is not there or ends at once
};

struct View {
    Off off = Off::No;
    int64_t now_ms = 0;

    std::string self_name, self_platform;
    std::vector<Device> devices;

    // "Show a code"
    std::string code;                    // "" = none is shown
    int64_t code_until_ms = 0;
    std::vector<std::string> addresses;  // "192.168.1.20:45000"
    std::string show_error;              // expired, code-burnt, no-network, failed

    // "Type a code"
    bool joining = false;
    std::string join_error;

    // "Bring both lists together?" for one device; asked only when both numbers are known
    bool ask = false;
    std::string ask_id, ask_name;
    size_t ask_here = 0, ask_there = 0;

    // Many deletions wait for an answer
    bool many = false;
    std::string many_id, many_name;
    size_t many_count = 0;

    bool syncing = false;
    bool done = false;               // a "Sync now" ended: the line with done_in and done_out is shown
    size_t done_in = 0, done_out = 0;
    std::string forget_failed_name;  // this device could not be removed

    bool bookmarks = true, tabs = true, settings = false, by_itself = true;  // the switches

    std::vector<OtherTabs> others;
};

}  // namespace horeyeus::sync_view
