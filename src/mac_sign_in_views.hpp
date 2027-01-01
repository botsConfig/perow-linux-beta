#pragma once
// The AppKit classes of saved passwords in web pages on macOS (by roman a. s. arco). They know nothing of the browser:
// every event goes to a block. Include at global scope, outside namespace horeyeus (mac_sign_in.hpp uses them).

#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

// The list's window: borderless, yet able to take the keyboard. `onKey` sees every key before the views do and says
// whether it used it up.
@interface HoreyeusSignInPanel : NSPanel
@property (nonatomic, copy) BOOL (^onKey)(NSEvent* event);
@end
@implementation HoreyeusSignInPanel
- (BOOL)canBecomeKeyWindow { return YES; }
- (void)sendEvent:(NSEvent*)event {
    if ((event.type == NSEventTypeKeyDown || event.type == NSEventTypeKeyUp) && self.onKey && self.onKey(event)) return;
    [super sendEvent:event];
}
@end

// Coordinates from the top, so the list is laid out from its heading down.
@interface HoreyeusSignInBox : NSView
@end
@implementation HoreyeusSignInBox
- (BOOL)isFlipped { return YES; }
@end

// A list that came by itself is not the key window: the first click has to count.
@interface HoreyeusSignInTable : NSTableView
@end
@implementation HoreyeusSignInTable
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
@end

@interface HoreyeusSignInButton : NSButton
@property (nonatomic, copy) void (^onPress)(void);
- (void)press:(id)sender;
@end
@implementation HoreyeusSignInButton
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (void)press:(id)sender {
    void (^run)(void) = self.onPress;  // it may take the button away
    if (run) run();
}
@end

// The rows of the table, the master password field, the panel's focus and the page messages.
@interface HoreyeusSignInTarget : NSObject <NSTableViewDataSource, NSTableViewDelegate, NSTextFieldDelegate,
                                            NSWindowDelegate, WKScriptMessageHandler>
@property (nonatomic, copy) NSInteger (^rowCount)(void);
@property (nonatomic, copy) NSView* (^rowView)(NSInteger row);
@property (nonatomic, copy) void (^onRow)(NSInteger row);
@property (nonatomic, copy) void (^onTyped)(void);
@property (nonatomic, copy) void (^onResign)(NSWindow* window);
@property (nonatomic, copy) void (^onMessage)(WKScriptMessage* message);
- (void)rowClicked:(id)sender;
@end
@implementation HoreyeusSignInTarget
- (NSInteger)numberOfRowsInTableView:(NSTableView*)tableView { return self.rowCount ? self.rowCount() : 0; }
- (NSView*)tableView:(NSTableView*)tableView viewForTableColumn:(NSTableColumn*)tableColumn row:(NSInteger)row {
    return self.rowView ? self.rowView(row) : nil;
}
- (void)rowClicked:(id)sender {
    if (![sender isKindOfClass:[NSTableView class]]) return;
    const NSInteger row = ((NSTableView*)sender).clickedRow;
    void (^run)(NSInteger) = self.onRow;
    if (row >= 0 && run) run(row);
}
- (void)controlTextDidChange:(NSNotification*)notification {
    if (self.onTyped) self.onTyped();
}
- (void)windowDidResignKey:(NSNotification*)notification {
    void (^run)(NSWindow*) = self.onResign;
    if (run && [notification.object isKindOfClass:[NSWindow class]]) run((NSWindow*)notification.object);
}
- (void)userContentController:(WKUserContentController*)userContentController didReceiveScriptMessage:(WKScriptMessage*)message {
    if (self.onMessage) self.onMessage(message);
}
@end
