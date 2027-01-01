#pragma once
#include "config.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace horeyeus::home_day {
struct Article { std::string feed, id, title, link, site; std::int64_t time = 0; };
struct Read { std::string url, title; int minutes = 0; };
struct Day { std::string data_root; bool is_private = false, follows = false; std::vector<Article> articles; std::int64_t loaded = 0; std::vector<Read> read; };
struct Answer { bool known = false; std::string script; };  // script: the call for the page, "" = none
std::function<Day()>& source();
std::vector<Article> newest(const std::string& data_root, std::size_t max);
std::string date_html(const UserConfig& cfg);
std::string cards_html(const UserConfig& cfg, std::int64_t now);
std::string cards_html(const UserConfig& cfg, std::int64_t now, const Day& day);
Answer handle(const std::string& data_root, const std::string& message, std::int64_t now);
}

#if __has_include("home_day.hpp")
#include "home_day.hpp"
#endif
