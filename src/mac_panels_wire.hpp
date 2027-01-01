#pragma once
// What the toolbar and panels need from the window's controller (by roman a. s. arco). Included at global scope of
// browser_ui_macos.mm, after the port parts: the controller, part 3 and HoreyeusUrlCombo are complete here.

@interface HoreyeusBaseMacController (MacPanelsUses)
- (void)saveCurrentToReadingList;
- (void)showSuggestions:(BOOL)show;
@end

// "Paste and go" next to Paste in the address field's menu, and "Share page…" under it, as on Linux. The field's editor
// asks the field for its menu.
@interface HoreyeusUrlCombo (MacPanels)
- (NSMenu*)textView:(NSTextView*)view menu:(NSMenu*)menu forEvent:(NSEvent*)event atIndex:(NSUInteger)index;
- (void)macPasteAndGo:(id)sender;
@end
@implementation HoreyeusUrlCombo (MacPanels)
- (NSMenu*)textView:(NSTextView*)view menu:(NSMenu*)menu forEvent:(NSEvent*)event atIndex:(NSUInteger)index {
    NSInteger at = [menu indexOfItemWithTarget:nil andAction:@selector(paste:)];
    at = at < 0 ? menu.numberOfItems : at + 1;
    NSMenuItem* go = [[NSMenuItem alloc] initWithTitle:hy_mac_say("Paste and go") action:@selector(macPasteAndGo:) keyEquivalent:@""];
    go.target = self;
    [menu insertItem:go atIndex:at];
    [menu addItem:[NSMenuItem separatorItem]];
    NSMenuItem* share = [[NSMenuItem alloc] initWithTitle:hy_mac_say("Share page\xE2\x80\xA6") action:@selector(onShare:) keyEquivalent:@""];
    share.target = self.delegate;
    [menu addItem:share];
    return menu;
}
- (void)macPasteAndGo:(id)sender {
    id controller = self.delegate;
    if (![controller isKindOfClass:[HoreyeusBaseMacController class]]) return;
    if (auto* impl = ((HoreyeusBaseMacController*)controller).impl) impl->mac_paste_and_go();
}
@end

// The language changed: what was built once is built again. The rest is worded when it is shown.
static void mac_panels_relabel(horeyeus::BrowserApp::Impl* impl, HoreyeusBaseMacController* ctrl) {
    [ctrl buildMainMenu];
    [ctrl rebuildTabStrip];
    [ctrl rebuildBookmarksBar];
    impl->update_toolbar_state();  // the pill, the star and the words on the pointer
    if (impl->window) {
        if (!horeyeus::mp::app()) impl->window.title = hy_mac_say("PEROW // by roman a. s. arco");
        horeyeus::mp::retitle(impl->window);
    }
    if (ctrl.palettePanel) [ctrl closePalette];
    horeyeus::pt::fl_close(ctrl, false);  // the list of finds
    impl->mac_dl_close();
    impl->mm_list_close();
    impl->mm_corner_words();
    if (impl->pw_ui) impl->pw_ui->language_changed();
    for (NSView* v in impl->p0_zoom_chip.subviews) v.toolTip = hy_mac_say("Zoom level: click to reset");
    if (impl->find_field) impl->find_field.placeholderString = hy_mac_say("Search text on page (Enter=next, Shift+Enter=previous, Esc=close)...");
    if (impl->p0_find_case) impl->p0_find_case.toolTip = hy_mac_say("Match case");
    impl->p0_find_refresh();
}

// Once, before the first apply_layout(). The controller lives as long as the app.
static void mac_panels_wire(horeyeus::BrowserApp::Impl* impl, HoreyeusBaseMacController* ctrl) {
    impl->mac_run_action = [ctrl](const std::string& action) { [ctrl runAction:action]; };
    impl->mac_relabel = [impl, ctrl]() { mac_panels_relabel(impl, ctrl); };
    impl->mac_history_title = [](const std::string& url) { return horeyeus::p3::history_titles().get(url); };
    impl->mac_open_background = [ctrl](const std::string& url) { horeyeus::p3::open_tab(ctrl, url, false, false, false); };
    impl->mac_save_reading = [ctrl]() { [ctrl saveCurrentToReadingList]; };
    impl->mac_close_suggestions = [ctrl]() { [ctrl showSuggestions:NO]; };
    impl->mac_other_popover = [ctrl]() -> bool { return ctrl.aiPopover.shown || ctrl.palettePanel.isVisible; };
    // Open, show in folder and "Try again" are what the downloads page does (port_mac_part3.inc).
    impl->mac_dl_page_action = [ctrl](const std::string& message) {
        horeyeus::p3::handle_page_message(ctrl, nil, message, true, "perow://downloads/");
    };
    impl->mac_shared_view = [ctrl]() -> WKWebView* {
        static WKWebView* view = nil;  // a view of the shared profile that only continues downloads
        if (!view) view = [ctrl makeWebViewIsolated:NO tor:NO];
        return view;
    };
    impl->mac_sp_install();
    if (NSTextField* chip = impl->p0_zoom_chip) {  // a click on the zoom percent resets it, as on Linux
        HyMacButton* reset = [[HyMacButton alloc] initWithFrame:NSZeroRect];
        reset.bordered = NO;
        reset.transparent = YES;
        reset.translatesAutoresizingMaskIntoConstraints = NO;
        reset.toolTip = hy_mac_say("Zoom level: click to reset");
        reset.press = ^{ [ctrl runAction:"zoom_reset"]; };
        reset.target = reset;
        reset.action = @selector(fire:);
        [chip addSubview:reset];
        [NSLayoutConstraint activateConstraints:@[
            [reset.leadingAnchor constraintEqualToAnchor:chip.leadingAnchor], [reset.trailingAnchor constraintEqualToAnchor:chip.trailingAnchor],
            [reset.topAnchor constraintEqualToAnchor:chip.topAnchor], [reset.bottomAnchor constraintEqualToAnchor:chip.bottomAnchor],
        ]];
    }
}
