#pragma once
#include <cstdint>
#include <string>

namespace horeyeus::playing {
struct Info { bool ok = false, video = false, paused = false, ended = false, foreign = false; std::string title, artist; bool unfilled = false; };
struct Since { std::int64_t started = 0, silent = 0; bool heard = false; };  // milliseconds, 0 = not
struct Size { int w = 0, h = 0; };  // 0 x 0 = no room
std::string info_script();
std::string play_script(bool play);
Info parse_info(const std::string& json);
bool listed(const Since& since, const Info& info, std::int64_t now);
bool ask_again(const Since& since, const Info& info, std::int64_t now, bool list_open);
Size box_size(int area_w, int area_h, int window_w);
}

#if __has_include("playing.hpp")
#include "playing.hpp"
#endif
