// The words on the pointer over the toolbar's buttons (by roman a. s. arco); the words themselves are toolbar_tips.hpp.
// Included inside BrowserApp::Impl, UI thread only.
#pragma once

struct ToolbarTip {
    std::unique_ptr<KitTips> tip;
    std::wstring shown;  // the words and the button's size they were made for
};
std::map<int, ToolbarTip> toolbar_tip_of;

static int toolbar_tip_id(toolbar_tips::Button button) {
    using B = toolbar_tips::Button;
    switch (button) {
        case B::Back: return kIdBack;
        case B::Forward: return kIdFwd;
        case B::Reload: return kIdReload;
        case B::Home: return kIdHome;
        case B::PageInfo: return kIdSec;
        case B::Bookmark: return kIdBookmark;
        case B::SidePanel: return kIdSide;
        case B::Downloads: return kIdDl;
        case B::Passwords: return kIdPasswords;
        case B::Playing: return kIdPlaying;
        case B::Ai: return kIdAiBtn;
        case B::Privacy: return kIdPrivacy;
        case B::Settings: return kIdTheme;
        case B::Extensions: return kIdExt;
        case B::Menu: return kIdMenu;
        case B::NewTab: return kIdNewTabBtn;
    }
    return 0;
}

void toolbar_tips() {
    const auto keys = [this](const char* action) {
        const auto list = keymap.combos(action);
        return list.empty() ? std::string() : ui_i18n::say_keys(keybinds::display(list.front()));
    };
    const auto& seen = privacy.stats();
    for (const auto& b : toolbar_tips::kTips) {
        const int id = toolbar_tip_id(b.button);
        const HWND button = GetDlgItem(hwnd, id);
        if (!button) continue;
        std::wstring words = to_wide(ui_i18n::say(b.button == toolbar_tips::Button::Privacy
            ? toolbar_tips::privacy_name(seen.observed_trackers, seen.cookie_count) : std::string(b.name)));
        const std::string key = *b.action ? keys(b.action) : std::string();
        if (!key.empty()) words += L" (" + to_wide(key) + L")";
        RECT r{};
        GetClientRect(button, &r);
        const std::wstring stamp = words + L'\n' + std::to_wstring(r.right) + L'x' + std::to_wstring(r.bottom);
        ToolbarTip& t = toolbar_tip_of[id];
        if (t.shown == stamp) continue;
        t.shown = stamp;
        if (!t.tip) t.tip = std::make_unique<KitTips>();
        t.tip->set(button, {{r, words}});
    }
}
