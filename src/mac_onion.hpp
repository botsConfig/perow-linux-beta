#pragma once

// macOS: pictures, scripts, frames and fetches of a page never go to a .onion name (onion_rule.hpp). Navigations are
// refused by the navigation delegate; this is a WKContentRuleList for everything else, for every view that is not Tor.

#import <WebKit/WebKit.h>

#include "debug_log.hpp"
#include "onion_rule.hpp"

#include <filesystem>
#include <string>

namespace horeyeus::mac_onion {

static WKContentRuleList* g_rule = nil;

inline void add(WKUserContentController* ucc) {
    if (g_rule) [ucc addContentRuleList:g_rule];
}

inline void failed(NSString* why) {
    NSLog(@"PEROW: the .onion block rule was not made (%@); only navigations to .onion are refused.", why);
    debuglog::log("onion", "the block rule was not compiled");
}

// Compiles the rule and waits for WebKit's answer (on the main thread), so it stands before the first page loads.
// `late` runs when the answer comes after the wait has ended: the views made by then still need the rule.
inline void compile(const std::string& store_dir, void (^late)(void)) {
    std::error_code ec;
    std::filesystem::create_directories(store_dir, ec);
    NSString* dir = [NSString stringWithUTF8String:store_dir.c_str()];
    WKContentRuleListStore* store = dir ? [WKContentRuleListStore storeWithURL:[NSURL fileURLWithPath:dir]] : nil;
    NSString* json = [NSString stringWithUTF8String:onion::content_rules_json().c_str()];
    if (!store || !json) { failed(@"no rule store"); return; }
    __block BOOL done = NO, waiting = YES;
    [store compileContentRuleListForIdentifier:@"perow-onion" encodedContentRuleList:json
                             completionHandler:^(WKContentRuleList* list, NSError* error) {
        done = YES;
        if (!list) { failed(error.localizedDescription ?: @"unknown error"); return; }
        g_rule = list;
        if (!waiting && late) late();
    }];
    NSDate* limit = [NSDate dateWithTimeIntervalSinceNow:5];
    while (!done && limit.timeIntervalSinceNow > 0)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
    waiting = NO;
    if (!done) NSLog(@"PEROW: the .onion block rule is not compiled yet; the first pages load without it.");
}

}  // namespace horeyeus::mac_onion
