#pragma once
// The Objective-C classes of the macOS toolbar, side panel and downloads list (by roman a. s. arco). Global scope,
// ARC. They hold no browser state: what happens is given to them as blocks (mac_toolbar.hpp, mac_panels.hpp).

#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

#include "ui_i18n.hpp"

#include <string>

static NSString* hy_mac_ns(const std::string& s) {
    NSString* r = [NSString stringWithUTF8String:s.c_str()];
    return r ? r : @"";
}
// A text of the translated list (ui_i18n.hpp) in the window's language.
static NSString* hy_mac_say(const std::string& text) { return hy_mac_ns(horeyeus::ui_i18n::say(text)); }

// A button that runs a block.
@interface HyMacButton : NSButton
@property (nonatomic, copy) void (^press)(void);
- (void)fire:(id)sender;
@end
@implementation HyMacButton
- (void)fire:(id)sender {
    if (self.press) self.press();
}
@end

// The security pill: its word with room at both sides.
@interface HyMacPill : HyMacButton
@end
@implementation HyMacPill
- (NSSize)intrinsicContentSize {
    const NSSize s = [super intrinsicContentSize];
    return NSMakeSize(s.width + 18, 22);
}
@end

// The edge of the side panel: dragged to set its width. The block gets the pointer's x in window coordinates.
@interface HyMacHandle : NSView
@property (nonatomic, copy) void (^dragged)(CGFloat x);
@property (nonatomic, copy) void (^released)(void);
@end
@implementation HyMacHandle
- (void)resetCursorRects { [self addCursorRect:self.bounds cursor:[NSCursor resizeLeftRightCursor]]; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (void)mouseDown:(NSEvent*)event {}
- (void)mouseDragged:(NSEvent*)event {
    if (self.dragged) self.dragged(event.locationInWindow.x);
}
- (void)mouseUp:(NSEvent*)event {
    if (self.released) self.released();
}
@end

// The side panel's web view talks to these blocks only: its messages, its one allowed load, and its end.
@interface HyMacPanelWeb : NSObject <WKScriptMessageHandler, WKNavigationDelegate>
@property (nonatomic, assign) BOOL loadPending;  // the browser itself is loading the page
@property (nonatomic, copy) void (^message)(WKScriptMessage* message);
@property (nonatomic, copy) void (^loaded)(void);
@property (nonatomic, copy) void (^gone)(void);
@end
@implementation HyMacPanelWeb
- (void)userContentController:(WKUserContentController*)ucc didReceiveScriptMessage:(WKScriptMessage*)message {
    if (self.message) self.message(message);
}
// The panel shows its own page and nothing else: rows are opened by a message, never by a navigation.
- (void)webView:(WKWebView*)webView decidePolicyForNavigationAction:(WKNavigationAction*)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))decisionHandler {
    if (self.loadPending && [action.request.URL.absoluteString isEqualToString:@"about:blank"]) {
        self.loadPending = NO;
        decisionHandler(WKNavigationActionPolicyAllow);
        return;
    }
    decisionHandler(WKNavigationActionPolicyCancel);
}
- (void)webView:(WKWebView*)webView didFinishNavigation:(WKNavigation*)navigation {
    if (self.loaded) self.loaded();
}
- (void)webViewWebContentProcessDidTerminate:(WKWebView*)webView {
    if (self.gone) self.gone();
}
@end

// Tells when a popover has closed.
@interface HyMacPopoverClose : NSObject <NSPopoverDelegate>
@property (nonatomic, copy) void (^closed)(void);
@end
@implementation HyMacPopoverClose
- (void)popoverDidClose:(NSNotification*)notification {
    if (self.closed) self.closed();
}
@end
