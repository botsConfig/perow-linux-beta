// src/suggest_look_api.hpp
#pragma once
#include "config.hpp"
#include "history_suggest.hpp"

#include <string>
#include <vector>

namespace horeyeus::suggest_look {
struct Text { std::string title, address, tooltip; };  // plain
struct Engine { std::string name, value; };            // "Wikipedia", "w rust"
Text text(const Suggestion& row, const std::string& known_title);
std::string markup(const std::string& plain, const std::string& typed);
std::vector<Engine> engines(const UserConfig& cfg, const std::string& typed);
}

#if __has_include("suggest_look.hpp")
#include "suggest_look.hpp"
#endif
