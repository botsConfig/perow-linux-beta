#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace horeyeus::site_apps {
struct App { std::string id; std::string name; std::string url; std::string profile = "main"; };
std::vector<App> list();
std::string create(const std::string& name, const std::string& url, const std::string& icon_png, std::string& id_out,
                   bool* updated = nullptr);  // updated: the app was there already
std::string remove(const std::string& id);
bool valid_url(const std::string& url);
std::string id_for_url(const std::string& url);  // of the active profile
std::string id_for(const std::string& url, const std::string& profile);
bool remove_profile(const std::filesystem::path& apps_dir, const std::filesystem::path& data_dir_of_profile,
                    const std::string& profile);
}

#if __has_include("site_apps.hpp")
#include "site_apps.hpp"
#endif
