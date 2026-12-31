#pragma once

#include <string>
#include <vector>

namespace horeyeus::site_apps {
struct App { std::string id; std::string name; std::string url; };
std::vector<App> list();
std::string create(const std::string& name, const std::string& url, const std::string& icon_png, std::string& id_out);
std::string remove(const std::string& id);
bool valid_url(const std::string& url);
std::string id_for_url(const std::string& url);
}

#if __has_include("site_apps.hpp")
#include "site_apps.hpp"
#endif
