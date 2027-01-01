// The words on the pointer over the toolbar's buttons (by roman a. s. arco), the same as on Linux. Included inside
// BrowserApp::Impl, UI thread only.
#pragma once

struct ToolbarTip {
    std::unique_ptr<KitTips> tip;
    std::wstring shown;  // the words and the button's size they were made for
};
std::map<int, ToolbarTip> toolbar_tip_of;

void toolbar_tips() {
    const auto keys = [this](const char* action) {
        const auto list = keymap.combos(action);
        return list.empty() ? std::string() : ui_i18n::say_keys(keybinds::display(list.front()));
    };
    const auto& seen = privacy.stats();
    const struct { int id; std::string name; const char* action; } buttons[] = {
        {kIdBack, "Back", "back"}, {kIdFwd, "Forward", "forward"}, {kIdReload, "Reload / stop", "reload"}, {kIdHome, "Home", ""},
        {kIdSec, "Page info", ""}, {kIdBookmark, "Bookmark this page", "bookmark"}, {kIdSide, "Side panel", "side_panel"},
        {kIdDl, "Downloads", "downloads"}, {kIdPasswords, "Sign in with a saved password", "sign_in"}, {kIdPlaying, "What is playing", ""}, {kIdAiBtn, "PEROW AI", "ai_panel"},
        {kIdPrivacy, "Privacy shield: trackers " + std::to_string(seen.observed_trackers) + ", cookies " + std::to_string(seen.cookie_count), ""},
        {kIdTheme, "Settings", "settings"}, {kIdExt, "Extensions", ""}, {kIdMenu, "Menu", ""}, {kIdNewTabBtn, "New Tab", "new_tab"}};
    for (const auto& b : buttons) {
        const HWND button = GetDlgItem(hwnd, b.id);
        if (!button) continue;
        std::wstring words = to_wide(ui_i18n::say(b.name));
        const std::string key = *b.action ? keys(b.action) : std::string();
        if (!key.empty()) words += L" (" + to_wide(key) + L")";
        RECT r{};
        GetClientRect(button, &r);
        const std::wstring stamp = words + L'\n' + std::to_wstring(r.right) + L'x' + std::to_wstring(r.bottom);
        ToolbarTip& t = toolbar_tip_of[b.id];
        if (t.shown == stamp) continue;
        t.shown = stamp;
        if (!t.tip) t.tip = std::make_unique<KitTips>();
        t.tip->set(button, {{r, words}});
    }
}
