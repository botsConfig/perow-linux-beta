#pragma once
// Pause and continue of a download (by roman a. s. arco): the decisions that need no browser. Whether a download can be
// continued, what the second request asks for, whether the answer continues the same file, and how the two parts become
// the file. Every header value comes from a web server and is checked here.

#include "download_resume_api.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

namespace horeyeus::download_resume {

inline constexpr std::size_t kValidatorChars = 256;  // a longer ETag or date is not used

// Names beside the destination: what was loaded before the break, and what the second request loads. WebKit's own
// "<destination>.wkdownload" is not used for either: the engine deletes it.
inline std::string part_path(const std::string& destination) { return destination + ".perow-part"; }
inline std::string rest_path(const std::string& destination) { return destination + ".perow-rest"; }

// A header value without the blanks around it, in lower case where asked; "" when the header is not there.
inline std::string header_value(const std::map<std::string, std::string>& headers, const char* name, bool lower) {
    const auto it = headers.find(name);
    if (it == headers.end()) return std::string();
    const std::size_t from = it->second.find_first_not_of(" \t");
    if (from == std::string::npos) return std::string();
    std::string out = it->second.substr(from, it->second.find_last_not_of(" \t") - from + 1);
    if (lower)
        for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

// True for a value that can be kept and sent back in a request header.
inline bool usable_validator(const std::string& v) {
    if (v.empty() || v.size() > kValidatorChars) return false;
    return std::none_of(v.begin(), v.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7f; });
}

// What the answer's headers allow. validator is the strong ETag, else Last-Modified, else "": it is the If-Range value,
// and it is filled also when ok is false, so that the second answer (which need not say "Accept-Ranges") can be compared
// with the first. ok: the server takes ranges, the length is known, the body is not encoded and there is a validator.
inline Facts facts_of(const std::map<std::string, std::string>& headers_lower_case, uint64_t length) {
    Facts f;
    f.total = length;
    const std::string etag = header_value(headers_lower_case, "etag", false);
    const bool weak = etag.rfind("W/", 0) == 0 || etag.rfind("w/", 0) == 0;
    const std::string modified = header_value(headers_lower_case, "last-modified", false);
    if (!weak && usable_validator(etag)) f.validator = etag;
    else if (usable_validator(modified)) f.validator = modified;
    bool ranges = false;
    const std::string accept = header_value(headers_lower_case, "accept-ranges", true) + ",";
    for (std::size_t from = 0, comma = accept.find(','); comma != std::string::npos; from = comma + 1, comma = accept.find(',', from)) {
        std::string one = accept.substr(from, comma - from);
        one.erase(std::remove_if(one.begin(), one.end(), [](char c) { return c == ' ' || c == '\t'; }), one.end());
        ranges = ranges || one == "bytes";
    }
    const std::string encoding = header_value(headers_lower_case, "content-encoding", true);
    f.ok = ranges && length > 0 && (encoding.empty() || encoding == "identity") && !f.validator.empty();
    return f;
}

// The Range value that asks for everything after the first `have` bytes.
inline std::string range_header(uint64_t have) { return "bytes=" + std::to_string(have) + "-"; }

// True only for an answer that carries exactly the missing bytes of a file of `total` bytes.
inline bool accept_answer(int status, const std::string& content_range, uint64_t have, uint64_t total) {
    if (status != 206 || have >= total) return false;
    const std::string got = header_value({{"content-range", content_range}}, "content-range", true);
    return got == "bytes " + std::to_string(have) + "-" + std::to_string(total - 1) + "/" + std::to_string(total);
}

// Gives a whole part its final name, without ever replacing a file; the part name goes. False: nothing was changed.
inline bool publish_part(const std::string& part, const std::string& final_path) {
    namespace fs = std::filesystem;
    if (final_path.empty()) return false;
    std::error_code ec;
    // A second name fails when the final name is taken; a rename would replace that file.
    fs::create_hard_link(part, final_path, ec);
    if (!ec) {
        fs::remove(part, ec);
        return true;
    }
    if (fs::exists(fs::symlink_status(final_path, ec))) return false;
    fs::rename(part, final_path, ec);  // a file system without hard links
    return !ec;
}

// Appends `second` to `first` and gives the result the name `final_path`; `second` is then removed. "" = done, else the
// message. Nothing is changed unless the two sizes add up to `total` and `first` has one name only, an existing file is
// never overwritten, and after a failure both parts are as before. A part that already holds everything is not cut.
inline std::string join_parts(const std::string& first, const std::string& second, const std::string& final_path, uint64_t total) {
    namespace fs = std::filesystem;
    const std::string failed = "The parts could not be put together.";
    const fs::path head(first), tail(second), whole(final_path);
    std::error_code ec;
    if (!fs::is_regular_file(head, ec) || !fs::is_regular_file(tail, ec) || fs::equivalent(head, tail, ec) || ec) return failed;
    const auto head_size = fs::file_size(head, ec);
    if (ec || fs::hard_link_count(head, ec) != 1 || ec) return failed;
    const auto tail_size = fs::file_size(tail, ec);
    if (ec || head_size > total || tail_size != total - head_size) return failed;
    if (fs::exists(fs::symlink_status(whole, ec))) return failed;

    bool ok = false;
    {
        std::ifstream in(tail, std::ios::binary);
        std::ofstream out(head, std::ios::binary | std::ios::app);
        if (in && out) {
            std::vector<char> block(1 << 16);
            while (out && in) {
                in.read(block.data(), static_cast<std::streamsize>(block.size()));
                out.write(block.data(), in.gcount());
            }
            out.close();
            ok = !in.bad() && !out.fail();
        }
    }
    ok = ok && fs::file_size(head, ec) == total && !ec;
    ok = ok && publish_part(first, final_path);
    if (!ok) {
        const auto now = fs::file_size(head, ec);
        if (!ec && now != total && fs::hard_link_count(head, ec) == 1) fs::resize_file(head, head_size, ec);
        return failed;
    }
    fs::remove(tail, ec);
    return std::string();
}

}  // namespace horeyeus::download_resume
