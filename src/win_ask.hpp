// A question with buttons that say what they do, in the language of the settings (the system's message box can only
// offer its own Yes, No and Cancel in the language of Windows). Part of browser_ui_windows.cpp, after win_texts.hpp.
#pragma once

struct WinAsk {
    std::wstring title, head, text;       // already translated
    std::vector<std::wstring> buttons;    // already translated, left to right; the last one is the action
    int preset = 0;                       // the button Enter presses
    std::wstring check;                   // a check box under the buttons; "" = none
    bool checked = false;
};

// The index of the pressed button, or -1 when the question was closed (Esc, the X) or cannot be shown.
inline int win_ask(HWND owner, WinAsk& ask) {
    using Show = HRESULT(WINAPI*)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    static const Show show = [] {  // comctl32 version 6 (the program's manifest); the browser does not link it
        const HMODULE lib = LoadLibraryW(L"comctl32.dll");
        return lib ? reinterpret_cast<Show>(reinterpret_cast<void*>(GetProcAddress(lib, "TaskDialogIndirect"))) : nullptr;
    }();
    if (!show) return -1;
    constexpr int kFirst = 100;  // above IDOK, IDCANCEL and the other ids of the system
    std::vector<TASKDIALOG_BUTTON> buttons;
    for (size_t i = 0; i < ask.buttons.size(); ++i)
        buttons.push_back(TASKDIALOG_BUTTON{kFirst + static_cast<int>(i), ask.buttons[i].c_str()});
    TASKDIALOGCONFIG cfg{};
    cfg.cbSize = sizeof(cfg);
    cfg.hwndParent = owner;
    cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_SIZE_TO_CONTENT;
    cfg.pszWindowTitle = ask.title.c_str();
    if (!ask.head.empty()) cfg.pszMainInstruction = ask.head.c_str();
    if (!ask.text.empty()) cfg.pszContent = ask.text.c_str();
    cfg.cButtons = static_cast<UINT>(buttons.size());
    cfg.pButtons = buttons.data();
    cfg.nDefaultButton = kFirst + ask.preset;
    if (!ask.check.empty()) cfg.pszVerificationText = ask.check.c_str();
    int pressed = 0;
    BOOL checked = FALSE;
    if (FAILED(show(&cfg, &pressed, nullptr, &checked))) return -1;
    ask.checked = checked != FALSE;
    const int at = pressed - kFirst;
    return at >= 0 && at < static_cast<int>(ask.buttons.size()) ? at : -1;
}
