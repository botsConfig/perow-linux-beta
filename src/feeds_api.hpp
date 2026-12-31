#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace horeyeus::feeds {
struct Entry { std::string id; std::string title; std::string link; std::string text; int64_t time = 0; bool read = false; };
struct Parsed { bool ok = false; std::string title; std::string site; std::vector<Entry> entries; };
Parsed parse(const std::string& body, const std::string& base_url);
std::vector<std::string> find_feed_links(const std::string& html, const std::string& base_url);
struct Feed { std::string url; std::string title; int64_t tried = 0; std::string error; };
std::vector<Feed> feeds(const std::string& data_root);
std::string add(const std::string& data_root, const std::string& url, const std::string& title);
std::string remove(const std::string& data_root, const std::string& url);
void store(const std::string& data_root, const std::string& url, const Parsed& got, const std::string& error, int64_t now);
void mark_read(const std::string& data_root, const std::string& url, const std::string& id);
}

#if __has_include("feed_parse.hpp")
#include "feed_parse.hpp"
#endif
#if __has_include("feeds_store.hpp")
#include "feeds_store.hpp"
#endif
