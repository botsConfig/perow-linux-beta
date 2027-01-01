#pragma once
// A website app on macOS (by roman a. s. arco): what the .desktop entry is on Linux. The entry in
// <profiles folder>/applications (site_apps.hpp) stays the list of apps; a small bundle in ~/Applications only starts one:
//   <Name>.app/Contents/Info.plist
//   <Name>.app/Contents/MacOS/app          a two-line shell script that starts PEROW with --app=<address>
//   <Name>.app/Contents/Resources/app.icns the website's icon, when there is one
//   <Name>.app/Contents/PerowApp           our mark: the entry's id and profile
// Names and addresses come from websites, so every value is checked and escaped. Only a bundle that carries our mark
// with the same id and profile is ever replaced or removed. No Apple classes: the rules and the files are unit-tested.

#include "site_apps.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

namespace horeyeus::mac_app {

inline constexpr std::size_t kMaxStemBytes = 100;

// ==================== TEXT RULES ====================
// The app's name as the name of the bundle: no "/" or ":" (Finder shows one as the other), no control character, never a
// hidden file, at most kMaxStemBytes bytes of whole letters.
inline std::string bundle_stem(const std::string& name) {
    std::string out;
    for (const char c : name) {
        const auto u = static_cast<unsigned char>(c);
        out += (u < 0x20 || u == 0x7f || c == '/' || c == ':') ? ' ' : c;
    }
    std::size_t end = std::min<std::size_t>(out.size(), kMaxStemBytes);
    while (end < out.size() && end > 0 && (static_cast<unsigned char>(out[end]) & 0xC0) == 0x80) --end;
    out.resize(end);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    out.erase(0, std::min(out.find_first_not_of(" ."), out.size()));
    return out.empty() ? std::string("App") : out;
}

// One argument of /bin/sh, in single quotes: nothing inside them is ever read as a command.
inline std::string shell_quote(const std::string& s) {
    std::string out = "'";
    for (const char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
}

// The script of the bundle. "" when a value cannot be passed on: an address that is not one of a website, a profile that
// is no profile id, or a line break anywhere.
inline std::string launch_script(const std::string& program, const std::string& url, const std::string& profile) {
    const auto one_line = [](const std::string& s) { return s.find_first_of(std::string("\n\r\0", 3)) == std::string::npos; };
    if (program.empty() || !one_line(program) || !site_apps::valid_url(url) || !one_line(url) || !profiles::valid_id(profile)) return "";
    const std::string option = profiles::profile_option(profile);  // "" for Main; an id needs no quoting
    return "#!/bin/sh\nexec " + shell_quote(program) + (option.empty() ? "" : " " + option) + " " + shell_quote("--app=" + url) + "\n";
}

inline std::string xml_text(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (static_cast<unsigned char>(c) >= 0x20) out += c;
    }
    return out;
}

// A bundle identifier has only letters, digits, "-" and ".".
inline std::string bundle_identifier(const std::string& id) {
    std::string out = "com.horeyeus.perow.app.";
    for (const char c : id) out += c == '_' ? '-' : c;
    return out;
}

inline std::string info_plist(const std::string& name, const std::string& id, bool has_icon) {
    auto pair = [](const char* key, const std::string& value) {
        return std::string("\t<key>") + key + "</key>\n\t<string>" + xml_text(value) + "</string>\n";
    };
    std::string out =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n<dict>\n";
    out += pair("CFBundleName", name) + pair("CFBundleDisplayName", name) + pair("CFBundleIdentifier", bundle_identifier(id)) +
           pair("CFBundleExecutable", "app") + pair("CFBundlePackageType", "APPL") + pair("CFBundleInfoDictionaryVersion", "6.0") +
           pair("CFBundleVersion", "1") + pair("LSMinimumSystemVersion", "12.0");
    if (has_icon) out += pair("CFBundleIconFile", "app.icns");
    return out + "</dict>\n</plist>\n";
}

// An .icns file holding one PNG picture as it is. "" when the bytes are no PNG or their size has no place in the format
// (a square of 16, 32, 64, 128, 256 or 512 pixels has one).
inline std::string icns_from_png(const std::string& png) {
    if (png.size() < 33 || png.size() > 4 * 1024 * 1024 || !site_apps::is_png(png.size() > favicon_cache::kMaxIconBytes ? png.substr(0, 16) : png))
        return "";
    auto be32 = [&png](std::size_t at) {
        std::uint32_t v = 0;
        for (std::size_t i = 0; i < 4; ++i) v = (v << 8) | static_cast<unsigned char>(png[at + i]);
        return v;
    };
    const std::uint32_t w = be32(16), h = be32(20);
    if (w != h) return "";
    const char* type = w == 16 ? "icp4" : w == 32 ? "icp5" : w == 64 ? "icp6" : w == 128 ? "ic07" : w == 256 ? "ic08" : w == 512 ? "ic09" : nullptr;
    if (!type) return "";
    std::string out = "icns";
    auto put = [&out](std::uint32_t v) {
        for (int shift = 24; shift >= 0; shift -= 8) out += static_cast<char>((v >> shift) & 0xff);
    };
    const auto block = static_cast<std::uint32_t>(png.size() + 8);
    put(block + 8);
    out += type;
    put(block);
    return out + png;
}

// ==================== FILES ====================
// Where the apps of one person are; empty without an absolute home folder.
inline std::filesystem::path apps_folder(const char* home) {
    if (!home || !*home || !std::filesystem::path(home).is_absolute()) return {};
    return std::filesystem::path(home) / "Applications";
}

inline std::string mark_text(const std::string& id, const std::string& profile) { return id + "\n" + profile + "\n"; }

// A folder (never a link) that carries our mark for this app.
inline bool ours(const std::filesystem::path& bundle, const std::string& id, const std::string& profile) {
    std::error_code ec;
    if (std::filesystem::symlink_status(bundle, ec).type() != std::filesystem::file_type::directory) return false;
    const std::filesystem::path mark = bundle / "Contents" / "PerowApp";
    if (std::filesystem::symlink_status(mark, ec).type() != std::filesystem::file_type::regular) return false;
    const auto size = std::filesystem::file_size(mark, ec);
    if (ec || size > 256) return false;
    std::ifstream in(mark, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return text == mark_text(id, profile);
}

// The bundle of this app in `folder`, whatever it is called now; empty when there is none.
inline std::filesystem::path find_bundle(const std::filesystem::path& folder, const std::string& id, const std::string& profile) {
    std::error_code ec;
    if (folder.empty() || !site_apps::valid_id(id)) return {};
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".app" && ours(it->path(), id, profile)) return it->path();
    return {};
}

inline bool remove_bundle(const std::filesystem::path& folder, const std::string& id, const std::string& profile) {
    const std::filesystem::path bundle = find_bundle(folder, id, profile);
    if (bundle.empty()) return true;
    std::error_code ec;
    std::filesystem::remove_all(bundle, ec);
    return !ec;
}

// Writes the bundle of `app` again; `program` is the browser to start, `png` the website's icon ("" = the one written
// before stays). False: nothing of it is there then.
inline bool write_bundle(const std::filesystem::path& folder, const site_apps::App& app, const std::string& program,
                         const std::string& png) {
    namespace fs = std::filesystem;
    const std::string script = launch_script(program, app.url, app.profile);
    if (folder.empty() || script.empty() || !site_apps::valid_id(app.id)) return false;
    std::error_code ec;
    fs::create_directories(folder, ec);
    const fs::path before = find_bundle(folder, app.id, app.profile);
    const std::string stem = bundle_stem(app.name);
    fs::path bundle;
    for (int i = 1; i < 100 && bundle.empty(); ++i) {
        const fs::path tried = folder / UserConfig::path_from_utf8(stem + (i == 1 ? "" : " (" + std::to_string(i) + ")") + ".app");
        // Never over something that is not this app's.
        if (tried == before || fs::symlink_status(tried, ec).type() == fs::file_type::not_found) bundle = tried;
    }
    if (bundle.empty()) return false;
    if (!before.empty() && before != bundle) {
        fs::rename(before, bundle, ec);
        if (ec) return false;
    }
    const fs::path contents = bundle / "Contents", program_dir = contents / "MacOS", resources = contents / "Resources";
    fs::create_directories(program_dir, ec);
    if (!ec) fs::create_directories(resources, ec);
    auto write = [](const fs::path& file, const std::string& text) {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        return static_cast<bool>(out);
    };
    bool ok = !ec && write(contents / "PerowApp", mark_text(app.id, app.profile));
    const fs::path icon = resources / "app.icns";
    const std::string icns = icns_from_png(png);
    if (ok && !icns.empty()) ok = write(icon, icns);
    ok = ok && write(contents / "Info.plist", info_plist(app.name, app.id, fs::exists(icon, ec)));
    ok = ok && write(program_dir / "app", script);
    if (ok) {
        fs::permissions(program_dir / "app",
                        fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read |
                            fs::perms::others_exec,
                        fs::perm_options::replace, ec);
        ok = !ec;
    }
    if (!ok) remove_bundle(folder, app.id, app.profile);
    return ok;
}

}  // namespace horeyeus::mac_app
