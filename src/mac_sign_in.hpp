#pragma once
// Saved passwords in web pages on macOS (by roman a. s. arco): the watcher of a tab, the list of saved logins under the
// key button, the dot on it and the offer to save a login. Same rules as gtk_sign_in.hpp and gtk_save_login.hpp:
// everything a page says is only a reason to look, nothing is filled without a choice, no form is sent, and a password
// is never logged, shown or kept. (An NSString made from a secret cannot be wiped; the C++ copies are.)
//
// browser_ui_macos.mm includes this inside namespace horeyeus, after hy_color and hy_symbol; mac_sign_in_views.hpp and
// mac_sign_in_logic.hpp are included at the top. It has no includes of its own.

namespace mac_sign_in {

// What the browser window gives this file. All calls are on the main thread.
struct Host {
    UserConfig* config = nullptr;
    std::shared_ptr<std::atomic<bool>> alive;  // false once the window is going away
    std::function<Vault*()> vault;             // nullptr when the vault cannot be used on this Mac
    // False when the view is not a tab's.
    std::function<bool(WKWebView*, bool& isolated, bool& tor_tab, bool& goudp)> tab_of;
    std::function<WKWebView*()> active;                   // the tab in front
    std::function<std::vector<WKWebView*>()> in_front;    // the tabs on the screen (two with split screen)
    std::function<bool()> full_screen;
    std::function<NSWindow*()> window;
    std::function<NSView*()> page_area;                   // where the pages are
    std::function<void(const std::string&)> toast, fill;  // fill: the id of a login, into the tab in front
    std::function<void()> open_passwords, lock, reload_password_pages, key_changed;
};

class Passwords {
public:
    explicit Passwords(Host host) : host_(std::move(host)) {
        ids_ = [NSMapTable weakToStrongObjectsMapTable];
        target_ = [[HoreyeusSignInTarget alloc] init];
        // The target outlives this object inside a tab's content controller: every block looks at `alive` first.
        auto alive = host_.alive;
        Passwords* me = this;
        target_.onMessage = ^(WKScriptMessage* m) { if (alive->load()) me->message(m); };
        target_.rowCount = ^NSInteger { return alive->load() ? static_cast<NSInteger>(me->logins_.size()) : 0; };
        target_.rowView = ^NSView*(NSInteger row) { return alive->load() ? me->row_view(row) : nil; };
        target_.onRow = ^(NSInteger row) {
            if (alive->load() && row >= 0 && static_cast<size_t>(row) < me->logins_.size()) me->activate(me->logins_[static_cast<size_t>(row)]);
        };
        target_.onTyped = ^{ if (alive->load()) me->typed(); };
        target_.onResign = ^(NSWindow* w) { if (alive->load() && w == me->panel_) me->close(false); };
    }
    ~Passwords() {
        stop_monitor();
        [save_timer_ invalidate];
        [unlock_timer_ invalidate];
        questions_.clear();
    }
    Passwords(const Passwords&) = delete;
    Passwords& operator=(const Passwords&) = delete;

    // ==================== TABS ====================
    // The watcher and the save listener of a new view, each in a script world of its own that the page's scripts can
    // neither see nor call. Never in an isolated or Tor tab.
    void add_scripts(WKUserContentController* ucc, bool private_view) {
        if (private_view) return;
        WKContentWorld* watch = [WKContentWorld worldWithName:@(sign_in::kWorld)];
        WKContentWorld* vault = [WKContentWorld worldWithName:@(sign_in_port::kVaultWorld)];
        [ucc addScriptMessageHandler:target_ contentWorld:watch name:@(sign_in::kHandler)];
        [ucc addScriptMessageHandler:target_ contentWorld:vault name:@(kSaveHandler)];
        const auto add = [ucc](const std::string& source, WKContentWorld* world) {
            [ucc addUserScript:[[WKUserScript alloc] initWithSource:[NSString stringWithUTF8String:source.c_str()]
                                                      injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                                   forMainFrameOnly:YES
                                                     inContentWorld:world]];
        };
        add(sign_in::watch_script(), watch);
        add(offer_script(), vault);
    }
    // A new document is in the view. Its address is kept: WKWebView.URL shows the next page while that still loads.
    void committed(WKWebView* wv) {
        bool isolated = false, tor = false, goudp = false;
        if (!wv || !host_.tab_of(wv, isolated, tor, goudp)) return;
        const uint64_t id = id_of(wv);
        Tab& tab = tabs_[id];
        tab = Tab{};
        tab.address = wv.URL.absoluteString ? std::string(wv.URL.absoluteString.UTF8String ?: "") : std::string();
        if (panel_ && tab_ == id) close(false);
        refresh(wv);
    }
    // The tab closed or got another view: the list, the question and what was read in the old one go with it.
    void view_gone(WKWebView* wv) {
        if (!wv) return;
        const uint64_t id = id_of(wv);
        if (panel_ && tab_ == id) close(false);
        tabs_.erase(id);
        [ids_ removeObjectForKey:wv];
        questions_.tab_closed(id);
        if (questions_.asked.empty()) hide_bar();
        promote();
        start_save_timer();
    }
    // Called whenever the tab strip is rebuilt; acts only when other tabs are on the screen than last time.
    void front_changed() {
        std::vector<uint64_t> now;
        for (WKWebView* view : host_.in_front())
            if (view) now.push_back(id_of(view));
        if (now == front_) return;
        front_ = now;
        WKWebView* wv = host_.active();
        if (panel_ && (!wv || id_of(wv) != tab_)) close(false);
        if (wv) refresh(wv);
        promote();
        start_save_timer();
    }
    // Locked, unlocked, changed, or the manager switched on or off outside the list.
    void vault_changed() {
        Vault* vault = host_.vault();
        if (panel_ && (!host_.config->password_manager_enabled || (showed_logins_ && (!vault || !vault->unlocked())))) close(false);
        vault_opened();
        if (WKWebView* wv = host_.active()) refresh(wv);
        if (host_.key_changed) host_.key_changed();
    }

    // ==================== THE KEY BUTTON AND THE ACTIONS ====================
    KeyState key_state() const {
        KeyState s;
        s.shown = host_.config->password_manager_enabled;
        s.dot = s.shown && dot_;
        s.open = panel_ != nil && on_key_;
        s.tip = ui_i18n::say(s.dot ? "Password manager: this page has a sign-in field" : "Password manager");
        return s;
    }
    // A click on the key button while the list is open by hand has just closed it: it stays closed.
    void key_clicked() {
        if (now_ms() - closed_by_click_ms_ < 250) return;
        // The button was clicked, not the menu or a key: the list hangs under the pointer.
        NSEvent* e = NSApp.currentEvent;
        key_x_ = e && e.window == host_.window() &&
                         (e.type == NSEventTypeLeftMouseUp || e.type == NSEventTypeLeftMouseDown)
                     ? e.locationInWindow.x : -1;
        open_by_hand();
    }
    // The shortcut "sign_in".
    void open() {
        key_x_ = -1;
        open_by_hand();
    }
    // The shortcut "question_bar": the keyboard goes to "Save" or "Update". False: no bar is shown.
    bool focus_bar() {
        if (!bar_shown_ || bar_hidden_by_video_ || !bar_yes_) return false;
        [host_.window() makeFirstResponder:bar_yes_];
        return true;
    }
    // The shortcut "save_password".
    void save_asked() {
        if (!answer()) host_.toast(ui_i18n::say("There is no password to save."));
    }

    // ==================== A FORM IS SENT ====================
    // WebKit said a form of the main frame is going (also form.submit(), which fires no event). The scan is asked for
    // before the navigation is allowed, so it runs in the page that sends.
    void form_submitted(WKWebView* wv) {
        const std::string at = address(wv);
        if (!may_ask(wv, at)) return;
        auto alive = host_.alive;
        Passwords* me = this;
        __weak WKWebView* weak = wv;
        [wv evaluateJavaScript:[NSString stringWithUTF8String:save_login::scan_script().c_str()]
                       inFrame:nil
                inContentWorld:[WKContentWorld worldWithName:@(sign_in_port::kVaultWorld)]
             completionHandler:^(id result, NSError* error) {
                 WKWebView* view = weak;
                 if (alive->load() && view) me->scanned(view, at, result);
             }];
    }

    // ==================== THE QUESTION BAR ====================
    // The bar sits between `above` and what is returned; the pages hang from that. Called at every new window layout.
    NSLayoutYAxisAnchor* place_bar(NSView* root, NSLayoutYAxisAnchor* above, NSLayoutXAxisAnchor* leading,
                                   NSMutableArray<NSLayoutConstraint*>* constraints) {
        if (!bar_) make_bar();
        if (bar_.superview != root) [root addSubview:bar_];
        [constraints addObjectsFromArray:@[[bar_.topAnchor constraintEqualToAnchor:above],
                                           [bar_.leadingAnchor constraintEqualToAnchor:leading],
                                           [bar_.trailingAnchor constraintEqualToAnchor:root.trailingAnchor]]];
        show_bar_state();
        return bar_.bottomAnchor;
    }
    // A video fills the window, or no longer does.
    void full_screen_changed(bool on) {
        bar_hidden_by_video_ = on;
        if (on) close(false);
        show_bar_state();
    }
    // The language changed: an open list closes (its words are old) and the save bar is worded again.
    void language_changed() {
        if (panel_) close(false);
        show_bar_state();
    }


private:
    struct Tab {
        std::string address;
        bool has_field = false, shown_here = false;
        int64_t tabbed_until = 0;  // Tab closed the list: until then the next field opens it
    };

    Host host_;
    HoreyeusSignInTarget* target_ = nil;
    NSMapTable<WKWebView*, NSNumber*>* ids_ = nil;
    uint64_t numbers_ = 0;
    std::map<uint64_t, Tab> tabs_;
    std::vector<uint64_t> front_;  // the tabs that were on the screen
    bool dot_ = false, unlock_offered_ = false;

    // The open list.
    HoreyeusSignInPanel* panel_ = nil;
    HoreyeusSignInBox* box_ = nil;
    NSScrollView* scroll_ = nil;
    HoreyeusSignInTable* table_ = nil;
    NSSecureTextField* field_ = nil;
    NSView* field_box_ = nil;
    NSMutableArray<NSView*>* views_ = nil;  // one per item; the container itself for the ones the table draws
    std::vector<Item> items_;
    std::vector<int> logins_;               // positions of the logins in items_: the rows of the table
    uint64_t tab_ = 0;
    std::string site_;
    bool by_hand_ = false, on_key_ = false, busy_ = false, showed_logins_ = false, closing_ = false;
    int focus_ = -1;
    PressArm arm_;
    unsigned short arm_code_ = 0;
    id monitor_ = nil;
    NSTimer* unlock_timer_ = nil;
    int64_t closed_by_click_ms_ = -1000000;
    CGFloat key_x_ = -1;
    NSPoint top_left_{0, 0};

    // The question.
    save_login_ui::Questions questions_;
    NSView* bar_ = nil;
    NSLayoutConstraint* bar_height_ = nil;
    NSMutableArray<NSLayoutConstraint*>* bar_widths_ = nil;
    NSTextField* bar_label_ = nil;
    HoreyeusSignInButton* bar_yes_ = nil;
    HoreyeusSignInButton* bar_never_ = nil;
    HoreyeusSignInButton* bar_close_ = nil;
    NSTimer* save_timer_ = nil;
    bool bar_shown_ = false, bar_hidden_by_video_ = false;

    static constexpr CGFloat kInner = 360, kPad = 12, kRow = 36, kLine = 34;

    static int64_t now_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    static NSString* text(const std::string& s) { return [NSString stringWithUTF8String:s.c_str()] ?: @""; }
    static NSString* said(const std::string& s) { return text(ui_i18n::say(s)); }

    uint64_t id_of(WKWebView* wv) {
        NSNumber* n = [ids_ objectForKey:wv];
        if (n) return n.unsignedLongLongValue;
        [ids_ setObject:@(++numbers_) forKey:wv];
        return numbers_;
    }
    bool private_view(WKWebView* wv) {
        bool isolated = false, tor = false, goudp = false;
        if (!host_.tab_of(wv, isolated, tor, goudp)) return true;
        return private_tab(isolated, tor, host_.config->tor_whole_browser, goudp);
    }
    // The address of the page shown, never one still loading; "" for a view nothing was committed in.
    std::string address(WKWebView* wv) {
        if (!wv) return {};
        const auto it = tabs_.find(id_of(wv));
        return it == tabs_.end() ? std::string() : it->second.address;
    }
    bool may_ask(WKWebView* wv, const std::string& uri) {
        bool isolated = false, tor = false, goudp = false;
        if (!wv || !host_.tab_of(wv, isolated, tor, goudp)) return false;
        return save_login::may_ask(*host_.config, uri, isolated, tor || host_.config->tor_whole_browser, goudp);
    }

    // id, user name for the page in front; never a password. `by_hand`: also a login saved without this page's port.
    std::vector<std::pair<std::string, std::string>> saved(const std::string& uri, bool by_hand) {
        std::vector<std::pair<std::string, std::string>> out;
        Vault* vault = host_.vault();
        if (!host_.config->password_manager_enabled || !vault || !vault->unlocked() || uri.rfind("https://", 0) != 0) return out;
        std::vector<VaultEntry> matches = vault->for_host(Vault::normalize_host(uri), by_hand);
        for (const auto& e : matches) out.emplace_back(e.id, e.username);
        Vault::wipe(matches);
        return out;
    }
    // The browser's word about the tab in front. False: manager off, or `wv` is not in front.
    bool ask_state(WKWebView* wv, sign_in::State& state, std::string& site, const char* word) {
        state = sign_in::State{};
        bool isolated = false, tor = false, goudp = false;
        Vault* vault = host_.vault();
        if (!host_.config->password_manager_enabled || !vault || !wv || wv != host_.active() ||
            !host_.tab_of(wv, isolated, tor, goudp))
            return false;
        const std::string uri = goudp ? std::string() : address(wv);
        site = Vault::normalize_host(uri);
        const Tab& tab = tabs_[id_of(wv)];
        state.word = word;
        state.https = uri.rfind("https://", 0) == 0;
        state.may_ask = save_login::may_ask(*host_.config, uri, isolated, tor || host_.config->tor_whole_browser, goudp);
        state.full_screen = host_.full_screen();
        state.vault = vault->exists();
        state.unlocked = vault->unlocked();
        state.shown_here = tab.shown_here;
        state.unlock_offered = unlock_offered_;
        state.logins = static_cast<int>(saved(uri, false).size());
        return true;
    }
    void refresh(WKWebView* wv) {
        sign_in::State state;
        std::string site;
        const bool front = ask_state(wv, state, site, "seen");
        if (!front && wv != host_.active()) return;  // the button shows the tab in front
        const bool on = front && tabs_[id_of(wv)].has_field && sign_in::decide(state) == sign_in::Show::Dot;
        if (on == dot_) return;
        dot_ = on;
        if (host_.key_changed) host_.key_changed();
    }

    // A word of the watcher, or a scan of the save listener. Only the main frame of an ordinary tab, and only when the
    // sender's origin is that of the page the tab shows.
    void message(WKScriptMessage* m) {
        WKWebView* wv = m.webView;
        if (!wv || !host_.config->password_manager_enabled || !m.frameInfo.mainFrame || private_view(wv)) return;
        if (![m.body isKindOfClass:[NSString class]]) return;
        const std::string uri = address(wv);
        WKSecurityOrigin* from = m.frameInfo.securityOrigin;
        if (!origin_matches(std::string(from.protocol.UTF8String ?: ""), std::string(from.host.UTF8String ?: ""),
                            static_cast<long>(from.port), uri))
            return;
        if ([m.name isEqualToString:@(kSaveHandler)]) {
            scanned(wv, uri, m.body);
            return;
        }
        NSString* body = (NSString*)m.body;
        if (![m.name isEqualToString:@(sign_in::kHandler)] || body.length > 8) return;
        const std::string word = body.UTF8String ?: "";
        if (!sign_in::page_word(word)) return;
        Tab& tab = tabs_[id_of(wv)];
        tab.has_field = true;
        sign_in::State state;
        std::string site;
        if (!ask_state(wv, state, site, word.c_str())) return;
        if (word == "field" && now_ms() < tab.tabbed_until) {
            tab.tabbed_until = 0;
            state.shown_here = state.unlock_offered = false;  // the person did not turn the list down, they went on
        }
        const sign_in::Show what = sign_in::decide(state);
        if ((what == sign_in::Show::List || what == sign_in::Show::Unlock) && !panel_) show(wv, state, site, false);
        refresh(wv);
    }

    // The answer of scan_script(). It holds the password: never logged, our copy is wiped here. `uri` is the browser's
    // address of the page that was scanned.
    void scanned(WKWebView* wv, const std::string& uri, id result) {
        if (![result isKindOfClass:[NSString class]]) return;
        NSString* ns = (NSString*)result;
        if (ns.length == 0 || ns.length > 64 * 1024 || !may_ask(wv, uri)) return;
        std::string json = ns.UTF8String ?: "";
        save_login::Login login;
        const bool found = save_login::pick(uri, json, login);
        Vault::wipe(json);
        if (found) ask_to_save(wv, login);
        Vault::wipe(login.user);
        Vault::wipe(login.password);
    }

    // ==================== THE LIST ====================
    void open_by_hand() {
        if (!host_.config->password_manager_enabled) {
            host_.toast(ui_i18n::say("Password Manager is turned off."));
            return;
        }
        WKWebView* wv = host_.active();
        if (!host_.vault()) {  // the passwords page says why it cannot be used
            host_.open_passwords();
            return;
        }
        sign_in::State state;
        std::string site;
        if (ask_state(wv, state, site, "")) show(wv, state, site, true);
    }

    void show(WKWebView* wv, const sign_in::State& state, const std::string& site, bool by_hand) {
        close(false);
        NSWindow* window = host_.window();
        if (!window || window.attachedSheet) return;
        tab_ = id_of(wv);
        site_ = site;
        by_hand_ = by_hand;
        const ThemePalette p = host_.config->palette();
        panel_ = [[HoreyeusSignInPanel alloc] initWithContentRect:NSMakeRect(0, 0, kInner + 2 * kPad, 100)
                                                       styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                                         backing:NSBackingStoreBuffered
                                                           defer:NO];
        panel_.releasedWhenClosed = NO;
        panel_.becomesKeyOnlyIfNeeded = YES;
        panel_.opaque = NO;
        panel_.backgroundColor = NSColor.clearColor;
        panel_.hasShadow = YES;
        panel_.appearance = window.appearance;
        panel_.delegate = target_;
        auto alive = host_.alive;
        Passwords* me = this;
        panel_.onKey = ^BOOL(NSEvent* e) { return alive->load() && me->key(e) ? YES : NO; };
        box_ = [[HoreyeusSignInBox alloc] initWithFrame:NSMakeRect(0, 0, kInner + 2 * kPad, 100)];
        box_.wantsLayer = YES;
        box_.layer.backgroundColor = hy_color(p.panel).CGColor;
        box_.layer.borderColor = hy_color(p.border).CGColor;
        box_.layer.borderWidth = 1;
        box_.layer.cornerRadius = radius(36, 12);
        box_.layer.masksToBounds = YES;
        panel_.contentView = box_;
        contents(state);

        // Where: centred under the key button, else the upper right corner of the page.
        NSView* page = host_.page_area();
        const NSRect in_window = page ? [page convertRect:page.bounds toView:nil] : window.contentView.bounds;
        const NSRect area = [window convertRectToScreen:in_window];
        const CGFloat width = kInner + 2 * kPad;
        on_key_ = key_x_ >= 0;
        CGFloat x = NSMaxX(area) - width - 8;
        if (on_key_) x = [window convertRectToScreen:NSMakeRect(key_x_, 0, 1, 1)].origin.x - width / 2;
        x = std::max<CGFloat>(NSMinX(window.frame) + 8, std::min<CGFloat>(x, NSMaxX(window.frame) - 8 - width));
        top_left_ = NSMakePoint(x, NSMaxY(area) - 4);
        arrange();
        [window addChildWindow:panel_ ordered:NSWindowAbove];
        start_monitor();
        tabs_[tab_].shown_here = true;
        if (by_hand) {
            [panel_ makeKeyAndOrderFront:nil];
            focus_first();
        } else {
            [panel_ orderFront:nil];
            if (state.vault && !state.unlocked) unlock_offered_ = true;
        }
        if (on_key_ && host_.key_changed) host_.key_changed();
    }

    // Closes the list. `to_page` gives the keyboard back to the page (Escape, a row).
    void close(bool to_page) {
        if (!panel_ || closing_) return;
        closing_ = true;
        HoreyeusSignInPanel* panel = panel_;
        const bool was_on_key = on_key_;
        stop_monitor();
        [unlock_timer_ invalidate];
        unlock_timer_ = nil;
        if (field_) field_.stringValue = @"";
        const bool had_keyboard = panel.keyWindow;
        panel.delegate = nil;
        table_.dataSource = nil;
        table_.delegate = nil;
        panel_ = nil;
        box_ = nil;
        scroll_ = nil;
        table_ = nil;
        field_ = nil;
        field_box_ = nil;
        views_ = nil;
        items_.clear();
        logins_.clear();
        busy_ = showed_logins_ = on_key_ = false;
        focus_ = -1;
        arm_ = PressArm{};
        NSWindow* window = host_.window();
        [window removeChildWindow:panel];
        [panel orderOut:nil];
        // A view of it may be the one whose press closed it: the window lives until the events are done.
        dispatch_async(dispatch_get_main_queue(), ^{ (void)panel; });
        if (had_keyboard || to_page) [window makeKeyWindow];
        if (to_page)
            if (WKWebView* wv = host_.active()) [window makeFirstResponder:wv];
        closing_ = false;
        if (was_on_key && host_.key_changed) host_.key_changed();
    }

    CGFloat radius(int height, int most) const {
        return std::min(corners::native_radius(host_.config->corner_style, height, reskin_control_radius(*host_.config)), most);
    }
    NSTextField* label(NSString* shown, CGFloat size, const std::string& color) {
        NSTextField* l = [NSTextField wrappingLabelWithString:shown];
        l.font = hy_ui_font(size);
        l.textColor = hy_color(color);
        l.selectable = NO;
        return l;
    }
    HoreyeusSignInButton* button(NSString* title, const std::string& color) {
        HoreyeusSignInButton* b = [HoreyeusSignInButton buttonWithTitle:title target:nil action:nil];
        b.target = b;
        b.action = @selector(press:);
        b.bordered = NO;
        [b setButtonType:NSButtonTypeMomentaryChange];
        b.focusRingType = NSFocusRingTypeNone;  // the list draws its own (paint_focus)
        b.attributedTitle = [[NSAttributedString alloc]
            initWithString:title
                attributes:@{NSFontAttributeName: hy_ui_font(13), NSForegroundColorAttributeName: hy_color(color)}];
        b.wantsLayer = YES;
        b.layer.cornerRadius = radius(34, 8);
        return b;
    }
    HoreyeusSignInButton* item_button(NSString* title, const std::string& color, int index) {
        HoreyeusSignInButton* b = button(title, color);
        auto alive = host_.alive;
        Passwords* me = this;
        b.onPress = ^{ if (alive->load()) me->activate(index); };
        return b;
    }

    // Builds the views of the list for the state the browser reports. Used again after unlocking.
    void contents(const sign_in::State& state) {
        const ThemePalette p = host_.config->palette();
        std::vector<sign_in::Row> rows;
        if (state.vault && state.unlocked) rows = sign_in::rows(saved(address(host_.active()), by_hand_));
        items_ = items(state, site_, rows, by_hand_);
        showed_logins_ = state.vault && state.unlocked;
        focus_ = -1;
        arm_ = PressArm{};
        logins_.clear();
        for (NSView* v in [box_.subviews copy]) [v removeFromSuperview];
        scroll_ = nil;
        table_.dataSource = nil;
        table_.delegate = nil;
        table_ = nil;
        field_ = nil;
        field_box_ = nil;
        views_ = [NSMutableArray array];
        for (size_t i = 0; i < items_.size(); ++i) {
            const Item& it = items_[i];
            const int index = static_cast<int>(i);
            NSView* view = box_;  // stands for "drawn by the table"
            switch (it.kind) {
                case Kind::Heading: view = label(said(it.text), 12, p.muted); break;
                case Kind::Note: view = label(said(it.text), 13, it.muted ? p.muted : p.fg); break;
                case Kind::Error: view = label(@"", 12, p.danger); view.hidden = YES; break;
                case Kind::Login:
                    logins_.push_back(index);
                    break;
                case Kind::Separator: {
                    view = [[NSView alloc] initWithFrame:NSZeroRect];
                    view.wantsLayer = YES;
                    view.layer.backgroundColor = hy_color(p.border).CGColor;
                    break;
                }
                case Kind::Entry: {
                    NSView* frame = [[NSView alloc] initWithFrame:NSZeroRect];
                    frame.wantsLayer = YES;
                    frame.layer.backgroundColor = hy_color(p.bg).CGColor;
                    frame.layer.cornerRadius = radius(34, 8);
                    NSSecureTextField* field = [[NSSecureTextField alloc] initWithFrame:NSZeroRect];
                    field.bezeled = NO;
                    field.drawsBackground = NO;
                    field.focusRingType = NSFocusRingTypeNone;
                    field.font = hy_ui_font(13);
                    field.textColor = hy_color(p.fg);
                    field.placeholderString = said(it.text);
                    field.accessibilityLabel = said(it.text);
                    field.delegate = target_;
                    [frame addSubview:field];
                    field_ = field;
                    field_box_ = frame;
                    view = frame;
                    break;
                }
                case Kind::Button: {
                    HoreyeusSignInButton* b = item_button(said(it.text), it.enabled ? p.fg : p.muted, index);
                    b.enabled = it.enabled ? YES : NO;
                    view = b;
                    break;
                }
                case Kind::Foot: {
                    HoreyeusSignInButton* b = item_button(said(it.text), it.enabled ? p.fg : p.muted, index);
                    NSImage* icon = hy_symbol(it.act == Act::Lock ? @"lock" : @"key", said(it.text), 14);
                    if (icon) {
                        b.image = icon;
                        b.imagePosition = NSImageLeft;
                        b.contentTintColor = hy_color(p.muted);
                    }
                    b.alignment = NSTextAlignmentLeft;
                    b.enabled = it.enabled ? YES : NO;
                    view = b;
                    break;
                }
            }
            [views_ addObject:view];
            if (view != box_) [box_ addSubview:view];
        }
        if (!logins_.empty()) make_table();
        panel_.accessibilityLabel = said(heading_for(state, site_));
        paint_focus();
    }
    void make_table() {
        HoreyeusSignInTable* table = [[HoreyeusSignInTable alloc] initWithFrame:NSMakeRect(0, 0, kInner, kRow)];
        NSTableColumn* column = [[NSTableColumn alloc] initWithIdentifier:@"login"];
        column.width = kInner;
        [table addTableColumn:column];
        table.headerView = nil;
        table.rowHeight = kRow;
        table.intercellSpacing = NSMakeSize(0, 0);
        table.backgroundColor = NSColor.clearColor;
        if (@available(macOS 11.0, *)) table.style = NSTableViewStylePlain;
        table.dataSource = target_;
        table.delegate = target_;
        table.target = target_;
        table.action = @selector(rowClicked:);
        NSScrollView* scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
        scroll.documentView = table;
        scroll.drawsBackground = NO;
        scroll.hasVerticalScroller = logins_.size() > sign_in::kRowsShown;
        scroll.autohidesScrollers = YES;
        [box_ addSubview:scroll];
        table_ = table;
        scroll_ = scroll;
        [table reloadData];
    }
    NSView* row_view(NSInteger row) {
        if (row < 0 || static_cast<size_t>(row) >= logins_.size()) return nil;
        const Item& it = items_[static_cast<size_t>(logins_[static_cast<size_t>(row)])];
        const ThemePalette p = host_.config->palette();
        const std::string shown = it.name ? it.text : ui_i18n::say(it.text);
        HoreyeusSignInBox* view = [[HoreyeusSignInBox alloc] initWithFrame:NSMakeRect(0, 0, kInner, kRow)];
        NSImage* icon = hy_symbol(@"person", @"", 14);
        if (icon) {
            NSImageView* image = [[NSImageView alloc] initWithFrame:NSMakeRect(10, 9, 18, 18)];
            image.image = icon;
            image.contentTintColor = hy_color(p.muted);
            [view addSubview:image];
        }
        NSTextField* name = [NSTextField labelWithString:text(shown)];  // plain text, never markup
        name.font = hy_ui_font(13);
        name.textColor = hy_color(it.muted ? p.muted : p.fg);
        name.lineBreakMode = NSLineBreakByTruncatingMiddle;
        name.frame = NSMakeRect(38, 9, kInner - 48, 18);
        [view addSubview:name];
        if (it.name) view.toolTip = text(shown);  // the whole name of a cut one
        view.accessibilityElement = YES;
        view.accessibilityLabel = said("Sign in as " + shown);
        return view;
    }

    // Places the views from the top and sizes the panel to them; its upper left corner stays.
    void arrange() {
        if (!panel_) return;
        const auto wrapped = [](NSView* v, CGFloat width) {
            NSTextField* l = (NSTextField*)v;
            l.preferredMaxLayoutWidth = width;
            return std::ceil(l.intrinsicContentSize.height);
        };
        const auto width_of = [](NSView* v) {
            return std::max<CGFloat>(72, std::ceil(((NSButton*)v).intrinsicContentSize.width) + 26);
        };
        CGFloat y = kPad;
        bool table_placed = false;
        for (size_t i = 0; i < items_.size() && i < views_.count; ++i) {
            const Item& it = items_[i];
            NSView* v = views_[i];
            switch (it.kind) {
                case Kind::Heading:
                case Kind::Note: {
                    const CGFloat h = wrapped(v, kInner - 20);
                    v.frame = NSMakeRect(kPad + 10, y + 8, kInner - 20, h);
                    y += h + 14;
                    break;
                }
                case Kind::Error:
                    if (!v.hidden) {
                        const CGFloat h = wrapped(v, kInner);
                        v.frame = NSMakeRect(kPad, y + 4, kInner, h);
                        y += h + 4;
                    }
                    break;
                case Kind::Login:
                    if (!table_placed) {
                        table_placed = true;
                        const CGFloat h = kRow * static_cast<CGFloat>(std::min(logins_.size(), sign_in::kRowsShown));
                        scroll_.frame = NSMakeRect(kPad, y, kInner, h);
                        y += h;
                    }
                    break;
                case Kind::Entry: {  // the field and "Unlock" share a line
                    const CGFloat bw = i + 1 < views_.count ? width_of(views_[i + 1]) : 72;
                    v.frame = NSMakeRect(kPad, y, kInner - bw - 8, kLine);
                    field_.frame = NSMakeRect(10, 8, kInner - bw - 28, 18);
                    if (i + 1 < views_.count) views_[i + 1].frame = NSMakeRect(kPad + kInner - bw, y, bw, kLine);
                    y += kLine;
                    ++i;  // "Unlock" is placed
                    break;
                }
                case Kind::Button:
                    v.frame = NSMakeRect(kPad + 10, y, width_of(v), kLine);
                    y += kLine + 4;
                    break;
                case Kind::Separator:
                    v.frame = NSMakeRect(kPad, y + 4, kInner, 1);
                    y += 9;
                    break;
                case Kind::Foot:
                    v.frame = NSMakeRect(kPad, y, kInner, kRow);
                    y += kRow;
                    break;
            }
        }
        const CGFloat height = y + kPad;
        box_.frame = NSMakeRect(0, 0, kInner + 2 * kPad, height);
        [panel_ setFrame:NSMakeRect(top_left_.x, top_left_.y - height, kInner + 2 * kPad, height) display:YES];
    }

    // ----- keyboard -----
    // The border of what has the keyboard, and the outline of the buttons.
    void paint_focus() {
        const ThemePalette p = host_.config->palette();
        for (size_t i = 0; i < items_.size() && i < views_.count; ++i) {
            const Item& it = items_[i];
            const bool focus = static_cast<int>(i) == focus_;
            NSView* v = views_[i];
            if (it.kind == Kind::Button) {
                const bool main = it.enabled && (it.act == Act::Unlock || it.act == Act::SetUp);
                v.layer.borderColor = hy_color(focus || main ? p.accent : p.border).CGColor;
                v.layer.borderWidth = focus ? 2 : 1;
            } else if (it.kind == Kind::Foot) {
                v.layer.borderColor = hy_color(p.accent).CGColor;
                v.layer.borderWidth = focus ? 2 : 0;
            } else if (it.kind == Kind::Entry) {
                v.layer.borderColor = hy_color(focus ? p.accent : p.border).CGColor;
                v.layer.borderWidth = focus ? 2 : 1;
            }
        }
        if (!table_) return;
        const auto it = std::find(logins_.begin(), logins_.end(), focus_);
        if (it == logins_.end()) {
            [table_ deselectAll:nil];
            return;
        }
        const NSInteger row = static_cast<NSInteger>(it - logins_.begin());
        [table_ selectRowIndexes:[NSIndexSet indexSetWithIndex:static_cast<NSUInteger>(row)] byExtendingSelection:NO];
        [table_ scrollRowToVisible:row];
    }
    void set_focus(int item) {
        focus_ = item;
        const bool entry = item >= 0 && static_cast<size_t>(item) < items_.size() && items_[static_cast<size_t>(item)].kind == Kind::Entry;
        [panel_ makeFirstResponder:entry ? (NSResponder*)field_ : (NSResponder*)box_];
        paint_focus();
        // A screen reader says the name of what has the keyboard.
        if (item >= 0 && static_cast<size_t>(item) < views_.count && views_[static_cast<size_t>(item)] != box_ && !entry)
            [panel_ makeFirstResponder:views_[static_cast<size_t>(item)]];
    }
    void focus_first() {
        const auto s = stops(items_, busy_);
        if (!s.empty()) set_focus(s.front());
    }
    void move_focus(bool back) {
        const auto s = stops(items_, busy_);
        if (s.empty()) return;
        const size_t at = static_cast<size_t>(std::find(s.begin(), s.end(), focus_) - s.begin());
        set_focus(s[sign_in_port::next_stop(at, s.size(), back)]);
    }
    bool action_at(int item) const {
        return item >= 0 && static_cast<size_t>(item) < items_.size() && items_[static_cast<size_t>(item)].action();
    }
    // Every key that reaches the list. True: used up here; the rest types into the master password field.
    bool key(NSEvent* e) {
        if (!panel_) return false;
        const NSEventModifierFlags f = e.modifierFlags;
        const bool chord = (f & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption)) != 0;
        const Key k = key_of(e.keyCode);
        if (e.type == NSEventTypeKeyUp) {
            const int item = arm_.up(k, focus_);
            if (item < 0) return false;
            activate(item);
            return true;
        }
        if (chord) return false;
        // The field took the keyboard by a click.
        if (field_ && field_.currentEditor) {
            const int at = entry_index();
            if (at >= 0 && focus_ != at) {
                focus_ = at;
                paint_focus();
            }
        }
        if (k == Key::Escape) {
            close(true);
            return true;
        }
        if (k == Key::Up || k == Key::Down || k == Key::Tab) {
            move_focus(k == Key::Up || (k == Key::Tab && (f & NSEventModifierFlagShift)));
            return true;
        }
        if (k == Key::Enter || k == Key::Space) {
            if (action_at(focus_)) {
                arm_.down(k, focus_, true, e.isARepeat);
                return true;
            }
            if (k == Key::Enter) {
                if (!e.isARepeat) submit_unlock();
                return true;
            }
        }
        return false;
    }
    int entry_index() const {
        for (size_t i = 0; i < items_.size(); ++i)
            if (items_[i].kind == Kind::Entry) return static_cast<int>(i);
        return -1;
    }

    // A key or a click beside the list: it goes, as a popover does.
    void start_monitor() {
        stop_monitor();
        auto alive = host_.alive;
        Passwords* me = this;
        monitor_ = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown | NSEventMaskLeftMouseDown |
                                                                 NSEventMaskRightMouseDown | NSEventMaskOtherMouseDown
                                                         handler:^NSEvent*(NSEvent* e) {
                                                             if (alive->load()) me->outside(e);
                                                             return e;  // it still goes where it was going
                                                         }];
    }
    void stop_monitor() {
        if (monitor_) [NSEvent removeMonitor:monitor_];
        monitor_ = nil;
    }
    void outside(NSEvent* e) {
        if (!panel_ || e.window == panel_) return;
        const bool key_press = e.type == NSEventTypeKeyDown;
        const bool by_tab = key_press && key_of(e.keyCode) == Key::Tab &&
                            !(e.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption));
        const bool by_itself = !by_hand_;
        const uint64_t tab = tab_;
        if (!key_press && by_hand_) closed_by_click_ms_ = now_ms();
        close(false);
        if (by_tab && by_itself) tabs_[tab].tabbed_until = now_ms() + 2000;
    }

    // ----- what is done -----
    void activate(int item) {
        if (!action_at(item) || !panel_) return;
        const Act act = items_[static_cast<size_t>(item)].act;
        const std::string id = items_[static_cast<size_t>(item)].id;
        if (act == Act::Unlock) {
            submit_unlock();
            return;
        }
        if (act == Act::Fill) {
            WKWebView* wv = host_.active();
            const bool front = wv && id_of(wv) == tab_;  // a list of another tab does nothing
            close(true);
            if (front) host_.fill(id);
        } else if (act == Act::Lock) {
            close(true);
            host_.lock();
        } else {
            close(false);
            host_.open_passwords();
        }
    }
    void enable_unlock(bool on) {
        const int at = entry_index();
        if (at < 0 || static_cast<size_t>(at) + 1 >= items_.size()) return;
        items_[static_cast<size_t>(at) + 1].enabled = on;
        NSButton* b = (NSButton*)views_[static_cast<size_t>(at) + 1];
        b.enabled = on ? YES : NO;
        const ThemePalette p = host_.config->palette();
        b.attributedTitle = [[NSAttributedString alloc]
            initWithString:said("Unlock")
                attributes:@{NSFontAttributeName: hy_ui_font(13), NSForegroundColorAttributeName: hy_color(on ? p.fg : p.muted)}];
        paint_focus();
    }
    void say_error(const std::string& message) {
        for (size_t i = 0; i < items_.size() && i < views_.count; ++i) {
            if (items_[i].kind != Kind::Error) continue;
            NSTextField* l = (NSTextField*)views_[i];
            l.stringValue = message.empty() ? @"" : said(message);
            l.hidden = message.empty() ? YES : NO;
            arrange();
            return;
        }
    }
    void typed() {
        if (busy_ || !field_) return;
        const bool some = field_.stringValue.length > 0;
        enable_unlock(some);
        if (some) say_error("");
    }
    // Enter or "Unlock": field and button are disabled while the key is derived.
    void submit_unlock() {
        if (busy_ || !field_ || field_.stringValue.length == 0) return;
        busy_ = true;
        field_.enabled = NO;
        enable_unlock(false);
        [panel_ makeFirstResponder:box_];
        auto alive = host_.alive;
        Passwords* me = this;
        // The disabled field is drawn before the key is derived. close() ends the timer.
        unlock_timer_ = [NSTimer scheduledTimerWithTimeInterval:0.04
                                                        repeats:NO
                                                          block:^(NSTimer* t) { if (alive->load()) me->unlock_now(); }];
    }
    void unlock_now() {
        unlock_timer_ = nil;
        Vault* vault = host_.vault();
        if (!panel_ || !field_) return;
        std::string master = field_.stringValue.UTF8String ?: "";
        field_.stringValue = @"";
        std::string error = "Password Manager is turned off.";
        if (host_.config->password_manager_enabled && vault) error = vault->unlock(master);
        Vault::wipe(master);
        if (error.empty()) {
            vault_opened();  // a login that waits for the unlock
            host_.reload_password_pages();
        }
        WKWebView* wv = host_.active();
        sign_in::State state;
        std::string site;
        busy_ = false;
        if (!wv || id_of(wv) != tab_ || !ask_state(wv, state, site, "")) {
            close(false);
            return;
        }
        if (!error.empty() || !state.unlocked) {
            field_.enabled = YES;
            if (!error.empty()) say_error(error);
            set_focus(entry_index());
            return;
        }
        site_ = site;
        const bool had_keyboard = panel_.keyWindow;
        contents(state);
        arrange();
        if (had_keyboard) focus_first();
        refresh(wv);
    }

    // ==================== THE QUESTION ====================
    // Ask, unless the vault already holds it. A new question replaces the old one; that of a tab behind waits.
    void ask_to_save(WKWebView* wv, const save_login::Login& login) {
        const save_login::Offer offer = save_login_ui::offer_now(*host_.config, host_.vault(), login);
        if (offer.kind == save_login::Offer::None) return;
        bool in_front = false;
        for (WKWebView* shown : host_.in_front()) in_front = in_front || shown == wv;
        if (questions_.sign_in(id_of(wv), login, offer, in_front, now_ms())) show_bar();
        start_save_timer();
    }
    // For the next login whose five minutes are over.
    void start_save_timer() {
        [save_timer_ invalidate];
        save_timer_ = nil;
        const int64_t due = questions_.due_in(now_ms());
        if (due < 0) return;
        auto alive = host_.alive;
        Passwords* me = this;
        save_timer_ = [NSTimer scheduledTimerWithTimeInterval:static_cast<double>(std::max<int64_t>(due, 200)) / 1000.0
                                                      repeats:NO
                                                        block:^(NSTimer* t) { if (alive->load()) me->expire(); }];
    }
    void expire() {
        save_timer_ = nil;
        questions_.expire(now_ms());
        if (questions_.asked.empty()) hide_bar();
        promote();
        start_save_timer();
    }
    // The login that waited for a tab on the screen becomes the question, when there is one.
    void promote() {
        if (questions_.aside.empty()) return;
        const auto offer = [this](const save_login::Login& login) {
            return save_login_ui::offer_now(*host_.config, host_.vault(), login);
        };
        for (WKWebView* wv : host_.in_front()) {
            if (!wv) continue;
            if (questions_.next(id_of(wv), now_ms(), offer)) {
                show_bar();
                return;
            }
        }
    }
    void end() {
        questions_.end();
        hide_bar();
        promote();
        start_save_timer();
    }
    // Save or Update, from the bar or the shortcut. false = there is nothing to save.
    bool answer() {
        if (!questions_.asked.live(now_ms())) {
            hide_bar();
            return false;
        }
        if (!host_.config->password_manager_enabled) {
            end();
            host_.toast(ui_i18n::say("Password Manager is turned off."));
            return true;
        }
        Vault* vault = host_.vault();
        if (vault && vault->unlocked()) {
            const std::string words = save_login_ui::store(*vault, questions_.asked.login);
            end();
            host_.toast(ui_i18n::say(words));
            host_.reload_password_pages();
            return true;
        }
        questions_.wait_for_unlock(now_ms());  // the login no longer belongs to its tab
        start_save_timer();
        hide_bar();
        host_.open_passwords();
        host_.toast(ui_i18n::say("Unlock your passwords to finish saving."));
        return true;
    }
    // After the vault was unlocked or created: the login chosen for saving goes in.
    void vault_opened() {
        if (!questions_.asked.live(now_ms()) || !questions_.asked.for_unlock) return;
        Vault* vault = host_.vault();
        if (!vault || !vault->unlocked()) return;
        const std::string words = save_login_ui::store(*vault, questions_.asked.login);
        end();
        host_.toast(ui_i18n::say(words));
    }
    void never_for_site() {
        if (questions_.asked.live(now_ms())) {
            if (save_login::never_ask(*host_.config, questions_.asked.login.host)) host_.config->save();
            else host_.toast(ui_i18n::say("This site could not be added to the list."));
        }
        end();
    }

    void make_bar() {
        NSView* bar = [[NSView alloc] initWithFrame:NSZeroRect];
        bar.translatesAutoresizingMaskIntoConstraints = NO;
        bar.wantsLayer = YES;
        bar.layer.masksToBounds = YES;
        NSTextField* words = [NSTextField labelWithString:@""];
        words.translatesAutoresizingMaskIntoConstraints = NO;
        words.lineBreakMode = NSLineBreakByTruncatingMiddle;  // a long user name never hides the site
        [words setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                        forOrientation:NSLayoutConstraintOrientationHorizontal];
        auto alive = host_.alive;
        Passwords* me = this;
        bar_yes_ = button(said("Save"), "#000000");
        bar_yes_.onPress = ^{ if (alive->load()) me->answer(); };
        bar_never_ = button(said("Never for this site"), "#000000");
        bar_never_.onPress = ^{ if (alive->load()) me->never_for_site(); };
        bar_close_ = button(@"x", "#000000");
        bar_close_.toolTip = said("Close");
        bar_close_.accessibilityLabel = said("Close");
        bar_close_.onPress = ^{ if (alive->load()) me->end(); };
        [bar addSubview:words];
        NSMutableArray<NSLayoutConstraint*>* c = [NSMutableArray array];
        NSLayoutXAxisAnchor* right = bar.trailingAnchor;
        CGFloat gap = -8;
        bar_widths_ = [NSMutableArray array];  // "x", "Never for this site", "Save": set to the words when shown
        for (HoreyeusSignInButton* b : {bar_close_, bar_never_, bar_yes_}) {
            b.translatesAutoresizingMaskIntoConstraints = NO;
            [bar addSubview:b];
            NSLayoutConstraint* width = [b.widthAnchor constraintGreaterThanOrEqualToConstant:30];
            [bar_widths_ addObject:width];
            [c addObjectsFromArray:@[[b.trailingAnchor constraintEqualToAnchor:right constant:gap],
                                     [b.centerYAnchor constraintEqualToAnchor:bar.centerYAnchor],
                                     [b.heightAnchor constraintEqualToConstant:28], width]];
            right = b.leadingAnchor;
            gap = -6;
        }
        bar_height_ = [bar.heightAnchor constraintEqualToConstant:0];
        [c addObjectsFromArray:@[[words.leadingAnchor constraintEqualToAnchor:bar.leadingAnchor constant:10],
                                 [words.trailingAnchor constraintLessThanOrEqualToAnchor:right constant:-8],
                                 [words.centerYAnchor constraintEqualToAnchor:bar.centerYAnchor],
                                 bar_height_]];
        [NSLayoutConstraint activateConstraints:c];
        bar.hidden = YES;
        bar_ = bar;
        bar_label_ = words;
    }
    // The bar as it should be now: in the theme's colours, with the question's words, or not there.
    void show_bar_state() {
        if (!bar_) return;
        const bool show = bar_shown_ && !bar_hidden_by_video_;
        bar_height_.constant = show ? 38 : 0;
        bar_.hidden = !show;
        if (!show) {
            bar_label_.stringValue = @"";  // it names the user
            return;
        }
        const ThemePalette p = host_.config->palette();
        bar_.layer.backgroundColor = hy_color(p.card).CGColor;
        bar_label_.font = hy_ui_font(13);
        bar_label_.textColor = hy_color(p.fg);
        bar_label_.stringValue = said(questions_.asked.offer.text);
        bar_label_.toolTip = bar_label_.stringValue;
        const auto dress = [this, &p](HoreyeusSignInButton* b, NSString* title) {
            b.attributedTitle = [[NSAttributedString alloc]
                initWithString:title
                    attributes:@{NSFontAttributeName: hy_ui_font(13), NSForegroundColorAttributeName: hy_color(p.fg)}];
            b.layer.borderColor = hy_color(p.border).CGColor;
            b.layer.borderWidth = 1;
        };
        dress(bar_yes_, said(questions_.asked.offer.kind == save_login::Offer::Update ? "Update" : "Save"));
        dress(bar_never_, said("Never for this site"));
        dress(bar_close_, @"x");
        HoreyeusSignInButton* const buttons[] = {bar_close_, bar_never_, bar_yes_};
        for (NSUInteger i = 0; i < 3 && i < bar_widths_.count; ++i)
            bar_widths_[i].constant = std::max<CGFloat>(30, std::ceil(buttons[i].intrinsicContentSize.width) + 22);
    }
    void show_bar() {
        bar_shown_ = true;
        show_bar_state();
    }
    void hide_bar() {
        bar_shown_ = false;
        show_bar_state();
        if (bar_label_) bar_label_.toolTip = nil;
    }
};

}  // namespace mac_sign_in
