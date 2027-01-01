// The toolbar of macOS as Linux has it (by roman a. s. arco): the security pill, the side panel, "What is playing" and
// key buttons, and the words with keys on the pointer. Where the buttons stand is decided in mac_panels_logic.hpp.
// Members of BrowserApp::Impl, included inside it. Main thread only.
#pragma once

NSButton* mac_sec_pill = nil;
NSButton* mac_side_btn = nil;
NSButton* mac_playing_btn = nil;
NSButton* mac_key_btn = nil;
NSView* mac_key_dot = nil;
std::string mac_key_tip;  // the key button's own words, when the password manager gives some
std::function<void(const std::string&)> mac_run_action;  // the controller's -runAction: (mac_panels_wire.hpp)
std::string mac_shown_language;     // the language the menus and buttons were last built in
std::function<void()> mac_relabel;  // builds them again (mac_panels_wire.hpp)

// After the language setting may have changed. Rebuilds on the next turn of the main loop: the caller may be a menu's action.
void mac_language_sync() {
    if (!mac_relabel || config.ui_language == mac_shown_language) return;
    mac_shown_language = config.ui_language;
    auto guard = alive;
    auto run = mac_relabel;
    dispatch_async(dispatch_get_main_queue(), ^{ if (guard->load()) run(); });
}

// A button like the others of the bar; apply_layout() places it.
NSButton* mac_tb_button(NSString* symbol, const char* name, NSString* fallback, std::function<void()> press) {
    NSImage* img = hy_symbol(symbol, hy_mac_say(name), 18);
    HyMacButton* b = [[HyMacButton alloc] initWithFrame:NSZeroRect];
    if (img) {
        b.image = img;
        b.imagePosition = NSImageOnly;
        b.title = @"";
    } else {
        b.title = fallback;
        b.font = [NSFont systemFontOfSize:19];
    }
    b.bordered = NO;
    [b setButtonType:NSButtonTypeMomentaryChange];
    b.translatesAutoresizingMaskIntoConstraints = NO;
    b.toolTip = hy_mac_say(name);
    b.wantsLayer = YES;
    auto guard = alive;
    b.press = ^{ if (guard->load()) press(); };
    b.target = b;
    b.action = @selector(fire:);
    NSLayoutConstraint* w = [b.widthAnchor constraintGreaterThanOrEqualToConstant:44];
    NSLayoutConstraint* h = [b.heightAnchor constraintEqualToConstant:44];
    w.active = YES;
    h.active = YES;
    btn_size.push_back(w);
    btn_size.push_back(h);
    return b;
}

// Makes the added buttons. Before the first apply_layout().
void mac_tb_install() {
    if (mac_sec_pill) return;
    ui_i18n::ui_language_source() = &config.ui_language;  // say() follows the language setting
    mac_side_btn = mac_tb_button(@"sidebar.left", "Side panel", @"\xE2\x96\xA4", [this]() { mac_sp_toggle(); });
    mac_playing_btn = mac_tb_button(@"music.note", "What is playing", @"\xE2\x99\xAB",
                                    [this]() { mac_panels::playing_clicked(*this); });
    mac_key_btn = mac_tb_button(@"key", "Sign in with a saved password", @"Key", [this]() { mac_panels::key_clicked(*this); });

    NSView* dot = [[NSView alloc] initWithFrame:NSZeroRect];
    dot.wantsLayer = YES;
    dot.layer.cornerRadius = 3.5;
    dot.translatesAutoresizingMaskIntoConstraints = NO;
    dot.hidden = YES;
    [mac_key_btn addSubview:dot];
    [NSLayoutConstraint activateConstraints:@[
        [dot.widthAnchor constraintEqualToConstant:7], [dot.heightAnchor constraintEqualToConstant:7],
        [dot.topAnchor constraintEqualToAnchor:mac_key_btn.topAnchor constant:10],
        [dot.trailingAnchor constraintEqualToAnchor:mac_key_btn.trailingAnchor constant:-10],
    ]];
    mac_key_dot = dot;

    HyMacPill* pill = [[HyMacPill alloc] initWithFrame:NSZeroRect];
    pill.bordered = NO;
    [pill setButtonType:NSButtonTypeMomentaryChange];
    pill.translatesAutoresizingMaskIntoConstraints = NO;
    pill.wantsLayer = YES;
    pill.layer.cornerRadius = 11;
    auto guard = alive;
    pill.press = ^{ if (guard->load() && mac_run_action) mac_run_action("page_info"); };
    pill.target = pill;
    pill.action = @selector(fire:);
    mac_sec_pill = pill;
}

// The key button's default (no saved-login list in this build): the passwords page.
void mac_key_default() {
    if (create_tab) create_tab("perow://passwords/", false, false);
}

NSView* mac_menu_view() const { return bar_buttons.size() > 11 ? bar_buttons[11] : nil; }

bool mac_tb_detached(NSView* v) const {
    NSStackView* bar = (NSStackView*)top_bar;
    return v && (v.superview == nil || [bar.detachedViews containsObject:v]);
}
// Where a list under a toolbar button opens: that button, or the menu button when a narrow window has no room for it.
NSView* mac_tb_anchor(NSView* button) const {
    return (!button || button.hidden || mac_tb_detached(button)) ? mac_menu_view() : button;
}

// Called by apply_layout() with the views of the shared plan: adds them and the two buttons the plan does not name.
void mac_tb_place(NSStackView* bar, const std::vector<NSView*>& planned) {
    NSView* bookmark = bar_buttons.size() > 4 ? bar_buttons[4] : nil;
    const std::vector<NSView*> all = mac_panels::with_extras<NSView*>(planned, bookmark, downloads_btn, mac_menu_view(),
                                                                     mac_side_btn, mac_playing_btn);
    for (NSView* v : all) {
        [bar addArrangedSubview:v];
        if (v == mac_side_btn) [bar setVisibilityPriority:mac_panels::kSidePriority forView:v];
        else if (v == mac_playing_btn) [bar setVisibilityPriority:mac_panels::kPlayingPriority forView:v];
        else if (v == mac_key_btn) [bar setVisibilityPriority:mac_panels::kKeyPriority forView:v];
        else if (v == mac_sec_pill) [bar setVisibilityPriority:mac_panels::kSecurityPriority forView:v];
    }
}

// Pill, dot, which buttons show and the words on the pointer follow the shown tab and the settings.
void mac_tb_update() {
    if (!mac_sec_pill) return;
    const ThemePalette p = config.palette();
    WKWebView* wv = active_view();
    std::string u = (wv && wv.URL.absoluteString) ? std::string(wv.URL.absoluteString.UTF8String ?: "") : std::string();
    if (active_is_goudp()) u = "goudp://";
    else if (u.empty()) u = "about:blank";  // nothing loaded yet
    const mac_panels::Badge badge = mac_panels::badge_of(addrbar::security_state(u, wv && p3::view_shows_error_page(wv)));
    const std::string on_danger = p.on_danger.empty() ? std::string("#ffffff") : p.on_danger;
    mac_sec_pill.attributedTitle = [[NSAttributedString alloc] initWithString:hy_mac_say(badge.word) attributes:@{
        NSFontAttributeName: hy_ui_font(11),
        NSForegroundColorAttributeName: hy_color(badge.warn ? on_danger : p.muted)}];
    mac_sec_pill.layer.backgroundColor = hy_color(badge.warn ? p.danger : p.card).CGColor;
    [mac_sec_pill invalidateIntrinsicContentSize];

    NSColor* fg = hy_color(p.fg);
    for (NSButton* b : {mac_side_btn, mac_playing_btn, mac_key_btn}) b.contentTintColor = fg;
    mac_side_btn.layer.cornerRadius = 8;
    mac_side_btn.layer.backgroundColor = (mac_sp_shown() ? hy_color(p.card) : [NSColor clearColor]).CGColor;  // open
    mac_playing_btn.hidden = !mac_panels::playing_visible(*this);
    const mac_panels::KeyLook key = mac_panels::key_look(*this, config.password_manager_enabled && vault_available());
    mac_key_btn.hidden = !key.shown;
    mac_key_btn.layer.cornerRadius = 8;
    mac_key_btn.layer.backgroundColor = (key.open ? hy_color(p.card) : [NSColor clearColor]).CGColor;
    mac_key_dot.layer.backgroundColor = hy_color(p.accent).CGColor;
    mac_key_dot.hidden = !key.dot;
    mac_key_tip = key.tip;
    mac_tb_tips();
}

void mac_tb_tips() {
    const auto& seen = privacy.stats();
    for (const auto& t : toolbar_tips::kTips) {
        using B = toolbar_tips::Button;
        auto bar = [this](std::size_t i) -> NSButton* { return i < bar_buttons.size() ? bar_buttons[i] : nil; };
        NSButton* b = nil;
        switch (t.button) {
            case B::Back: b = bar(0); break;
            case B::Forward: b = bar(1); break;
            case B::Reload: b = bar(2); break;
            case B::Home: b = bar(3); break;
            case B::PageInfo: b = mac_sec_pill; break;
            case B::Bookmark: b = bar(4); break;
            case B::SidePanel: b = mac_side_btn; break;
            case B::Downloads: b = bar(6); break;
            case B::Passwords: b = mac_key_btn; break;
            case B::Playing: b = mac_playing_btn; break;
            case B::Ai: b = bar(9); break;
            case B::Privacy: b = bar(5); break;
            case B::Settings: b = bar(10); break;
            case B::Extensions: b = bar(8); break;
            case B::Menu: b = bar(11); break;
            case B::NewTab: b = bar(7); break;
        }
        if (!b) continue;
        std::string name = t.button == B::Privacy ? toolbar_tips::privacy_name(seen.observed_trackers, seen.cookie_count)
                                                  : std::string(t.name);
        if (t.button == B::Passwords && !mac_key_tip.empty()) name = mac_key_tip;
        const std::string keys = *t.action ? first_keys(keymap, t.action) : std::string();
        if (t.button == B::Reload) {
            name = keys.empty() ? std::string("Reload, Shift+click to bypass cache")
                                : "Reload (" + mac_texts::keys(keys) + "), Shift+click to bypass cache";
            b.toolTip = hy_mac_say(name);
            b.accessibilityLabel = hy_mac_say("Reload");
            continue;
        }
        if (t.button != B::Bookmark) b.accessibilityLabel = hy_mac_say(name);  // the star's says what a click does
        b.toolTip = hy_mac_ns(mac_texts::tip(name, keys));
    }
    if (p0_zoom_chip) p0_zoom_chip.toolTip = hy_mac_say("Zoom level: click to reset");
}
