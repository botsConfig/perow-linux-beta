// Tools inside pages on Windows (by roman a. s. arco): the keybind entry of all of them and "Go to the top / the end
// of the page". Members of BrowserApp::Impl, included inside it; the other tools are in the win_*.hpp next to this one.
#pragma once

WorldScripts pt_worlds;  // win_page_kit.hpp

// A page of a tab that takes the browser's scripts: never a goudp:// app.
bool pt_scriptable(const WinTab* t) const { return t && t->webview && !t->goudp_view; }

// The permission questions of this port are menus: there is no bar to move the keyboard to.
// port-check: hidden question_bar
void pt_run_action(const std::string& id) {
    if (id == "scroll_top" || id == "scroll_bottom") pt_scroll(id == "scroll_bottom");
    else if (id == "reading_line") rl_toggle();
    else if (id == "pictures") pp_open();
    else if (id == "find_list") fl_show();
    else if (id == "highlight") hl_add();
    else if (id == "selection_tools") sb_open_keyboard();
}

void pt_scroll(bool end) {
    if (pt_scriptable(cur)) cur->webview->ExecuteScript(to_wide(page_scroll::go_js(end, client_animations_on())).c_str(), nullptr);
}

#include "win_reading_aids.hpp"
#include "win_pictures.hpp"
#include "win_find_list.hpp"
#include "win_highlights.hpp"
#include "win_selection_bar.hpp"
#include "win_peek.hpp"

// ==================== WHAT THE USER DOES ON A PAGE ====================
// The watcher of a website is page_watch.hpp; it runs in a world of the browser's own.
std::map<int, unsigned> pt_watching;  // tab id -> the watcher that is armed
unsigned pt_watch_gen = 0;

void pt_watch(WinTab* t) {
    if (!pt_scriptable(t) || t->internal_doc || !is_web_uri(tab_web_uri(t)) || pt_watching.count(t->id)) return;
    const unsigned gen = ++pt_watch_gen;
    const int tab = t->id;
    pt_watching[tab] = gen;
    std::shared_ptr<bool> ta = t->alive, ia = alive;
    pt_worlds.run(t->webview.Get(), kSbWorld, page_watch::watch_js(), [this, tab, gen, ta, ia](bool has, std::string message) {
        if (!*ia || !*ta) return;
        const auto it = pt_watching.find(tab);
        if (it == pt_watching.end() || it->second != gen) return;
        pt_watching.erase(it);
        if (!has) return;  // a new document: armed again when it has loaded
        if (WinTab* x = find_tab_id(tab)) pt_watch(x);
        pt_page_event(tab, message);
    }, true);
}

void pt_page_event(int tab, const std::string& message) {
    passkeys::Json j;
    if (!passkeys::json_parse(message, j, 2)) return;
    const std::string what = j.get_string("e");
    if (what == "link") pk_open(find_tab_id(tab), j.get_string("u"));
    else if (!cur || cur->id != tab) return;
    else if (what == "up") sb_released(tab, j.get_number("x", 0), j.get_number("y", 0));
    else if (what == "off" && !sb_keyboard) sb_close();
}

// ==================== WHAT HAPPENS TO A TAB ====================
// A new view (not a goudp:// app's), before its first page loads.
void pt_attach(WinTab* t) { ra_attach(t); }

// A new document is being loaded: what the tools kept about the old one is gone.
void pt_new_document(WinTab* t) {
    pt_worlds.forget(t->webview.Get());
    rl_tabs.erase(t->id);
    pp_waiting.erase(t->id);
    pt_watching.erase(t->id);
    if (t->id == pk_tab) pk_loading = true;
    if (fl_open && t->id == fl_tab) fl_close(false);
    if (sb_wnd && t->id == sb_tab) sb_close();  // the selected text belongs to the old document
}

void pt_closing(WinTab* t) {
    pt_worlds.forget(t->webview.Get());
    rl_tabs.erase(t->id);
    ra_scripts.erase(t->id);
    pp_waiting.erase(t->id);
    hl_show_later.erase(t->id);
    pt_watching.erase(t->id);
    if (sb_wnd && t->id == sb_tab) sb_close();
    if (t->id == pk_tab) pk_release();  // before its view is closed
}

// Another tab is shown.
void pt_tab_selected() {
    sb_close();
    pk_release();  // the card's page stays as an ordinary tab
    fl_tab_changed();
}

// The window was left or moved: what floats over the page goes.
void pt_window_changed() { sb_close(); }

// Keys for a field of the tools' own: no browser shortcut takes them.
bool pt_own_keys(unsigned vk, bool ctrl, bool alt) const { return fl_has_focus() && !ctrl && !alt && (vk < VK_F1 || vk > VK_F24); }

// Keys the tools take before the shortcuts. True = used up.
bool pt_key(unsigned vk, bool ctrl, bool alt, bool shift) {
    if (!ctrl && !alt && sb_key(vk)) return true;
    if (pk_key(vk, ctrl, alt, shift)) return true;
    return rl_key(vk, ctrl, alt, shift);
}

// A navigation of the tab came to its end.
void pt_loaded(WinTab* t, bool ok) {
    if (t->goudp_view) return;
    if (t->id == pk_tab) pk_loading = false;
    hl_loaded(t, ok);
    if (ok) pt_watch(t);
}
