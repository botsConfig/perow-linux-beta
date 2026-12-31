#pragma once
// What the question "downloads are still running" says when a window is closed. No GTK here: the dialog is in
// gtk_close_ask.hpp. A file name comes from a web server, so it is shown as one short line of plain text, and the
// names of files from isolated and Tor tabs are not shown at all.

#include "config.hpp"
#include "ui_tabs.hpp"

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace horeyeus::close_guard {

constexpr size_t kNameChars = 60;  // a longer name is cut; the three dots count

struct Running {
    size_t count = 0;          // running downloads of this window
    size_t private_count = 0;  // of these, the ones of isolated and Tor tabs
    size_t paused_lost = 0;    // paused downloads of isolated and Tor tabs: the others are kept for the next start
    std::string only_name;     // set only when exactly one file is running and it is not private
};

// `name` as one line of at most kNameChars characters; a cut name ends in "...".
inline std::string shown_name(const std::string& name) {
    std::string flat = name;
    for (const char* separator : {"\xE2\x80\xA8", "\xE2\x80\xA9"})  // U+2028, U+2029 also break a line
        for (size_t at = flat.find(separator); at != std::string::npos; at = flat.find(separator, at)) flat.replace(at, 3, " ");
    const std::string whole = uitabs::plain_line(flat, kNameChars);
    if (whole == uitabs::plain_line(flat, kNameChars + 1)) return whole;  // nothing was cut
    std::string head = uitabs::plain_line(flat, kNameChars - 2);
    head.erase(head.size() - 3);  // its one-character ellipsis
    return head + "...";
}

inline Running running(const std::vector<DownloadItemInfo>& downloads, const std::set<uint64_t>& private_ids) {
    Running r;
    std::string name;
    for (const auto& d : downloads) {
        if (d.status == "paused" && private_ids.count(d.id)) ++r.paused_lost;
        if (d.status != "downloading" && d.status != "finishing") continue;  // "finishing": the parts are being joined
        ++r.count;
        if (private_ids.count(d.id)) ++r.private_count;
        // Until the place to save is chosen a row holds a stand-in name, which is not the file's name.
        else name = d.dest_path.empty() && d.filename == "perow-download" ? std::string() : d.filename;
    }
    if (r.count == 1 && r.private_count == 0) r.only_name = shown_name(name);
    return r;
}

inline bool must_ask(const Running& r) { return r.count > 0 || r.paused_lost > 0; }

// "" when no paused download is lost.
inline std::string lost_text(const Running& r) {
    if (r.paused_lost == 0) return std::string();
    return r.paused_lost == 1 ? std::string("1 paused download will be lost.") : std::to_string(r.paused_lost) + " paused downloads will be lost.";
}

inline std::string running_heading(const Running& r) {
    if (r.count == 1) return r.private_count ? "1 file from a private tab is still downloading" : "1 file is still downloading";
    return std::to_string(r.count) + (r.private_count == r.count ? " files from private tabs are still downloading" : " files are still downloading");
}

// The sentence about paused downloads stands on a line of its own, so that each is translated by itself.
inline std::string heading(const Running& r) {
    if (r.count == 0) return lost_text(r);
    return r.paused_lost == 0 ? running_heading(r) : running_heading(r) + "\n" + lost_text(r);
}

inline std::string detail(const Running& r) {
    if (r.count == 0) return std::string();  // nothing is running: nothing is stopped
    const std::string stops = r.count == 1 ? "Closing PEROW stops it." : "Closing PEROW stops them.";
    return r.only_name.empty() ? stops : r.only_name + "\n" + stops;
}

}  // namespace horeyeus::close_guard
