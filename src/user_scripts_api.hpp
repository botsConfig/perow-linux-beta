#pragma once

#include <string>
#include <vector>

namespace horeyeus::user_scripts {
struct Script { std::string id; std::string name; std::string code; bool on = false; bool by_hand = false; bool at_start = false; std::vector<std::string> allow; std::vector<std::string> block; };
std::vector<Script> all(const std::string& data_root);
std::string add(const std::string& data_root, const std::string& text, std::string& id_out);
std::string set_on(const std::string& data_root, const std::string& id, bool on);
std::string remove(const std::string& data_root, const std::string& id);
}

#if __has_include("user_scripts.hpp")
#include "user_scripts.hpp"
#endif
