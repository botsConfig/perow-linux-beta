#pragma once
// The few AppKit classes of the macOS page tools (by roman a. s. arco). All behaviour is given as blocks by
// mac_page_tools.hpp; nothing here knows a tab or a setting. Included once, at global scope, from browser_ui_macos.mm.

#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

// A box of a tool: measured from the top, swallows the clicks that are beside its controls.
@interface HoreyeusPtView : NSView
@property (nonatomic, copy) void (^onClick)(void);
@property (nonatomic, copy) void (^onHover)(BOOL inside);
- (void)watchHover;
@end

@implementation HoreyeusPtView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (void)mouseDown:(NSEvent*)event { if (self.onClick) self.onClick(); }
- (void)watchHover {
    NSTrackingArea* area = [[NSTrackingArea alloc]
        initWithRect:NSZeroRect
             options:NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect
               owner:self
            userInfo:nil];
    [self addTrackingArea:area];
}
- (void)mouseEntered:(NSEvent*)event { if (self.onHover) self.onHover(YES); }
- (void)mouseExited:(NSEvent*)event { if (self.onHover) self.onHover(NO); }
@end

// A button that runs a block; works at the first click, also in a window that is not the key window.
@interface HoreyeusPtButton : NSButton
@property (nonatomic, copy) void (^onPress)(void);
- (void)ptFire:(id)sender;
@end

@implementation HoreyeusPtButton
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (void)ptFire:(id)sender { if (self.onPress) self.onPress(); }
@end

// The window of the bar at the selected text: the keyboard stays in the browser window.
@interface HoreyeusPtPanel : NSPanel
@end

@implementation HoreyeusPtPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

@interface HoreyeusPtScriptHandler : NSObject <WKScriptMessageHandler>
@property (nonatomic, copy) void (^onMessage)(WKScriptMessage* message);
@end

@implementation HoreyeusPtScriptHandler
- (void)userContentController:(WKUserContentController*)ucc didReceiveScriptMessage:(WKScriptMessage*)message {
    if (self.onMessage) self.onMessage(message);
}
@end

// The table and the search field of the list of all matches.
@interface HoreyeusPtListSource : NSObject <NSTableViewDataSource, NSTableViewDelegate, NSTextFieldDelegate>
@property (nonatomic, copy) NSInteger (^count)(void);
@property (nonatomic, copy) NSView* (^cell)(NSInteger row);
@property (nonatomic, copy) CGFloat (^height)(NSInteger row);
@property (nonatomic, copy) BOOL (^selectable)(NSInteger row);
@property (nonatomic, copy) void (^clicked)(void);
@property (nonatomic, copy) void (^changed)(void);
@property (nonatomic, copy) BOOL (^command)(SEL selector);
- (void)ptClick:(id)sender;
@end

@implementation HoreyeusPtListSource
- (NSInteger)numberOfRowsInTableView:(NSTableView*)table { return self.count ? self.count() : 0; }
- (NSView*)tableView:(NSTableView*)table viewForTableColumn:(NSTableColumn*)column row:(NSInteger)row {
    return self.cell ? self.cell(row) : nil;
}
- (CGFloat)tableView:(NSTableView*)table heightOfRow:(NSInteger)row { return self.height ? self.height(row) : 26; }
- (BOOL)tableView:(NSTableView*)table shouldSelectRow:(NSInteger)row { return self.selectable ? self.selectable(row) : NO; }
- (void)ptClick:(id)sender { if (self.clicked) self.clicked(); }
- (void)controlTextDidChange:(NSNotification*)note { if (self.changed) self.changed(); }
- (BOOL)control:(NSControl*)control textView:(NSTextView*)textView doCommandBySelector:(SEL)selector {
    return self.command ? self.command(selector) : NO;
}
@end

// One picture of "Pictures on this page" on its way.
@interface HoreyeusPtDownload : NSObject <WKDownloadDelegate>
@property (nonatomic, copy) void (^decide)(NSURLResponse* response, void (^answer)(NSURL*));
@property (nonatomic, copy) void (^done)(BOOL ok);
@property (nonatomic, weak) WKDownload* transfer;  // set where a cancel from the downloads list must reach `done`
@end

@implementation HoreyeusPtDownload
- (void)download:(WKDownload*)download decideDestinationUsingResponse:(NSURLResponse*)response suggestedFilename:(NSString*)name
    completionHandler:(void (^)(NSURL*))completionHandler {
    if (self.decide) self.decide(response, completionHandler);
    else completionHandler(nil);
}
- (void)downloadDidFinish:(WKDownload*)download { if (self.done) self.done(YES); }
- (void)download:(WKDownload*)download didFailWithError:(NSError*)error resumeData:(NSData*)resumeData {
    if (self.done) self.done(NO);
}
@end
