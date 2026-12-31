#pragma once
// HTTPS-only mode (by roman a. s. arco): what the settings side offers to the browser.

#include "config.hpp"

#include <set>
#include <string>

namespace horeyeus::https_only {
using Hosts = std::set<std::string>;
bool applies(const UserConfig& cfg, const std::string& url, const Hosts& allowed_now, bool private_tab);
std::string secure_form(const std::string& http_url);   // "" when not http
bool no_secure_version(const std::string& error_domain, int code, const std::string& message);
std::string page_html(const UserConfig& cfg, const std::string& http_url);
bool remember(UserConfig& cfg, const std::string& host);  // false: invalid or full
}

#if __has_include("https_only.hpp")
#include "https_only.hpp"
#endif
