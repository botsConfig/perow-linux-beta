#pragma once
#include "config.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace horeyeus::side_panel {
struct Row { std::string kind, url, title, group, tags; std::int64_t time = 0; bool read = false; int minutes = 0; };
struct List { bool ok = false; std::string section, query; std::uint64_t number = 0; };
struct Act { bool ok = false; std::string url; bool flag = false; };  // flag: "tab" or "read"
std::string page_html(const UserConfig& cfg);
List parse_list(const std::string& json);
Act parse_act(const std::string& json);
std::vector<Row> pick(const List& list, std::vector<Row> all, std::int64_t now, bool& more);
std::string answer_script(const List& list, const std::vector<Row>& rows, bool more);
}

#if __has_include("side_panel.hpp")
#include "side_panel.hpp"
#endif
