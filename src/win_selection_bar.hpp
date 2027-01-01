// The bar at the selected text on Windows (by roman a. s. arco): copy, search, highlight, link, sums and measures, "Not on
// this website". What is read and which buttons there are comes from selection_bar.hpp. It opens after a real button
// release on a page (or by the action), never on the page's word: the watcher runs in a world of the browser's own and only
// takes events the engine marks as the user's. Members of BrowserApp::Impl, included inside it.
#pragma once

static constexpr const char* kSbWorld = "perowSelection";
static constexpr UINT kSbDelayMs = 150;
static constexpr UINT kSbAwayMs = 8000;

struct SbItem { int button; RECT r; std::wstring label; std::string tip; int icon; };  // button < 0: "More"; icon 0: words

std::map<int, unsigned> sb_watching;  // tab id -> the watcher that is armed
unsigned sb_gen = 0;
HWND sb_wnd = nullptr;
int sb_tab = 0;
unsigned sb_serial = 0;  // grows with everything that makes an awaited answer too late
UINT_PTR sb_timer = 0;
bool sb_keyboard = false, sb_more = false, sb_tracking = false;
int sb_hot = -1, sb_focus = -1;
POINT sb_at{};           // on the screen: where the button was released
std::string sb_text, sb_site;
std::vector<selection_bar::Button> sb_buttons;
std::vector<SbItem> sb_items;
KitTips sb_tips;

bool sb_private(const WinTab* t) const { return t->isolated || t->tor || config.tor_whole_browser; }
selection_bar::Place sb_place(WinTab* t) {
    selection_bar::Place place;
    place.url = pt_scriptable(t) && !t->internal_doc && !p3_on_error_page(t) ? tab_web_uri(t) : std::string();
    place.goudp_tab = t->goudp_view;
    place.full_screen = is_fullscreen;
    place.is_private = sb_private(t);
    return place;
}

// ---- watching the page ----
static std::string sb_watch_js() {
    return "(function(){var W=window;if(!W.__sbnext){var q=[],w=null,down=null;"
           "var put=function(m){if(w){var f=w;w=null;f(m);}else if(q.length<8)q.push(m);};"
           "W.__sbnext=function(){return new Promise(function(r){if(q.length)r(q.shift());else w=r;});};"
           "var off=function(){if(W.__sblive){W.__sblive=false;put('{\"e\":\"off\"}');}};"
           "addEventListener('mousedown',function(e){if(!e.isTrusted)return;off();"
           "down=e.button===0?[e.clientX,e.clientY]:null;},true);"
           "addEventListener('mouseup',function(e){if(!e.isTrusted||e.button!==0||!down)return;var d=down;down=null;"
           "if(e.detail<2&&Math.hypot(e.clientX-d[0],e.clientY-d[1])<4)return;W.__sblive=true;"
           "put(JSON.stringify({e:'up',x:e.clientX*devicePixelRatio,y:e.clientY*devicePixelRatio}));},true);"
           "['wheel','keydown','scroll','pagehide','blur'].forEach(function(t){addEventListener(t,function(e){"
           "if(e.isTrusted&&(t!=='blur'||e.target===W))off();},{capture:true,passive:true});});}"
           "return W.__sbnext();})()";
}

void sb_watch(WinTab* t) {
    if (!t || sb_watching.count(t->id) || !selection_bar::offered(config, sb_place(t))) return;
    const unsigned gen = ++sb_gen;
    const int tab = t->id;
    sb_watching[tab] = gen;
    std::shared_ptr<bool> ta = t->alive, ia = alive;
    pt_worlds.run(t->webview.Get(), kSbWorld, sb_watch_js(), [this, tab, gen, ta, ia](bool has, std::string message) {
        if (!*ia || !*ta) return;
        const auto it = sb_watching.find(tab);
        if (it == sb_watching.end() || it->second != gen) return;
        sb_watching.erase(it);
        if (!has) return;  // a new document: armed again when it has loaded
        sb_message(tab, message);
        if (WinTab* x = find_tab_id(tab)) sb_watch(x);
    }, true);
}

// A setting changed: pages already open are watched too.
void sb_sync() {
    if (!config.selection_bar) { sb_close(); return; }
    for (auto& t : tabs) sb_watch(t.get());
}

void sb_message(int tab, const std::string& message) {
    passkeys::Json j;
    if (!cur || cur->id != tab || !passkeys::json_parse(message, j, 2)) return;
    const std::string what = j.get_string("e");
    if (what == "off") {
        if (!sb_keyboard) sb_close();
        return;
    }
    if (what != "up" || !cur->controller) return;
    sb_close();
    RECT bounds{};
    cur->controller->get_Bounds(&bounds);
    POINT at{bounds.left + static_cast<LONG>(j.get_number("x", 0)), bounds.top + static_cast<LONG>(j.get_number("y", 0))};
    ClientToScreen(hwnd, &at);
    const unsigned serial = sb_serial;
    sb_timer = kit_later(kSbDelayMs, [this, tab, serial, at, ia = alive]() {
        if (!*ia) return;
        sb_timer = 0;
        if (serial == sb_serial) sb_ask(tab, at, false);
    });
}

// Asks the page for its selection, then shows the bar.
void sb_ask(int tab, POINT at, bool keyboard) {
    WinTab* t = find_tab_id(tab);
    if (!t || t != cur || !selection_bar::offered(config, sb_place(t))) return;
    const unsigned serial = sb_serial;
    std::shared_ptr<bool> ta = t->alive, ia = alive;
    pt_worlds.run(t->webview.Get(), kSbWorld, selection_bar::read_script(), [this, tab, serial, at, keyboard, ta, ia](bool has, std::string answer) {
        if (!*ia || !*ta || !has || serial != sb_serial || !cur || cur->id != tab) return;
        sb_show(cur, selection_bar::parse(answer), at, keyboard);
    });
}

// The action: the bar at the top of the page, for the keyboard.
void sb_open_keyboard() {
    if (!pt_scriptable(cur) || !cur->controller) return;
    sb_close();
    RECT bounds{};
    cur->controller->get_Bounds(&bounds);
    POINT at{(bounds.left + bounds.right) / 2, bounds.top};
    ClientToScreen(hwnd, &at);
    pt_worlds.run(cur->webview.Get(), kSbWorld, "window.__sblive=false;''", nullptr);
    sb_ask(cur->id, at, true);
}

// ---- the window ----
int sb_bar_h() const { return px(36); }

void sb_close() {
    ++sb_serial;
    kit_cancel(sb_timer);
    if (!sb_wnd) return;
    const HWND w = sb_wnd;
    sb_wnd = nullptr;
    sb_keyboard = sb_more = false;
    sb_hot = sb_focus = -1;
    sb_items.clear();
    sb_tips.close();
    DestroyWindow(w);
}
// Closes and gives the keyboard back to the page when the bar had it.
void sb_leave() {
    const bool had = sb_keyboard;
    sb_close();
    if (had && cur && cur->controller) cur->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void sb_away() {
    kit_cancel(sb_timer);
    sb_timer = kit_later(kSbAwayMs, [this, ia = alive]() {
        if (!*ia) return;
        sb_timer = 0;
        sb_leave();
    });
}

// Lays the buttons out, sizes and places the window.
void sb_place_window() {
    using selection_bar::Do;
    sb_items.clear();
    const int pad = px(4), h = sb_bar_h() - 2 * pad;
    int width = 0, height = 0;
    if (sb_more) {
        const int w = px(200);
        int y = pad;
        for (size_t i = 0; i < sb_buttons.size(); ++i) {
            const Do what = sb_buttons[i].what;
            if (what != Do::Never && what != Do::Off) continue;
            sb_items.push_back({static_cast<int>(i), RECT{pad, y, pad + w, y + h}, to_wide(ui_i18n::say(sb_buttons[i].label)), "",
                                what == Do::Never ? 0xE711 : 0xE74D});
            y += h + px(2);
        }
        width = w + 2 * pad;
        height = y - px(2) + pad;
    } else {
        int x = pad;
        bool more = false;
        auto add = [&](int button, const std::wstring& label, const std::string& tip, int icon) {
            const int w = icon ? px(34) : kit_text_width(hwnd, menu_font, label) + px(20);
            sb_items.push_back({button, RECT{x, pad, x + w, pad + h}, label, tip, icon});
            x += w + px(2);
        };
        for (size_t i = 0; i < sb_buttons.size(); ++i) {
            const selection_bar::Button& spec = sb_buttons[i];
            const int at = static_cast<int>(i);
            if (spec.what == Do::Never || spec.what == Do::Off) more = true;
            else if (spec.what == Do::Result) {  // a number with its unit: not translated
                add(at, to_wide(spec.label), ui_i18n::say("Copy " + spec.label), 0);
                x += px(7);  // the separator
            } else if (spec.what == Do::Link) add(at, L"", ui_i18n::say(spec.label), 0xE72D);
            else add(at, to_wide(ui_i18n::say(spec.label)), spec.what == Do::Search ? selection_bar::shown(spec.value) : "", 0);
        }
        if (more) add(-1, L"", ui_i18n::say("More"), 1);
        width = x - px(2) + pad;
        height = sb_bar_h();
    }
    RECT page{};
    if (cur && cur->controller) cur->controller->get_Bounds(&page);
    MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&page), 2);
    int x = std::clamp<int>(sb_at.x - width / 2, page.left, std::max<int>(page.left, page.right - width));
    int y = sb_keyboard ? page.top + px(8) : sb_at.y - px(12) - height;
    if (y < page.top) y = sb_at.y + px(12);
    SetWindowPos(sb_wnd, HWND_TOP, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    const int r = menu_radius(sb_bar_h());
    SetWindowRgn(sb_wnd, r > 0 ? CreateRoundRectRgn(0, 0, width + 1, height + 1, 2 * r, 2 * r) : nullptr, TRUE);
    std::vector<std::pair<RECT, std::wstring>> tips;
    for (const SbItem& it : sb_items) tips.push_back({it.r, to_wide(it.tip)});
    sb_tips.set(sb_wnd, tips);
    InvalidateRect(sb_wnd, nullptr, FALSE);
}

void sb_show(WinTab* t, const selection_bar::Read& read, POINT at, bool keyboard) {
    const selection_bar::Place place = sb_place(t);
    std::vector<selection_bar::Button> found = selection_bar::buttons(config, place, read);
    if (found.empty()) return;
    sb_close();
    sb_buttons = std::move(found);
    sb_text = read.text;
    sb_site = SitePrefs::host_of(place.url);
    sb_tab = t->id;
    sb_at = at;
    sb_keyboard = keyboard;
    kit_register(L"PerowSelectionBar", sb_proc);
    sb_wnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"PerowSelectionBar", L"", WS_POPUP, 0, 0, 10, 10, hwnd, nullptr,
                             GetModuleHandleW(nullptr), this);
    if (!sb_wnd) return;
    if (keyboard) {
        for (const auto& b : sb_buttons)
            if (b.what == selection_bar::Do::Copy) sb_focus = static_cast<int>(&b - sb_buttons.data());
        SetFocus(hwnd);  // its keys come through pt_key
    }
    sb_place_window();
    if (keyboard)  // the place of the focused button among the drawn ones
        for (size_t i = 0; i < sb_items.size(); ++i)
            if (sb_items[i].button == sb_focus) { sb_focus = static_cast<int>(i); break; }
    sb_away();
}

// ---- pressing ----
void sb_press(size_t item) {
    if (item >= sb_items.size()) return;
    if (sb_items[item].button < 0) {  // "More": the bar's content is replaced in the same place
        sb_more = true;
        sb_focus = sb_keyboard ? 0 : -1;
        sb_hot = -1;
        sb_place_window();
        sb_away();
        return;
    }
    const selection_bar::Button button = sb_buttons[static_cast<size_t>(sb_items[item].button)];
    const std::string text = sb_text, opened = sb_site;
    const int tab = sb_tab;
    sb_leave();
    WinTab* src = find_tab_id(tab);
    // Nothing happens unless the page shown is still on the website the bar was opened on.
    if (!src || opened.empty() || SitePrefs::host_of(sb_place(src).url) != opened) return;
    sb_act(src, button, text);
}

void sb_act(WinTab* src, const selection_bar::Button& button, const std::string& text) {
    using selection_bar::Do;
    switch (button.what) {
        case Do::Copy:
            // Longer than what was read: the page hands over all of it.
            if (button.value == "page")
                pt_worlds.run(src->webview.Get(), kSbWorld, "String(window.getSelection())", [this, ia = alive](bool has, std::string all) {
                    if (*ia && has) copy_text_win32(hwnd, all);
                });
            else copy_text_win32(hwnd, text);
            break;
        case Do::Result:
            copy_text_win32(hwnd, button.value);
            set_toast("Copied");
            break;
        case Do::Search: {
            const std::string q = ui_life::clean_selection(text);
            if (q.empty() || src->goudp_view) break;
            const ui_life::TabMode m = ui_life::inherited_tab_mode(src->isolated, src->tor, config.tor_whole_browser);
            open_tab(config.search_url_for(url_encode(q)), true, m.isolated, m.tor);
            break;
        }
        case Do::Highlight:
        case Do::Link:
            if (src != cur) select_tab(src);  // both work on the tab in front
            run_action(button.what == Do::Highlight ? "highlight" : "copy_text_link");
            break;
        case Do::Never: {  // "Not on this website"
            if (sb_private(src)) break;  // it would store the address
            const std::string site = button.value;
            if (site.empty()) break;
            std::string& list = config.selection_bar_never_sites;
            // The newest stands first: a full list loses its oldest entry.
            list = UserConfig::sanitize_selection_bar_never_sites(list.empty() ? site : site + "," + list);
            config.save();
            show_status_toast_action("The bar stays away on " + site + ".", "Undo", [this, site]() {
                std::istringstream in(config.selection_bar_never_sites);
                std::string kept;
                for (std::string h; std::getline(in, h, ',');)
                    if (h != site) kept += (kept.empty() ? "" : ",") + h;
                config.selection_bar_never_sites = kept;
                config.save();
                sb_sync();
            }, 7000);
            break;
        }
        case Do::Off:  // "Never show this bar"; Settings turns it on again
            config.selection_bar = false;
            config.save();
            break;
    }
}

// Keys while the keyboard is in the bar: the arrows go round, Escape closes, Enter and Space press. True = used up.
bool sb_key(unsigned vk) {
    if (!sb_wnd || !sb_keyboard) return false;
    const bool back = vk == VK_LEFT || vk == VK_UP || (vk == VK_TAB && (GetKeyState(VK_SHIFT) & 0x8000));
    const int n = static_cast<int>(sb_items.size());
    if (n && (back || vk == VK_RIGHT || vk == VK_DOWN || vk == VK_TAB)) {
        sb_focus = sb_focus < 0 ? 0 : (sb_focus + (back ? n - 1 : 1)) % n;
        InvalidateRect(sb_wnd, nullptr, FALSE);
        sb_away();
        return true;
    }
    if (vk == VK_RETURN || vk == VK_SPACE) {
        if (sb_focus >= 0) sb_press(static_cast<size_t>(sb_focus));
        return true;
    }
    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) return false;
    sb_leave();
    return vk == VK_ESCAPE;
}

void sb_paint() {
    KitPaint p(sb_wnd);
    const HDC dc = p.dc;
    fill_rc(dc, p.rc, col.panel);
    round_box(dc, p.rc, menu_radius(sb_bar_h()), col.panel, col.border, 1, col.panel);
    for (size_t i = 0; i < sb_items.size(); ++i) {
        const SbItem& it = sb_items[i];
        const bool hot = static_cast<int>(i) == sb_hot, focused = sb_keyboard && static_cast<int>(i) == sb_focus;
        if (hot || focused)
            round_box(dc, it.r, ctl_radius(it.r.bottom - it.r.top), col.card, focused ? col.accent : col.card, 1, col.panel);
        if (sb_more) {
            draw_text_rc(dc, std::wstring(1, static_cast<wchar_t>(it.icon)), RECT{it.r.left + px(8), it.r.top, it.r.left + px(26), it.r.bottom},
                         col.fg, icon_font, DT_CENTER | DT_VCENTER);
            draw_text_rc(dc, it.label, RECT{it.r.left + px(36), it.r.top, it.r.right - px(4), it.r.bottom}, col.fg, menu_font,
                         DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        } else if (it.icon == 1) {  // three dots, one under the other
            const int cx = (it.r.left + it.r.right) / 2, cy = (it.r.top + it.r.bottom) / 2, d = std::max(2, px(3));
            for (int k = -1; k <= 1; ++k) fill_rc(dc, RECT{cx - d / 2, cy + k * px(6) - d / 2, cx - d / 2 + d, cy + k * px(6) - d / 2 + d}, col.fg);
        } else if (it.icon) {
            draw_text_rc(dc, icons_fluent ? std::wstring(1, static_cast<wchar_t>(it.icon)) : std::wstring(L"\x2197"), it.r, col.fg, icon_font,
                         DT_CENTER | DT_VCENTER);
        } else {
            const bool result = it.button >= 0 && sb_buttons[static_cast<size_t>(it.button)].what == selection_bar::Do::Result;
            draw_text_rc(dc, it.label, it.r, col.fg, result ? tab_font_active : menu_font, DT_CENTER | DT_VCENTER);
            if (result) fill_rc(dc, RECT{it.r.right + px(4), it.r.top + px(4), it.r.right + px(4) + 1, it.r.bottom - px(4)}, col.border);
        }
    }
}

int sb_item_at(LPARAM lp) const {
    const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    for (size_t i = 0; i < sb_items.size(); ++i)
        if (PtInRect(&sb_items[i].r, pt)) return static_cast<int>(i);
    return -1;
}

static LRESULT CALLBACK sb_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self || !*self->alive || self->sb_wnd != h) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;  // the page keeps the keyboard and its selection
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: self->sb_paint(); return 0;
        case WM_MOUSEMOVE: {
            const int at = self->sb_item_at(lp);
            if (at != self->sb_hot) { self->sb_hot = at; InvalidateRect(h, nullptr, FALSE); }
            if (!self->sb_tracking) {
                TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
                TrackMouseEvent(&t);
                self->sb_tracking = true;
                kit_cancel(self->sb_timer);  // it stays while the pointer is on it
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->sb_tracking = false;
            self->sb_hot = -1;
            InvalidateRect(h, nullptr, FALSE);
            self->sb_away();
            return 0;
        case WM_LBUTTONUP: {
            const int at = self->sb_item_at(lp);
            // Not from inside the window's own message: pressing destroys it.
            if (at >= 0) self->post_ui([self, at, ia = self->alive]() { if (*ia && self->sb_wnd) self->sb_press(static_cast<size_t>(at)); });
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
