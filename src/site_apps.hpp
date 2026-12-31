#pragma once
// Websites as apps (by roman a. s. arco): the entry of an app in the program menu of the desktop, a
// perow-app-<id>.desktop file. Names and addresses come from websites, so every value is checked and escaped by the
// Desktop Entry rules. Only files PEROW wrote itself (X-Perow-App=1) are ever listed, replaced or removed. No GTK: the
// rules and the files are unit-tested.
//
// An app belongs to the browser profile it was made in. The id depends on that profile and the address, so that a window
// started with --app=<address> finds its own entry. The program name of that window (and StartupWMClass of the entry) is
// wm_class(id).

#include "config.hpp"
#include "favicon_cache.hpp"
#include "platform.hpp"
#include "profiles.hpp"
#include "site_apps_api.hpp"
#include "text_util.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace horeyeus::site_apps {

constexpr std::size_t kMaxName = 40;           // characters
constexpr std::size_t kMaxUrl = 2048;          // bytes
constexpr std::size_t kMaxEntryBytes = 32768;  // a bigger file is not one of ours

constexpr const char* kNoName = "Enter a name.";
constexpr const char* kBadAddress = "The address must start with https:// or http://.";
constexpr const char* kNotWritten = "The entry could not be written to the program menu.";
constexpr const char* kNotRemoved = "The entry could not be removed from the program menu.";

// ==================== TEXT RULES ====================
namespace detail {

// The code point at s[i] with i moved past it, or -1 (and i moved by one byte) when the bytes are not UTF-8.
inline long next_cp(const std::string& s, std::size_t& i) {
    const unsigned char a = static_cast<unsigned char>(s[i]);
    int more = 0;
    long cp = a, least = 0;
    if (a >= 0x80) {
        if ((a & 0xE0) == 0xC0) { more = 1; cp = a & 0x1F; least = 0x80; }
        else if ((a & 0xF0) == 0xE0) { more = 2; cp = a & 0x0F; least = 0x800; }
        else if ((a & 0xF8) == 0xF0) { more = 3; cp = a & 0x07; least = 0x10000; }
        else { ++i; return -1; }
    }
    if (i + static_cast<std::size_t>(more) >= s.size()) { ++i; return -1; }
    for (int k = 1; k <= more; ++k) {
        const unsigned char c = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
        if ((c & 0xC0) != 0x80) { ++i; return -1; }
        cp = (cp << 6) | (c & 0x3F);
    }
    if (cp < least || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { ++i; return -1; }
    i += static_cast<std::size_t>(more) + 1;
    return cp;
}

inline bool is_control(long cp) { return cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || cp == 0x2028 || cp == 0x2029; }

// UTF-8 without control characters.
inline bool plain_text(const std::string& s) {
    for (std::size_t i = 0; i < s.size();) {
        const long cp = next_cp(s, i);
        if (cp < 0 || is_control(cp)) return false;
    }
    return true;
}

inline char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

struct Address {
    std::string scheme, host, port, rest;  // host with the brackets of IPv6; rest starts with / \ ? # or is empty
};

// An http(s) address taken apart. A user name and password are left out: they never belong into a file.
inline bool split(const std::string& url, Address& out) {
    if (url.empty() || url.size() > kMaxUrl || !plain_text(url)) return false;
    std::string head = url.substr(0, 8);
    for (char& c : head) c = lower(c);
    std::size_t from = 0;
    if (head.compare(0, 8, "https://") == 0) { out.scheme = "https"; from = 8; }
    else if (head.compare(0, 7, "http://") == 0) { out.scheme = "http"; from = 7; }
    else return false;
    std::size_t end = url.find_first_of("/\\?#", from);
    if (end == std::string::npos) end = url.size();
    std::string auth = url.substr(from, end - from);
    const std::size_t at = auth.rfind('@');
    if (at != std::string::npos) auth.erase(0, at + 1);
    std::size_t host_end = 0;
    if (!auth.empty() && auth[0] == '[') {
        const std::size_t close = auth.find(']');
        if (close == std::string::npos || close < 2) return false;
        if (auth.substr(1, close - 1).find_first_not_of("0123456789abcdefABCDEF:.") != std::string::npos) return false;
        host_end = close + 1;
    } else {
        host_end = std::min(auth.find(':'), auth.size());
        if (auth.substr(0, host_end).find_first_of(" \"<>[]^`{|}%") != std::string::npos) return false;
    }
    out.host = auth.substr(0, host_end);
    if (out.host.empty()) return false;
    for (char& c : out.host) c = lower(c);
    out.port.clear();
    if (host_end < auth.size()) {
        if (auth[host_end] != ':') return false;
        out.port = auth.substr(host_end + 1);
        if (out.port.size() > 5 || out.port.find_first_not_of("0123456789") != std::string::npos) return false;
        if (!out.port.empty() && std::stol(out.port) > 65535) return false;
    }
    out.rest = url.substr(end);
    return true;
}

}  // namespace detail

inline bool valid_url(const std::string& url) {
    detail::Address a;
    return detail::split(url, a);
}

// The same address always spelled the same way: scheme and host in small letters, no user name, "/" when there is no
// path. "" when the address is not valid.
inline std::string canonical_url(const std::string& url) {
    detail::Address a;
    if (!detail::split(url, a)) return "";
    std::string out = a.scheme + "://" + a.host;
    if (!a.port.empty()) out += ":" + a.port;
    if (a.rest.empty() || a.rest[0] == '?' || a.rest[0] == '#') out += "/";
    return out + a.rest;
}

// The host of a valid address, in small letters; "" otherwise.
inline std::string host_name(const std::string& url) {
    detail::Address a;
    return detail::split(url, a) ? a.host : std::string();
}

// "<host>-<16 hex digits>": small letters, digits and '-' only. The digits come from the address for Main, and from the
// profile and the address for every other one.
inline std::string id_for(const std::string& url, const std::string& profile) {
    const std::string full = canonical_url(url);
    if (full.empty()) return "";
    std::string slug;
    for (char c : host_name(full)) {
        const bool keep = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (keep) slug.push_back(c);
        else if (!slug.empty() && slug.back() != '-') slug.push_back('-');
        if (slug.size() >= 30) break;
    }
    while (!slug.empty() && slug.back() == '-') slug.pop_back();
    if (slug.empty()) slug = "app";
    return slug + "-" + favicon_cache::hash_name(profile == profiles::kMainId ? full : profile + "\n" + full);
}

inline std::string id_for_url(const std::string& url) { return id_for(url, profiles::active_id()); }

inline bool valid_id(const std::string& id) {
    if (id.empty() || id.size() > 100 || id[0] == '-') return false;
    return id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos;
}

// Control characters and line breaks become spaces, runs of spaces one space, at most kMaxName characters.
inline std::string clean_name(const std::string& name) {
    std::string out;
    std::size_t count = 0;
    bool space = false;
    for (std::size_t i = 0; i < name.size() && count < kMaxName;) {
        const std::size_t from = i;
        const long cp = detail::next_cp(name, i);
        if (cp < 0) continue;
        if (cp == ' ' || detail::is_control(cp)) {
            space = !out.empty();
            continue;
        }
        if (turns_text(static_cast<unsigned long>(cp))) continue;  // a name never turns the text around it
        if (space) {
            if (count + 1 >= kMaxName) break;
            out.push_back(' ');
            ++count;
            space = false;
        }
        out.append(name, from, i - from);
        ++count;
    }
    return out;
}

// ==================== THE ENTRY FILE ====================
// A value of type string: the backslash escapes there, so it is doubled; line breaks and tabs have their own.
inline std::string escape_value(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c == ' ' && i == 0) out += "\\s";
        else out.push_back(c);
    }
    return out;
}

inline std::string unescape_value(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 == s.size()) { out.push_back(s[i]); continue; }
        const char c = s[++i];
        if (c == '\\') out.push_back('\\');
        else if (c == 'n') out.push_back('\n');
        else if (c == 'r') out.push_back('\r');
        else if (c == 't') out.push_back('\t');
        else if (c == 's') out.push_back(' ');
        else { out.push_back('\\'); out.push_back(c); }
    }
    return out;
}

// One argument of Exec: in double quotes with '"', '`', '$' and '\' escaped and '%' doubled, then escaped once more
// as a value of type string.
inline std::string exec_argument(const std::string& arg) {
    std::string quoted = "\"";
    for (char c : arg) {
        if (c == '"' || c == '`' || c == '$' || c == '\\') quoted.push_back('\\');
        if (c == '%') quoted.push_back('%');
        quoted.push_back(c);
    }
    quoted.push_back('"');
    return escape_value(quoted);
}

inline std::string wm_class(const std::string& id) { return "perow-app-" + id; }
inline std::string file_name(const std::string& id) { return wm_class(id) + ".desktop"; }

// The text of the entry. `name` is cleaned and `url` canonical already; `icon` is a file path or an icon name. "" when
// `profile` is not a profile id: nothing else ever goes into Exec.
inline std::string desktop_entry(const std::string& id, const std::string& name, const std::string& url, const std::string& icon,
                                 const std::string& profile = profiles::kMainId) {
    if (!profiles::valid_id(profile)) return "";
    const std::string option = profiles::profile_option(profile);  // "" for Main
    std::ostringstream out;
    out << "[Desktop Entry]\n"
        << "Version=1.0\n"
        << "Type=Application\n"
        << "Name=" << escape_value(name) << "\n"
        << "Exec=perow-launcher " << option << (option.empty() ? "" : " ") << exec_argument("--app=" + url) << "\n"
        << "TryExec=perow-launcher\n"
        << "Icon=" << escape_value(icon) << "\n"
        << "Terminal=false\n"
        << "Categories=Network;\n"
        << "StartupWMClass=" << wm_class(id) << "\n"
        << "X-Perow-App=1\n"
        << "X-Perow-App-URL=" << escape_value(url) << "\n";
    if (!option.empty()) out << "X-Perow-App-Profile=" << profile << "\n";
    return out.str();
}

// Name, address and profile of an entry PEROW wrote; false for every other text.
inline bool parse_entry(const std::string& text, App& out) {
    std::istringstream in(text);
    std::string line, name, url, mark, exec, profile = profiles::kMainId;
    bool inside = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line[0] == '[') { inside = line == "[Desktop Entry]"; continue; }
        if (!inside) continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "Name") name = unescape_value(value);
        else if (key == "X-Perow-App") mark = value;
        else if (key == "X-Perow-App-URL") url = unescape_value(value);
        else if (key == "X-Perow-App-Profile") profile = value;
        else if (key == "Exec") exec = value;
    }
    name = clean_name(name);
    if (mark != "1" || name.empty() || !valid_url(url) || !profiles::valid_id(profile)) return false;
    // The profile the entry starts, read before the quoted address, is the one it says it belongs to.
    const std::string head = exec.substr(0, exec.find('"'));
    const std::size_t at = head.find("--profile=");
    const std::string started =
        at == std::string::npos ? std::string(profiles::kMainId) : head.substr(at + 10, head.find(' ', at) - at - 10);
    if (started != profile) return false;
    out.name = name;
    out.url = url;
    out.profile = profile;
    return true;
}

// ==================== FILES ====================
// Where the program menu of the desktop reads the entries of one person. A relative XDG_DATA_HOME does not count.
inline std::filesystem::path applications_dir(const char* xdg_data_home, const char* home) {
    if (xdg_data_home && *xdg_data_home && std::filesystem::path(xdg_data_home).is_absolute())
        return std::filesystem::path(xdg_data_home) / "applications";
    if (home && *home && std::filesystem::path(home).is_absolute())
        return std::filesystem::path(home) / ".local" / "share" / "applications";
    return {};
}
inline std::filesystem::path applications_dir() { return applications_dir(std::getenv("XDG_DATA_HOME"), std::getenv("HOME")); }

// The entry `id` in `apps`, when it is there and PEROW wrote it. A link is never ours.
inline bool read_entry(const std::filesystem::path& apps, const std::string& id, App& out) {
    if (apps.empty() || !valid_id(id)) return false;
    const std::filesystem::path file = apps / file_name(id);
    std::error_code ec;
    if (std::filesystem::symlink_status(file, ec).type() != std::filesystem::file_type::regular) return false;
    const auto size = std::filesystem::file_size(file, ec);
    if (ec || size > kMaxEntryBytes) return false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!parse_entry(text, out)) return false;
    out.id = id;
    return true;
}

// The apps of `profile` in `apps`, by name.
inline std::vector<App> list_in(const std::filesystem::path& apps, const std::string& profile = profiles::active_id()) {
    std::vector<App> out;
    if (apps.empty()) return out;
    const std::string front = "perow-app-", back = ".desktop";
    std::error_code ec;
    for (std::filesystem::directory_iterator it(apps, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.size() <= front.size() + back.size() || name.compare(0, front.size(), front) != 0 ||
            name.compare(name.size() - back.size(), back.size(), back) != 0)
            continue;
        App app;
        if (read_entry(apps, name.substr(front.size(), name.size() - front.size() - back.size()), app) && app.profile == profile)
            out.push_back(app);
    }
    std::sort(out.begin(), out.end(), [](const App& a, const App& b) {
        std::string x = a.name, y = b.name;
        for (char& c : x) c = detail::lower(c);
        for (char& c : y) c = detail::lower(c);
        return x != y ? x < y : a.id < b.id;
    });
    return out;
}

inline bool is_png(const std::string& bytes) {
    return bytes.size() > 8 && bytes.size() <= favicon_cache::kMaxIconBytes && bytes.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0;
}

// What goes into Icon=: a copy of the site's icon under <data>/app-icons/, else the icon of PEROW. `icon_png` holds the
// bytes of a PNG; without one the icon the browser keeps for a bookmarked site is taken.
inline std::string store_icon(const std::filesystem::path& data, const std::string& id, const std::string& url,
                              const std::string& icon_png) {
    std::string png = icon_png;
    if (data.empty()) return "perow";
    if (!is_png(png) && !favicon_cache::read(data, favicon_cache::host_of(url), png)) return "perow";
    if (!is_png(png)) return "perow";
    const std::filesystem::path dir = data / "app-icons";
    const std::filesystem::path file = dir / (id + ".png");
    if (!platform::ensure_private_dir(dir) || !platform::write_private_file(file, png)) return "perow";
    const std::string path = file.string();
    return detail::plain_text(path) ? path : "perow";
}

// Writes the entry (a second one for the same address and profile replaces the first). "" for success, else the sentence
// for the user; nothing is written then. `data` is the data folder of `profile`.
inline std::string create_in(const std::filesystem::path& apps, const std::filesystem::path& data, const std::string& name,
                             const std::string& url, const std::string& icon_png, std::string& id_out,
                             const std::string& profile = profiles::active_id()) {
    id_out.clear();
    const std::string shown = clean_name(name);
    if (shown.empty()) return kNoName;
    const std::size_t a = url.find_first_not_of(" \t\r\n"), b = url.find_last_not_of(" \t\r\n");
    const std::string full = a == std::string::npos ? std::string() : canonical_url(url.substr(a, b - a + 1));
    if (full.empty()) return kBadAddress;
    const std::string id = id_for(full, profile);
    if (apps.empty() || !profiles::valid_id(profile)) return kNotWritten;
    std::error_code ec;
    std::filesystem::create_directories(apps, ec);
    const std::filesystem::path file = apps / file_name(id);
    App there;
    if (std::filesystem::exists(std::filesystem::symlink_status(file, ec)) &&
        !(read_entry(apps, id, there) && there.profile == profile))
        return kNotWritten;
    if (!platform::write_private_file(file, desktop_entry(id, shown, full, store_icon(data, id, full, icon_png), profile), true))
        return kNotWritten;
    id_out = id;
    return "";
}

// The icon copy shows which website was used, so it goes with its entry. Only <data>/app-icons/<id>.png: the name is
// built from the checked id, never read from the entry, and nothing is reached through a link. Every id has its own
// copy, so no other entry needs it. A missing icon is fine.
inline void remove_icon(const std::filesystem::path& data, const std::string& id) {
    if (data.empty() || !valid_id(id)) return;
    const std::filesystem::path dir = data / "app-icons", file = dir / (id + ".png");
    std::error_code ec;
    if (std::filesystem::symlink_status(dir, ec).type() != std::filesystem::file_type::directory) return;
    if (std::filesystem::symlink_status(file, ec).type() == std::filesystem::file_type::regular) std::filesystem::remove(file, ec);
}

// Removes the entry and its icon copy, nothing else. An entry that is already gone is a success; a file PEROW did not
// write or that belongs to another profile stays, and so does the icon then.
inline std::string remove_in(const std::filesystem::path& apps, const std::filesystem::path& data, const std::string& id,
                             const std::string& profile = profiles::active_id()) {
    if (apps.empty() || !valid_id(id)) return kNotRemoved;
    const std::filesystem::path file = apps / file_name(id);
    std::error_code ec;
    if (std::filesystem::symlink_status(file, ec).type() != std::filesystem::file_type::not_found) {
        App there;
        if (!read_entry(apps, id, there) || there.profile != profile || !std::filesystem::remove(file, ec) || ec)
            return kNotRemoved;
    }
    remove_icon(data, id);
    return "";
}

// Every entry of a profile that is being deleted, with its icon copy. Never one of another profile, and none for Main.
// false: one stayed, or the program menu could not be read.
inline bool remove_profile(const std::filesystem::path& apps, const std::filesystem::path& data, const std::string& profile) {
    if (apps.empty() || profile == profiles::kMainId || !profiles::valid_id(profile)) return true;
    std::error_code ec;
    const std::filesystem::directory_iterator readable(apps, ec);
    if (ec) return ec == std::errc::no_such_file_or_directory;
    bool all = true;
    for (const App& app : list_in(apps, profile))
        if (!remove_in(apps, data, app.id, profile).empty()) all = false;
    return all;
}

// ==================== WHAT THE BROWSER CALLS ====================
inline std::vector<App> list() { return list_in(applications_dir()); }

inline std::string create(const std::string& name, const std::string& url, const std::string& icon_png, std::string& id_out) {
    return create_in(applications_dir(), std::filesystem::path(UserConfig::data_root_dir()), name, url, icon_png, id_out);
}

inline std::string remove(const std::string& id) {
    return remove_in(applications_dir(), std::filesystem::path(UserConfig::data_root_dir()), id);
}

}  // namespace horeyeus::site_apps
