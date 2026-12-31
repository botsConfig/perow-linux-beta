#pragma once
// Small pure string helpers of the Linux port: trimming, addresses, a tiny JSON reader, cookie domains.

#include "passkeys.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>

namespace fs = std::filesystem;

namespace horeyeus {

static std::string trim_ws(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    size_t j = s.size();
    while (j > i && std::isspace(static_cast<unsigned char>(s[j - 1]))) --j;
    return s.substr(i, j - i);
}

inline std::string origin_of_url(const std::string& raw) {
    size_t pos = raw.find("://");
    if (pos == std::string::npos) return {};
    size_t start = pos + 3;
    size_t end = raw.find_first_of("/?#", start);
    std::string host = (end == std::string::npos) ? raw.substr(start) : raw.substr(start, end - start);
    std::string scheme = raw.substr(0, pos);
    for (char& c : scheme) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (char& c : host) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (host.empty()) return {};
    return scheme + "://" + host;
}

inline std::string path_to_file_uri(const fs::path& p) {
    std::string s = fs::absolute(p).generic_string();
    std::string out = "file://";
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            char buf[4];
            std::snprintf(buf, sizeof(buf), "%%%02X", static_cast<unsigned int>(c));
            out += buf;
        }
    }
    return out;
}

inline std::string strip_ctrl_chars(std::string s) {
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) {
        return c < 0x20 || c == 0x7f;
    }), s.end());
    return s;
}

inline std::string extract_json_string_field(const std::string& json, const std::string& key) {
    const std::string pat = "\"" + key + "\"";
    size_t k = json.find(pat);
    if (k == std::string::npos) return {};
    size_t col = json.find(':', k + pat.size());
    if (col == std::string::npos) return {};
    size_t i = col + 1;
    while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
    if (i >= json.size() || json[i] != '"') return {};
    ++i;
    std::string val;
    while (i < json.size()) {
        char ch = json[i++];
        if (ch == '\\' && i < json.size()) {
            char esc = json[i++];
            if (esc == 'n') val.push_back('\n');
            else if (esc == 'r') val.push_back('\r');
            else if (esc == 't') val.push_back('\t');
            else val.push_back(esc);
        } else if (ch == '"') {
            return val;
        } else {
            val.push_back(ch);
        }
    }
    return {};
}

inline int extract_json_int_field(const std::string& json, const std::string& key, int fallback = 0) {
    const std::string pat = "\"" + key + "\"";
    size_t k = json.find(pat);
    if (k == std::string::npos) return fallback;
    size_t col = json.find(':', k + pat.size());
    if (col == std::string::npos) return fallback;
    size_t i = col + 1;
    while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
    size_t j = i;
    if (j < json.size() && (json[j] == '-' || json[j] == '+')) ++j;
    while (j < json.size() && std::isdigit(static_cast<unsigned char>(json[j]))) ++j;
    if (j == i) return fallback;
    try { return std::stoi(json.substr(i, j - i)); } catch (...) { return fallback; }
}

// Collects the string members of a JSON object text ("" for anything else: not an object, other value types, too deep).
static bool json_string_members(const std::string& payload, std::map<std::string, std::string>& out, size_t max_bytes = 4096) {
    passkeys::Json j;
    if (payload.size() > max_bytes || !passkeys::json_parse(payload, j, 4) || !j.is_object()) return false;
    for (const auto& m : j.members) {
        if (!m.second.is_string()) return false;
        out[m.first] = m.second.string;
    }
    return true;
}

static bool session_url_ok(const std::string& u) {
    return u.size() < 4096 && (u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0);
}

// Cookie manager. The site key of a cookie is its domain without leading dots and "www.", lower-case.
static std::string cookie_site_key(const char* domain) {
    std::string d = domain ? domain : "";
    while (!d.empty() && d.front() == '.') d.erase(d.begin());
    for (auto& ch : d) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (d.rfind("www.", 0) == 0) d.erase(0, 4);
    return d;
}
static bool cookie_domain_under(const std::string& key, const std::string& site) {
    return key == site || (key.size() > site.size() && key.compare(key.size() - site.size(), site.size(), site) == 0 &&
                           key[key.size() - site.size() - 1] == '.');
}

inline std::string ascii_upper(std::string s) {
    for (char& ch : s) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u < 0x80) ch = static_cast<char>(std::toupper(u));
    }
    return s;
}

}  // namespace horeyeus
