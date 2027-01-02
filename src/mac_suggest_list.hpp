#pragma once
// The list of suggestions under the address field (by roman a. s. arco). The browser's own views, not the window of a
// combo box: the field keeps the keyboard while the list is open, its keys come through the window's key monitor and a
// click reaches these rows. Global scope, ARC; no browser state: which row is chosen is mac_address::SuggestChoice.

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

static const CGFloat kHySuggestRow = 30, kHySuggestEdge = 4;

// One row: a click chooses it.
@interface HoreyeusSuggestRow : NSView
@property (nonatomic, copy) void (^picked)(void);
@property (nonatomic, strong) NSColor* tint;  // behind the row while it is chosen or under the pointer
@property (nonatomic, assign) BOOL chosen;
@property (nonatomic, assign) BOOL hovered;
- (void)paint;
@end
@implementation HoreyeusSuggestRow
- (void)paint { self.layer.backgroundColor = self.chosen || self.hovered ? self.tint.CGColor : nil; }
- (NSView*)hitTest:(NSPoint)point { return [super hitTest:point] ? self : nil; }  // also on the words
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (void)mouseDown:(NSEvent*)event {}  // the field keeps the keyboard; the row opens on release
- (void)mouseUp:(NSEvent*)event {
    void (^picked)(void) = self.picked;  // opening takes this row off the window: nothing of it is used afterwards
    if (picked && NSPointInRect([self convertPoint:event.locationInWindow fromView:nil], self.bounds)) picked();
}
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    for (NSTrackingArea* area in [self.trackingAreas copy]) [self removeTrackingArea:area];
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:self.bounds
                                                       options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveInKeyWindow
                                                         owner:self userInfo:nil]];
}
// Only a pointer that moves lights a row: one that rests where the list opens would look like a choice.
- (void)mouseMoved:(NSEvent*)event { if (!self.hovered) { self.hovered = YES; [self paint]; } }
- (void)mouseExited:(NSEvent*)event { self.hovered = NO; [self paint]; }
@end

@interface HoreyeusSuggestList : NSView
@property (nonatomic, copy) void (^picked)(NSInteger row);
@property (nonatomic, strong) NSMutableArray<HoreyeusSuggestRow*>* rowViews;
@property (nonatomic, strong) NSLayoutConstraint* tall;  // the height belongs to this view itself and outlives its removal
- (void)showRows:(NSArray<NSString*>*)rows at:(NSView*)box fill:(NSColor*)fill border:(NSColor*)border text:(NSColor*)text tint:(NSColor*)tint;
- (void)mark:(NSInteger)row;
- (BOOL)holds:(NSEvent*)event;  // a click of the mouse that lands in the list
@end
@implementation HoreyeusSuggestList
- (void)mouseDown:(NSEvent*)event {}  // the margin around the rows
// Under the address box, or above it when the box stands at the bottom of the window. On top of the page.
- (void)showRows:(NSArray<NSString*>*)rows at:(NSView*)box fill:(NSColor*)fill border:(NSColor*)border text:(NSColor*)text tint:(NSColor*)tint {
    NSView* content = box.window.contentView;
    [self removeFromSuperview];  // and with it the constraints to the window of the time before
    self.tall.active = NO;       // but not the height: it would keep the list as tall as it was at first
    if (!content || rows.count == 0) return;
    for (NSView* old in self.rowViews) [old removeFromSuperview];
    self.rowViews = [NSMutableArray arrayWithCapacity:rows.count];
    self.translatesAutoresizingMaskIntoConstraints = NO;
    self.wantsLayer = YES;
    self.layer.backgroundColor = fill.CGColor;
    self.layer.borderColor = border.CGColor;
    self.layer.borderWidth = 1;
    self.layer.cornerRadius = 10;
    const CGFloat height = static_cast<CGFloat>(rows.count) * kHySuggestRow + 2 * kHySuggestEdge;
    for (NSUInteger i = 0; i < rows.count; ++i) {
        HoreyeusSuggestRow* row = [[HoreyeusSuggestRow alloc] initWithFrame:NSZeroRect];
        row.translatesAutoresizingMaskIntoConstraints = NO;
        row.wantsLayer = YES;
        row.layer.cornerRadius = 6;
        row.tint = tint;
        __weak HoreyeusSuggestList* list = self;
        const NSInteger index = static_cast<NSInteger>(i);
        row.picked = ^{ if (list.picked) list.picked(index); };
        NSTextField* words = [NSTextField labelWithString:rows[i]];
        words.translatesAutoresizingMaskIntoConstraints = NO;
        words.textColor = text;
        words.font = [NSFont systemFontOfSize:14];
        words.lineBreakMode = NSLineBreakByTruncatingTail;
        // A long address is cut off; it never widens the list, the address box or the window, and a short one never
        // pulls them together (a label holds on to its own width unless told otherwise).
        [words setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
        [words setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                        forOrientation:NSLayoutConstraintOrientationHorizontal];
        [row addSubview:words];
        [self addSubview:row];
        [self.rowViews addObject:row];
        [NSLayoutConstraint activateConstraints:@[
            [words.leadingAnchor constraintEqualToAnchor:row.leadingAnchor constant:8],
            [words.trailingAnchor constraintEqualToAnchor:row.trailingAnchor constant:-8],
            [words.centerYAnchor constraintEqualToAnchor:row.centerYAnchor],
            [row.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:kHySuggestEdge],
            [row.trailingAnchor constraintEqualToAnchor:self.trailingAnchor constant:-kHySuggestEdge],
            [row.topAnchor constraintEqualToAnchor:self.topAnchor constant:kHySuggestEdge + static_cast<CGFloat>(i) * kHySuggestRow],
            [row.heightAnchor constraintEqualToConstant:kHySuggestRow],
        ]];
    }
    self.tall = [self.heightAnchor constraintEqualToConstant:height];
    [content addSubview:self];
    const NSRect at = [box convertRect:box.bounds toView:nil];  // window coordinates: y counts from the bottom
    const BOOL below = at.origin.y >= height + kHySuggestEdge;
    [NSLayoutConstraint activateConstraints:@[
        [self.leadingAnchor constraintEqualToAnchor:box.leadingAnchor],
        [self.trailingAnchor constraintEqualToAnchor:box.trailingAnchor],
        self.tall,
        below ? [self.topAnchor constraintEqualToAnchor:box.bottomAnchor constant:kHySuggestEdge]
              : [self.bottomAnchor constraintEqualToAnchor:box.topAnchor constant:-kHySuggestEdge],
    ]];
}
- (void)mark:(NSInteger)row {
    for (NSUInteger i = 0; i < self.rowViews.count; ++i) {
        self.rowViews[i].chosen = static_cast<NSInteger>(i) == row;
        self.rowViews[i].hovered = NO;  // the keys have the say until the pointer moves again
        [self.rowViews[i] paint];
    }
}
- (BOOL)holds:(NSEvent*)event {
    return self.superview && event.window == self.window &&
           NSPointInRect([self convertPoint:event.locationInWindow fromView:nil], self.bounds);
}
@end
