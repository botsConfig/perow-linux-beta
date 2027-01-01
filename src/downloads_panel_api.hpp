#pragma once
#include "builtin_extra_pages.hpp"

#include <string>
#include <vector>

namespace horeyeus::downloads_panel {
struct Button { std::string label, message; bool main = false; };
struct Row { std::string id, name, line; int percent = -1; bool running = false, warn = false; std::vector<Button> buttons; bool finished_behind = false; };
struct When { bool setting = true, app_window = false, full_screen = false, page_in_front = false, other_popover = false; };
std::vector<Row> rows(const std::vector<DownloadItemInfo>& all, const DownloadLiveMap* live, std::size_t max = 5);
bool may_open_itself(const When& when);
}

#if __has_include("downloads_panel.hpp")
#include "downloads_panel.hpp"
#endif
