#pragma once
// The rows of the list under the download button on Windows (by roman a. s. arco). Pure: the shared rows, without
// "Open" for the files Windows can run that the shared list of programs does not name.

#include "downloads_panel_api.hpp"
#include "port_win_part3.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace horeyeus::win_download_rows {

// The ending of a file name with its dot, "" without one.
inline std::string ending(const std::string& name) {
    const size_t dot = name.rfind('.');
    const size_t slash = name.find_last_of("/\\");
    return dot == std::string::npos || (slash != std::string::npos && dot < slash) ? std::string() : name.substr(dot);
}

inline std::vector<downloads_panel::Row> rows(const std::vector<DownloadItemInfo>& all, const DownloadLiveMap* live,
                                              std::size_t max = 5) {
    std::vector<downloads_panel::Row> out = downloads_panel::rows(all, live, max);
    for (downloads_panel::Row& row : out) {
        const auto found = std::find_if(all.begin(), all.end(), [&row](const DownloadItemInfo& d) { return std::to_string(d.id) == row.id; });
        if (found == all.end() ||
            (!p3win::risky_download_extension(ending(found->dest_path)) && !p3win::risky_download_extension(ending(found->filename))))
            continue;
        row.warn = false;
        row.buttons.erase(std::remove_if(row.buttons.begin(), row.buttons.end(),
                                         [](const downloads_panel::Button& b) { return b.message.rfind("download-open:", 0) == 0; }),
                          row.buttons.end());
    }
    return out;
}

}  // namespace horeyeus::win_download_rows
