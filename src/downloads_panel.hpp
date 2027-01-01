#pragma once
// What the list under the download button shows (by roman a. s. arco). Pure: no browser calls. The words and rules are
// those of the downloads page (download_rows.hpp). Button labels are English; the widget translates them.

#include "downloads_panel_api.hpp"
#include "ui_i18n.hpp"

#include <algorithm>
#include <cstddef>

namespace horeyeus::downloads_panel {

inline constexpr std::size_t kRows = 5;      // how many rows() gives when not told otherwise
inline constexpr int kHeldUnknown = -2;      // Row::percent of a held download without a bar: it is not finished
inline constexpr std::size_t kMaxText = 600; // bytes of a name or a second line; both come from websites
inline constexpr const char* kClearMessage = "dl_clear_done:";

// A text from a website for a plain label: one line of valid UTF-8, at most `max` bytes; the start and the end stay.
inline std::string label_text(const std::string& s, std::size_t max = kMaxText) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            out.push_back(c < 0x20 || c == 0x7f ? ' ' : static_cast<char>(c));
            ++i;
            continue;
        }
        const std::size_t len = (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        bool ok = len != 0 && i + len <= s.size();
        for (std::size_t k = 1; ok && k < len; ++k) ok = (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        if (ok) {
            const unsigned char next = static_cast<unsigned char>(s[i + 1]);
            ok = !(c == 0xE0 && next < 0xA0) && !(c == 0xED && next >= 0xA0) && !(c == 0xF0 && next < 0x90) && !(c == 0xF4 && next >= 0x90);
        }
        if (!ok) {
            out += "\xEF\xBF\xBD";
            ++i;
            continue;
        }
        out.append(s, i, len);
        i += len;
    }
    if (out.size() <= max || max < 16) return out;
    const auto follows = [&out](std::size_t at) { return (static_cast<unsigned char>(out[at]) & 0xC0) == 0x80; };
    std::size_t head = (max - 3) * 2 / 3;
    std::size_t tail = out.size() - (max - 3 - head);
    while (head > 0 && follows(head)) --head;
    while (tail < out.size() && follows(tail)) ++tail;
    return out.substr(0, head) + "\xE2\x80\xA6" + out.substr(tail);
}

// True for a row that "Clear finished" removes.
inline bool is_finished(const Row& row) { return !row.running && row.percent == -1; }

// Whether "Clear finished" can do something: a finished row, or a finished download that is not among the rows.
inline bool can_clear(const std::vector<Row>& list) {
    return std::any_of(list.begin(), list.end(), [](const Row& r) { return is_finished(r) || r.finished_behind; });
}

namespace detail {

inline std::string second_line(const DownloadItemInfo& d, const DownloadLive* live) {
    const download_rows::Words words = download_rows::words(d, live);
    const std::string lead = words.lead.empty() ? std::string() : ui_i18n::say(words.lead);
    const std::string line = words.line.empty() ? std::string() : ui_i18n::say(words.line);
    if (lead.empty()) return line;
    if (line.empty()) return lead;
    return lead + (lead.back() == '.' ? " " : ". ") + line;
}

inline Row row(const DownloadItemInfo& d, const DownloadLive* live) {
    const DownloadState st = download_state(d.status);
    Row r;
    r.id = std::to_string(d.id);
    r.name = label_text(download_rows::shown_name(d));
    r.line = label_text(second_line(d, live));
    r.running = st.kind == "downloading" || st.kind == "finishing";
    const bool held = download_rows::is_held(st.kind);
    const int percent = download_percent(d);
    const bool known = (live && live->total > 0) || percent > 0;
    if (st.kind == "finishing") r.percent = 100;
    else if (r.running) r.percent = known ? percent : -1;
    else if (held) r.percent = known && !(st.kind == "stopped" && d.bytes == 0) ? percent : kHeldUnknown;

    const auto add = [&r](const char* label, const char* message, bool main = false) {
        r.buttons.push_back({label, *message ? message + r.id : std::string(), main});
    };
    const std::string offer = download_rows::offer(st, live);
    if (offer == "resume") {
        add("Resume", "download-resume:", true);
        add("Cancel", "dl_cancel:");
    } else if (offer == "again") {
        add("Start again", "download-retry:", true);
        add("Remove", "dl_cancel:");
    } else if (st.kind == "finishing") {
        add("Cancel", "");  // without a message: shown, but cannot be pressed
    } else if (st.kind == "downloading") {
        if (offer == "pause") add("Pause", "download-pause:", true);
        add("Cancel", "dl_cancel:");
    } else if (st.kind == "completed") {
        const download_rows::OpenKind kind = download_rows::open_kind(d);
        r.warn = kind == download_rows::OpenKind::Ask;
        if (kind != download_rows::OpenKind::Refused) add("Open", "download-open:", true);
        add("Show in folder", "download-show:");
    } else if (st.kind == "failed") {
        add("Try again", "download-retry:", true);
    }
    return r;
}

}  // namespace detail

// `all` is oldest first, as the browser keeps it. Newest first; when there are more than `max`, the unfinished ones (the
// page's group "Downloading") come before the finished ones.
inline std::vector<Row> rows(const std::vector<DownloadItemInfo>& all, const DownloadLiveMap* live, std::size_t max) {
    std::vector<const DownloadItemInfo*> picked;
    const auto take = [&](int group) {  // -1: every one; 1: unfinished; 0: finished
        for (auto it = all.rbegin(); it != all.rend() && picked.size() < max; ++it)
            if (group < 0 || download_rows::is_unfinished(download_state(it->status).kind) == (group == 1)) picked.push_back(&*it);
    };
    if (all.size() <= max) {
        take(-1);
    } else {
        take(1);
        take(0);
    }
    std::vector<Row> out;
    for (const DownloadItemInfo* d : picked) {
        const DownloadLive* now = nullptr;
        if (live) {
            const auto found = live->find(d->id);
            if (found != live->end()) now = &found->second;
        }
        out.push_back(detail::row(*d, now));
    }
    const auto done = [](const DownloadItemInfo& d) { return !download_rows::is_unfinished(download_state(d.status).kind); };
    const bool behind = std::count_if(all.begin(), all.end(), done) >
                        std::count_if(picked.begin(), picked.end(), [&done](const DownloadItemInfo* d) { return done(*d); });
    for (Row& r : out) r.finished_behind = behind;
    return out;
}

inline bool may_open_itself(const When& when) {
    return when.setting && !when.app_window && !when.full_screen && !when.page_in_front && !when.other_popover;
}

}  // namespace horeyeus::downloads_panel
