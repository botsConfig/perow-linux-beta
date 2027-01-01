#pragma once
// The rows of the list under the download button on Windows and macOS (by roman a. s. arco). Pure: the shared rows,
// without "Open" for the files the system can run that the shared list of programs does not name.

#include "downloads_panel_api.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

namespace horeyeus::download_panel_rows {

inline std::string lower_ending(std::string ext) {
    for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return ext;
}

// What macOS runs, installs or follows when it is opened, beyond the common list below.
inline bool mac_risky_download_extension(const std::string& ext) {
    const std::string e = lower_ending(ext);
    static const char* const kRisky[] = {".app", ".command", ".dmg", ".pkg", ".mpkg", ".scpt", ".scptd", ".applescript",
                                         ".workflow", ".action", ".tool", ".terminal", ".zsh", ".bash", ".csh", ".ksh",
                                         ".prefpane", ".saver", ".osax", ".mobileconfig", ".inetloc", ".fileloc", ".webloc"};
    for (const char* r : kRisky) if (e == r) return true;
    return false;
}

// A download file that must never be started from the downloads page or list (programs and scripts).
inline bool risky_download_extension(const std::string& ext) {
    const std::string e = lower_ending(ext);
    static const char* const kRisky[] = {".exe", ".bat", ".cmd", ".com", ".scr", ".ps1", ".msi", ".vbs", ".js", ".jse", ".wsf",
                                         ".lnk", ".reg", ".hta", ".jar", ".cpl", ".sh", ".run", ".bin", ".appimage", ".desktop", ".command"};
    for (const char* r : kRisky) if (e == r) return true;
#if defined(__APPLE__)
    if (mac_risky_download_extension(e)) return true;
#endif
    return false;
}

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
            (!risky_download_extension(ending(found->dest_path)) && !risky_download_extension(ending(found->filename))))
            continue;
        row.warn = false;
        row.buttons.erase(std::remove_if(row.buttons.begin(), row.buttons.end(),
                                         [](const downloads_panel::Button& b) { return b.message.rfind("download-open:", 0) == 0; }),
                          row.buttons.end());
    }
    return out;
}

}  // namespace horeyeus::download_panel_rows
