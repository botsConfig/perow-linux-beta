#pragma once
// The words the macOS program draws itself, in the language of the settings (by roman a. s. arco). Global scope, ARC.
// Only for texts PEROW wrote: never a page title, an address, a file or a bookmark name alone.

#import <Cocoa/Cocoa.h>

#include "mac_texts_logic.hpp"

#include <string>

static NSString* hy_mac_ns(const std::string& s) {
    NSString* r = [NSString stringWithUTF8String:s.c_str()];
    return r ? r : @"";
}
// A text of the translated list (ui_i18n.hpp) in the window's language.
static NSString* hy_mac_say(const std::string& text) { return hy_mac_ns(horeyeus::ui_i18n::say(text)); }
// The same for a text written as @"...".
static NSString* hy_say(NSString* text) { return text.length ? hy_mac_say(std::string(text.UTF8String)) : @""; }
