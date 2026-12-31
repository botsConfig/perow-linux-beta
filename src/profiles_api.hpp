#pragma once
// Browser profiles (by roman a. s. arco): what the window side and the page call.

#include <string>
#include <vector>

namespace horeyeus::profiles {
struct Profile { std::string id; std::string name; bool active = false; bool in_use = false; };
std::vector<Profile> list(const std::string& base_root);
std::string create(const std::string& base_root, const std::string& name, std::string& id_out);
std::string rename(const std::string& base_root, const std::string& id, const std::string& name);
std::string remove(const std::string& base_root, const std::string& id);
std::string active_id();
std::string active_name();
std::string base_root();
}

#if __has_include("profiles.hpp")
#include "profiles.hpp"
#endif
