#pragma once
// The Objective-C classes of mac_media.hpp (by roman a. s. arco). At global scope; included by browser_ui_macos.mm only.

// Receives what the sound watcher (playing_state.hpp) posts from its own script world. The web view's controller keeps
// it alive, and it holds nothing but the block.
@interface HoreyeusMediaSound : NSObject <WKScriptMessageHandler>
@property (nonatomic, copy) void (^heard)(WKScriptMessage* message);
@end

@implementation HoreyeusMediaSound
- (void)userContentController:(WKUserContentController*)userContentController didReceiveScriptMessage:(WKScriptMessage*)message {
    void (^block)(WKScriptMessage*) = self.heard;
    if (block) block(message);
}
@end

// A view whose rows are counted from the top.
@interface HoreyeusMediaRows : NSView
@end

@implementation HoreyeusMediaRows
- (BOOL)isFlipped { return YES; }
@end

// Says when the list closed, so that the click on its own button does not open it again.
@interface HoreyeusMediaPopDelegate : NSObject <NSPopoverDelegate>
@property (nonatomic, copy) void (^closed)(void);
@end

@implementation HoreyeusMediaPopDelegate
- (void)popoverDidClose:(NSNotification*)notification {
    void (^block)(void) = self.closed;
    if (block) block();
}
@end
