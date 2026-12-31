#pragma once
// Highlights and notes on web pages: the interface between the store with its page and the browser (by roman a. s. arco).

#include "config.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace horeyeus::highlights {
struct Mark { std::string id, url, title, text, before, after, note, color; int64_t at = 0; bool missing = false; };
std::string page_key(const std::string& url);            // "" when nothing may be stored
std::vector<Mark> read(const std::string& data_dir);
bool readable(const std::string& data_dir);  // false: the file exists but cannot be read
std::string add(const std::string& data_dir, Mark mark);  // "" or a message for the user
std::string change(const std::string& data_dir, const std::string& id, const std::string& what, const std::string& value);
bool remove(const std::string& data_dir, const std::string& id);   // id "*": all
size_t forget_host(const std::string& data_dir, const std::string& host);
std::string selection_script();                           // JSON {text,before,after} of the selection
std::string show_script(const std::vector<Mark>& marks, const std::string& scroll_to_id);  // JSON list of missing ids
std::string style_sheet();
std::string page_html(const UserConfig& cfg, const std::vector<Mark>& marks, const std::string& open_id, bool readable);
std::string markdown(const std::vector<Mark>& marks);
}

#if __has_include("highlights.hpp")
#include "highlights.hpp"
#include "highlights_page.hpp"
#endif
