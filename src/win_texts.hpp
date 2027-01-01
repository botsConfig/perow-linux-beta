// Texts the Windows chrome draws itself, in the language of the settings (ui_i18n.hpp). Part of
// browser_ui_windows.cpp, after its text conversion. Only for texts PEROW wrote, never a page title or a name alone.
inline std::wstring say_w(const std::string& s) { return to_wide(ui_i18n::say(s)); }
inline std::wstring say_w(const std::wstring& s) { return say_w(to_utf8(s)); }

// A native menu label with its "&" accelerator: translated without it, kept as it is when there is no translation.
inline std::wstring say_menu(const std::wstring& label) {
    std::string bare = to_utf8(label);
    if (const size_t at = bare.find('&'); at != std::string::npos) bare.erase(at, 1);
    const std::string said = ui_i18n::say(bare);
    return said == bare ? label : to_wide(said);
}
