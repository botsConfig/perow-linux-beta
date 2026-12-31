#pragma once
#include <optional>
#include <string>
#include <vector>

namespace horeyeus::history_select {
std::optional<std::vector<std::string>> parse_urls(const std::string& json);
std::optional<std::string> parse_host(const std::string& json);
}

#if __has_include("history_select.hpp")
#include "history_select.hpp"
#endif
