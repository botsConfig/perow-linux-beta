// Tools inside pages on Windows (by roman a. s. arco): the keybind entry of all of them and "Go to the top / the end
// of the page". Members of BrowserApp::Impl, included inside it; the other tools are in the win_*.hpp next to this one.
#pragma once

WorldScripts pt_worlds;  // win_page_kit.hpp

// A page of a tab that takes the browser's scripts: never a goudp:// app.
bool pt_scriptable(const WinTab* t) const { return t && t->webview && !t->goudp_view; }

void pt_run_action(const std::string& id) {
    if (id == "scroll_top" || id == "scroll_bottom") pt_scroll(id == "scroll_bottom");
    else if (id == "reading_line") rl_toggle();
    else if (id == "pictures") pp_open();
}

void pt_scroll(bool end) {
    if (pt_scriptable(cur)) cur->webview->ExecuteScript(to_wide(page_scroll::go_js(end, client_animations_on())).c_str(), nullptr);
}

#include "win_reading_aids.hpp"
#include "win_pictures.hpp"

// ==================== WHAT HAPPENS TO A TAB ====================
// A new view (not a goudp:// app's), before its first page loads.
void pt_attach(WinTab* t) { ra_attach(t); }

// A new document is being loaded: what the tools kept about the old one is gone.
void pt_new_document(WinTab* t) {
    pt_worlds.forget(t->webview.Get());
    rl_tabs.erase(t->id);
    pp_waiting.erase(t->id);
}

void pt_closing(WinTab* t) {
    pt_worlds.forget(t->webview.Get());
    rl_tabs.erase(t->id);
    ra_scripts.erase(t->id);
    pp_waiting.erase(t->id);
}
