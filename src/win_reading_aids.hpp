// Reading aids for websites on Windows (by roman a. s. arco): the one style sheet of all tabs, "not on this site" and the
// reading line. The sheet and the line's script are in reading_aids.hpp. Members of BrowserApp::Impl, included inside it.
#pragma once

// ==================== THE SHEET ====================
struct AidScript {
    std::wstring id;  // of the script WebView2 runs in every new document of the tab
    std::string key;  // what that script was made of
    int made = 0;     // a newer one makes the answer to an older registration too late
};
std::map<int, AidScript> ra_scripts;  // per tab id

std::string ra_script() const {
    const std::string css = reading_aids::sheet(config, !config.palette().is_light);
    return reading_aids::sheet_script(css, css.empty() ? std::vector<std::string>() : reading_aids::sites(config.aid_skip_sites));
}

// Makes the tab's sheet follow the settings; `now` also changes the document that is shown.
void ra_follow(WinTab* t, const std::string& script, bool now) {
    if (!pt_scriptable(t)) return;
    const bool on = reading_aids::any(config);
    AidScript& a = ra_scripts[t->id];
    const std::string key = on ? script : std::string();
    if (a.key == key) return;
    a.key = key;
    const int made = ++a.made;
    if (!a.id.empty()) { t->webview->RemoveScriptToExecuteOnDocumentCreated(a.id.c_str()); a.id.clear(); }
    if (on) {
        const int tab = t->id;
        ComPtr<ICoreWebView2> view = t->webview;
        std::shared_ptr<bool> ta = t->alive, ia = alive;
        view->AddScriptToExecuteOnDocumentCreated(to_wide(script).c_str(),
            Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                [this, tab, view, ta, ia, made](HRESULT hr, LPCWSTR id) -> HRESULT {
                    if (!*ia || !*ta || FAILED(hr) || !id) return S_OK;
                    const auto it = ra_scripts.find(tab);
                    if (it != ra_scripts.end() && it->second.made == made) it->second.id = id;
                    else view->RemoveScriptToExecuteOnDocumentCreated(id);  // replaced before it was there
                    return S_OK;
                }).Get());
    }
    if (now && !t->internal_doc) t->webview->ExecuteScript(to_wide(script).c_str(), nullptr);
}

// A new view: installed before its first page loads.
void ra_attach(WinTab* t) {
    ra_scripts.erase(t->id);
    ra_follow(t, ra_script(), false);
}

// The settings or the theme changed.
void ra_sync() {
    const std::string script = ra_script();
    for (auto& t : tabs) ra_follow(t.get(), script, true);
}

// "Turn reading aids off for this site", offered in the quick find for a website tab.
template <class Add>
void ra_palette_rows(Add add) {
    const std::string host = cur && !cur->goudp_view && is_web_uri(cur->url) ? reading_aids::host_of(cur->url) : std::string();
    if (host.empty()) return;
    const bool skipped = reading_aids::site_skipped(config, host);
    add(ui_i18n::say(skipped ? "Turn reading aids on for this site" : "Turn reading aids off for this site"), [this, host, skipped]() {
        if (!reading_aids::any(config)) { open_tab("perow://settings/?tab=browsing#reading-aids", true); return; }
        if (skipped) reading_aids::allow_site(config, host);
        else if (!reading_aids::add_site(config, host)) { set_toast("The list of sites without reading aids is full."); return; }
        config.save();
        ra_sync();
        for (auto& t : tabs) if (t->url.rfind("perow://settings", 0) == 0) navigate_tab(t.get(), t->url);  // the list there
        set_toast(std::string(skipped ? "Reading aids on for " : "Reading aids off for ") + host);
    });
}

// ==================== THE READING LINE ====================
std::set<int> rl_tabs;  // tab ids whose document shows the line

bool rl_on() const { return cur && rl_tabs.count(cur->id) != 0; }

void rl_run(const std::string& script) {
    if (pt_scriptable(cur)) pt_worlds.run(cur->webview.Get(), "perow-reading-line", script, nullptr);
}

void rl_set(bool on) {
    if (!cur) return;
    if (on) rl_tabs.insert(cur->id);
    else rl_tabs.erase(cur->id);
    rl_run(reading_aids::line_script(on));
}

void rl_toggle() {
    const std::string url = cur ? cur->url : std::string();
    if (!pt_scriptable(cur) || cur->internal_doc || !(is_web_uri(url) || url.rfind("file://", 0) == 0)) {
        set_toast("The reading line works on websites and files.");
        return;
    }
    const bool on = !rl_on();
    rl_set(on);
    if (on) set_toast("Reading line on. Alt+Up and Alt+Down move it, Escape ends it.");
}

// Escape ends the line, Alt+Up and Alt+Down move it. True = used up.
bool rl_key(unsigned vk, bool ctrl, bool alt, bool shift) {
    if (!rl_on()) return false;
    if (vk == VK_ESCAPE && !ctrl && !alt && !shift) { rl_set(false); return true; }
    if (alt && !ctrl && !shift && (vk == VK_UP || vk == VK_DOWN)) {
        rl_run(reading_aids::line_step_script(vk == VK_UP ? -1 : 1));
        return true;
    }
    return false;
}
