#pragma once
// What the side panel's rows are made from, for every port: the browser's own bookmarks, history and reading list, and
// how to tell that they or the look changed. The page and its rules are side_panel.hpp. by roman a. s. arco

#include "bookmarks.hpp"
#include "page_finish.hpp"
#include "privacy_manager.hpp"
#include "reading_list.hpp"
#include "side_panel.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::side_panel {

// All rows of a section; history oldest first, as pick() takes it.
inline std::vector<Row> rows_of(const std::string& section, const BookmarkManager& bookmarks, const PrivacyManager& privacy,
                                const ReadingList& reading,
                                const std::function<std::string(const std::string&)>& history_title) {
    std::vector<Row> out;
    if (section == "bookmarks") {
        for (const PageBookmark& b : bookmarks.page_bookmarks()) {
            Row r;
            r.kind = "bookmark"; r.url = b.url; r.title = b.title; r.group = b.folder; r.tags = b.tags;
            out.push_back(std::move(r));
        }
    } else if (section == "history") {
        const std::vector<std::string>& urls = privacy.history();
        for (std::size_t i = 0; i < urls.size(); ++i) {
            Row r;
            r.kind = "history"; r.url = urls[i]; r.title = history_title(urls[i]); r.time = privacy.history_time(i);
            out.push_back(std::move(r));
        }
    } else if (section == "reading") {
        for (const ReadingItem& it : reading.items()) {
            Row r;
            r.kind = "reading"; r.url = it.url; r.title = it.title; r.time = it.added; r.read = it.read;
            r.minutes = reading_minutes(it.words);
            out.push_back(std::move(r));
        }
    }
    return out;
}

// What the list of `section` is made from, found out without going through it: counts, the last visit, file times and
// the day (for "Today"). Another text means the list may be another one. `titles`: page titles that came so far.
inline std::string list_stamp(const std::string& section, std::int64_t now, const BookmarkManager& bookmarks,
                              const PrivacyManager& privacy, const ReadingList& reading, std::uint64_t titles) {
    std::string out = section + ' ' + std::to_string(history_floor_div(now + history_local_utc_offset_sec(now), 86400));
    auto file = [&](const std::filesystem::path& p) {
        std::error_code ec;
        const auto size = std::filesystem::file_size(p, ec);
        if (!ec) out += ' ' + std::to_string(size);
        const auto at = std::filesystem::last_write_time(p, ec);
        if (!ec) out += ' ' + std::to_string(static_cast<long long>(at.time_since_epoch().count()));
    };
    if (section == "bookmarks") {
        out += ' ' + std::to_string(bookmarks.page_bookmarks().size());
        file(std::filesystem::path(bookmarks.storage_dir()) / "bookmarks.tsv");
    } else if (section == "history") {
        const std::vector<std::string>& urls = privacy.history();
        out += ' ' + std::to_string(urls.size()) + ' ' + std::to_string(titles);
        if (!urls.empty()) out += ' ' + std::to_string(privacy.history_time(urls.size() - 1)) + ' ' + urls.back();
    } else if (section == "reading") {
        out += ' ' + std::to_string(reading.items().size()) + ' ' + std::to_string(reading.unread_count());
        file(reading.file_path());
        file(reading.words_path());
    }
    return out;
}

// Colours, fonts, language, scale and corners are baked into the page: told from the settings, not by building it.
inline std::string look_key(const UserConfig& c) {
    const beta::Preset* p = reskin_with_corners(c);
    return page_vars_css(c.palette()) + page_text_css(c) + (p ? reskin_radius_css(*p) : std::string()) + '\n' + c.ui_language +
           '\n' + c.corner_style + '\n' + std::to_string(c.ui_scale);
}

// The width of the panel in design pixels, whatever was remembered or dragged to.
inline int clamp_width(int width) { return std::clamp(width, 240, 480); }

// A window narrower than this (design pixels) has no room for the panel.
inline constexpr int kMinWindowWidth = 700;

}  // namespace horeyeus::side_panel
