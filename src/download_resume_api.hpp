#pragma once
// Pause and continue of a download (by roman a. s. arco): what the browser asks of the pure part.

#include <cstdint>
#include <map>
#include <string>

namespace horeyeus::download_resume {
struct Facts { bool ok = false; uint64_t total = 0; std::string validator; };
Facts facts_of(const std::map<std::string, std::string>& headers_lower_case, uint64_t length);
std::string range_header(uint64_t have);
bool accept_answer(int status, const std::string& content_range, uint64_t have, uint64_t total);
std::string join_parts(const std::string& first, const std::string& second, const std::string& final_path, uint64_t total);
}

#if __has_include("download_resume.hpp")
#include "download_resume.hpp"
#endif
