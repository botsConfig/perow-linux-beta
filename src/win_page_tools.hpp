// Tools inside pages on Windows (by roman a. s. arco): the keybind entry of all of them and "Go to the top / the end
// of the page". Members of BrowserApp::Impl, included inside it; the other tools are in the win_*.hpp next to this one.
#pragma once

// A page of a tab that takes the browser's scripts: never a goudp:// app.
bool pt_scriptable(const WinTab* t) const { return t && t->webview && !t->goudp_view; }

void pt_run_action(const std::string& id) {
    if (id == "scroll_top" || id == "scroll_bottom") pt_scroll(id == "scroll_bottom");
}

void pt_scroll(bool end) {
    if (pt_scriptable(cur)) cur->webview->ExecuteScript(to_wide(page_scroll::go_js(end, client_animations_on())).c_str(), nullptr);
}
