#pragma once
// Start menu shortcuts of website apps on Windows (by roman a. s. arco): what the .desktop entry is on Linux. The entry
// in <profiles folder>/applications (site_apps.hpp) stays the list of apps; the shortcut only starts one. Beside the
// entry, "<entry>.lnk.txt" remembers which shortcut belongs to it.
//
// The first half is plain logic and unit-tested; the second half is Windows only.

#include "site_apps.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace horeyeus::win_shortcuts {

// The app's name as the name of a file: no character a file name cannot have, never a device name, at most 100 bytes.
inline std::string file_stem(const std::string& name) {
    std::string out;
    for (const char c : name) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f || std::string("<>:\"/\\|?*").find(c) != std::string::npos) out += ' ';
        else out += c;
    }
    size_t end = std::min<size_t>(out.size(), 100);
    while (end < out.size() && end > 0 && (static_cast<unsigned char>(out[end]) & 0xC0) == 0x80) --end;  // whole letters only
    out.resize(end);
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    out.erase(0, std::min(out.find_first_not_of(' '), out.size()));
    std::string head = out.substr(0, out.find('.'));
    while (!head.empty() && head.back() == ' ') head.pop_back();
    for (char& c : head)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    const bool device = head == "CON" || head == "PRN" || head == "AUX" || head == "NUL" ||
                        (head.size() == 4 && (head.rfind("COM", 0) == 0 || head.rfind("LPT", 0) == 0) && head[3] >= '0' && head[3] <= '9');
    if (out.empty() || device) return "App" + (out.empty() ? std::string() : " " + out);
    return out;
}

// The command line of an app's shortcut: its profile, and the address in one quoted argument. "" when the address cannot
// be passed that way.
inline std::string arguments(const std::string& url, const std::string& profile) {
    if (url.empty() || url.find_first_of("\"\r\n") != std::string::npos || url.back() == '\\' || !profiles::valid_id(profile)) return "";
    const std::string option = profiles::profile_option(profile);
    return (option.empty() ? std::string() : option + " ") + "\"--app=" + url + "\"";
}

// An .ico file holding one PNG picture as it is. "" when the bytes are no PNG.
inline std::string ico_from_png(const std::string& png) {
    if (png.size() < 33 || png.size() > 1024 * 1024 || !site_apps::is_png(png)) return "";
    auto be32 = [&png](size_t at) {
        uint32_t v = 0;
        for (size_t i = 0; i < 4; ++i) v = (v << 8) | static_cast<unsigned char>(png[at + i]);
        return v;
    };
    const uint32_t w = be32(16), h = be32(20);
    if (w == 0 || h == 0 || w > 256 || h > 256) return "";
    std::string out;
    auto le16 = [&out](uint32_t v) { out += static_cast<char>(v & 0xff); out += static_cast<char>((v >> 8) & 0xff); };
    auto le32 = [&le16](uint32_t v) { le16(v & 0xffff); le16(v >> 16); };
    le16(0); le16(1); le16(1);  // an icon file with one picture
    out += static_cast<char>(w & 0xff);  // 256 is written as 0
    out += static_cast<char>(h & 0xff);
    out += '\0'; out += '\0';
    le16(1); le16(32);
    le32(static_cast<uint32_t>(png.size()));
    le32(22);
    return out + png;
}

inline std::filesystem::path note_of(const std::filesystem::path& apps, const std::string& id) {
    return apps / (site_apps::file_name(id) + ".lnk.txt");
}

#if defined(_WIN32)
// ==================== WINDOWS ====================
inline std::filesystem::path programs_dir() {
    PWSTR raw = nullptr;
    std::filesystem::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Programs, KF_FLAG_CREATE, nullptr, &raw)) && raw) out = raw;
    CoTaskMemFree(raw);
    return out;
}

// The shortcut the note beside the entry names; empty when there is none. Only a plain file name in the Start menu counts.
inline std::filesystem::path noted(const std::filesystem::path& apps, const std::string& id) {
    if (apps.empty() || !site_apps::valid_id(id)) return {};
    std::ifstream in(note_of(apps, id), std::ios::binary);
    if (!in) return {};
    const std::string name((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::filesystem::path programs = programs_dir(), file = UserConfig::path_from_utf8(name);
    if (programs.empty() || name.size() > 200 || file.extension() != ".lnk" || file.filename() != file) return {};
    return programs / file;
}

inline void remove(const std::filesystem::path& apps, const std::string& id) {
    if (apps.empty() || !site_apps::valid_id(id)) return;
    std::error_code ec;
    const std::filesystem::path link = noted(apps, id);
    if (!link.empty()) std::filesystem::remove(link, ec);
    std::filesystem::remove(note_of(apps, id), ec);
    std::filesystem::remove(apps / (site_apps::file_name(id) + ".ico"), ec);
}

// Writes the shortcut of `app` again; `png` is the website's icon ("" = the program's own). False: it was not written.
inline bool write(const std::filesystem::path& apps, const site_apps::App& app, const std::string& png) {
    namespace fs = std::filesystem;
    const fs::path programs = programs_dir();
    const std::string args = arguments(app.url, app.profile);
    wchar_t exe[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (programs.empty() || apps.empty() || !site_apps::valid_id(app.id) || args.empty() || n == 0 || n >= MAX_PATH) return false;

    const fs::path icon_file = apps / (site_apps::file_name(app.id) + ".ico");
    const std::string ico = ico_from_png(png);
    std::error_code ec;
    const bool icon = !ico.empty() ? platform::write_private_file(icon_file, ico) : fs::exists(icon_file, ec);

    const fs::path before = noted(apps, app.id);
    const std::string stem = file_stem(app.name);
    fs::path link;
    for (int i = 1; i < 100 && link.empty(); ++i) {
        const fs::path tried = programs / UserConfig::path_from_utf8(stem + (i == 1 ? "" : " (" + std::to_string(i) + ")") + ".lnk");
        if (tried == before || !fs::exists(tried, ec)) link = tried;  // never over a shortcut that is not this app's
    }
    if (link.empty()) return false;

    IShellLinkW* shell = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&shell))) || !shell)
        return false;
    const std::wstring wide_args(UserConfig::path_from_utf8(args).wstring());
    shell->SetPath(exe);
    shell->SetArguments(wide_args.c_str());
    shell->SetWorkingDirectory(fs::path(exe).parent_path().c_str());
    if (icon) shell->SetIconLocation(icon_file.c_str(), 0);
    IPersistFile* file = nullptr;
    bool ok = false;
    if (SUCCEEDED(shell->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))) && file) {
        ok = SUCCEEDED(file->Save(link.c_str(), TRUE));
        file->Release();
    }
    shell->Release();
    if (!ok) return false;
    if (!before.empty() && before != link) fs::remove(before, ec);
    platform::write_private_file(note_of(apps, app.id), UserConfig::path_to_utf8(link.filename()));
    return true;
}
#endif

}  // namespace horeyeus::win_shortcuts
