// Keys and pointer for the desk test (mac_desk.sh), posted as a person's input would arrive. Built on the machine that
// runs the test:  clang -O1 -Wall -o desk_input input.c -framework ApplicationServices
// Commands (points of the screen, origin at the top left):
//   trusted                           exit 0 when this program may send input (System Settings > Privacy > Accessibility)
//   key <mod+mod+name>                one key with its modifiers (cmd shift alt ctrl), e.g. cmd+shift+t, esc, shift_r
//   type <text>                       the text, character by character (no key codes, any language)
//   click|rclick|mclick|dblclick|altclick|cmdclick|shiftclick|move <x> <y>
//   drag <x1> <y1> <x2> <y2>
//   scroll <x> <y> <lines>            lines > 0 goes down
//   window <pid> <x> <y> <w> <h>      places the program's front window
#include <ApplicationServices/ApplicationServices.h>

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void pause_ms(int ms) { usleep((useconds_t)ms * 1000); }

static void post(CGEventRef event) {
    if (!event) { fprintf(stderr, "no event\n"); exit(1); }
    CGEventPost(kCGHIDEventTap, event);
    CFRelease(event);
    pause_ms(12);
}

// ---- keys (the codes of an ANSI keyboard) ----
struct key_name { const char* name; CGKeyCode code; };
static const struct key_name kKeys[] = {
    {"a", 0}, {"b", 11}, {"c", 8}, {"d", 2}, {"e", 14}, {"f", 3}, {"g", 5}, {"h", 4}, {"i", 34}, {"j", 38}, {"k", 40},
    {"l", 37}, {"m", 46}, {"n", 45}, {"o", 31}, {"p", 35}, {"q", 12}, {"r", 15}, {"s", 1}, {"t", 17}, {"u", 32},
    {"v", 9}, {"w", 13}, {"x", 7}, {"y", 16}, {"z", 6},
    {"0", 29}, {"1", 18}, {"2", 19}, {"3", 20}, {"4", 21}, {"5", 23}, {"6", 22}, {"7", 26}, {"8", 28}, {"9", 25},
    {"equal", 24}, {"minus", 27}, {"leftbracket", 33}, {"rightbracket", 30}, {"backslash", 42}, {"semicolon", 41},
    {"quote", 39}, {"comma", 43}, {"period", 47}, {"slash", 44}, {"grave", 50},
    {"ret", 36}, {"tab", 48}, {"spc", 49}, {"backspace", 51}, {"esc", 53}, {"delete", 117},
    {"home", 115}, {"end", 119}, {"pgup", 116}, {"pgdn", 121}, {"left", 123}, {"right", 124}, {"down", 125}, {"up", 126},
    {"f1", 122}, {"f2", 120}, {"f3", 99}, {"f4", 118}, {"f5", 96}, {"f6", 97}, {"f7", 98}, {"f8", 100}, {"f9", 101},
    {"f10", 109}, {"f11", 103}, {"f12", 111},
    {"shift_l", 56}, {"shift_r", 60},
};

struct modifier { const char* name; CGKeyCode code; CGEventFlags flag; };
static const struct modifier kModifiers[] = {
    {"cmd", 55, kCGEventFlagMaskCommand},
    {"shift", 56, kCGEventFlagMaskShift},
    {"alt", 58, kCGEventFlagMaskAlternate},
    {"ctrl", 59, kCGEventFlagMaskControl},
};
enum { kModifierCount = sizeof(kModifiers) / sizeof(kModifiers[0]) };

static void key_event(CGKeyCode code, bool down, CGEventFlags flags) {
    CGEventRef event = CGEventCreateKeyboardEvent(NULL, code, down);
    if (event) CGEventSetFlags(event, flags);
    post(event);
}

static int key(const char* combo) {
    char buffer[64];
    snprintf(buffer, sizeof buffer, "%s", combo);
    CGEventFlags flags = 0;
    int held[kModifierCount] = {0};
    char* name = buffer;
    for (char* plus = strchr(name, '+'); plus && plus[1]; plus = strchr(name, '+')) {
        *plus = 0;
        int found = 0;
        for (int i = 0; i < kModifierCount; ++i)
            if (strcmp(name, kModifiers[i].name) == 0) { held[i] = 1; found = 1; }
        if (!found) { fprintf(stderr, "unknown modifier: %s\n", name); return 1; }
        name = plus + 1;
    }
    for (size_t k = 0; k < sizeof(kKeys) / sizeof(kKeys[0]); ++k) {
        if (strcmp(name, kKeys[k].name) != 0) continue;
        for (int i = 0; i < kModifierCount; ++i)
            if (held[i]) { flags |= kModifiers[i].flag; key_event(kModifiers[i].code, true, flags); }
        // A modifier pressed on its own carries its own flag, as from a keyboard.
        const CGEventFlags own = strncmp(name, "shift_", 6) == 0 ? kCGEventFlagMaskShift : 0;
        key_event(kKeys[k].code, true, flags | own);
        pause_ms(30);
        key_event(kKeys[k].code, false, flags);
        for (int i = kModifierCount - 1; i >= 0; --i)
            if (held[i]) { flags &= ~kModifiers[i].flag; key_event(kModifiers[i].code, false, flags); }
        return 0;
    }
    fprintf(stderr, "unknown key: %s\n", name);
    return 1;
}

static int type_text(const char* text) {
    CFStringRef string = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    if (!string) { fprintf(stderr, "the text is not UTF-8\n"); return 1; }
    const CFIndex length = CFStringGetLength(string);
    for (CFIndex i = 0; i < length;) {
        UniChar units[2];
        UniCharCount count = 1;
        units[0] = CFStringGetCharacterAtIndex(string, i);
        if (CFStringIsSurrogateHighCharacter(units[0]) && i + 1 < length) { units[1] = CFStringGetCharacterAtIndex(string, i + 1); count = 2; }
        for (int down = 1; down >= 0; --down) {
            CGEventRef event = CGEventCreateKeyboardEvent(NULL, 0, down != 0);
            if (event) {
                CGEventSetFlags(event, 0);
                CGEventKeyboardSetUnicodeString(event, count, units);
            }
            post(event);
        }
        pause_ms(25);
        i += (CFIndex)count;
    }
    CFRelease(string);
    return 0;
}

// ---- pointer ----
static void mouse(CGEventType type, CGPoint at, CGMouseButton button, CGEventFlags flags, int clicks) {
    CGEventRef event = CGEventCreateMouseEvent(NULL, type, at, button);
    if (event) {
        CGEventSetFlags(event, flags);
        CGEventSetIntegerValueField(event, kCGMouseEventClickState, clicks);
    }
    post(event);
}

static void move_to(CGPoint at) {
    mouse(kCGEventMouseMoved, at, kCGMouseButtonLeft, 0, 0);
    pause_ms(150);
}

static void click(CGPoint at, CGEventType down, CGEventType up, CGMouseButton button, CGEventFlags flags, int times) {
    move_to(at);
    for (int n = 1; n <= times; ++n) {
        mouse(down, at, button, flags, n);
        pause_ms(40);
        mouse(up, at, button, flags, n);
        pause_ms(60);
    }
}

static void drag(CGPoint from, CGPoint to) {
    move_to(from);
    mouse(kCGEventLeftMouseDown, from, kCGMouseButtonLeft, 0, 1);
    pause_ms(200);
    for (int i = 1; i <= 25; ++i) {
        const CGPoint at = CGPointMake(from.x + (to.x - from.x) * i / 25, from.y + (to.y - from.y) * i / 25);
        mouse(kCGEventLeftMouseDragged, at, kCGMouseButtonLeft, 0, 1);
        pause_ms(25);
    }
    pause_ms(250);
    mouse(kCGEventLeftMouseUp, to, kCGMouseButtonLeft, 0, 1);
}

// ---- window ----
static int place_window(pid_t pid, CGPoint origin, CGSize size) {
    AXUIElementRef app = AXUIElementCreateApplication(pid);
    if (!app) return 1;
    CFTypeRef value = NULL;
    int result = 1;
    if (AXUIElementCopyAttributeValue(app, kAXMainWindowAttribute, &value) == kAXErrorSuccess && value) {
        AXUIElementRef window = (AXUIElementRef)value;
        AXValueRef position = AXValueCreate(kAXValueTypeCGPoint, &origin);
        AXValueRef extent = AXValueCreate(kAXValueTypeCGSize, &size);
        if (position && extent && AXUIElementSetAttributeValue(window, kAXPositionAttribute, position) == kAXErrorSuccess &&
            AXUIElementSetAttributeValue(window, kAXSizeAttribute, extent) == kAXErrorSuccess)
            result = 0;
        if (position) CFRelease(position);
        if (extent) CFRelease(extent);
        CFRelease(value);
    }
    CFRelease(app);
    if (result) fprintf(stderr, "the window could not be placed\n");
    return result;
}

static CGPoint point(char** argv, int at) { return CGPointMake(atof(argv[at]), atof(argv[at + 1])); }

int main(int argc, char** argv) {
    const char* command = argc > 1 ? argv[1] : "";
    if (strcmp(command, "trusted") == 0) {
        if (AXIsProcessTrusted()) { puts("Accessibility: granted"); return 0; }
        puts("Accessibility: NOT granted to this shell; no key or pointer event would reach the browser");
        return 1;
    }
    if (strcmp(command, "key") == 0 && argc == 3) return key(argv[2]);
    if (strcmp(command, "type") == 0 && argc == 3) return type_text(argv[2]);
    if (argc == 4) {
        const CGPoint at = point(argv, 2);
        const CGEventType down = kCGEventLeftMouseDown, up = kCGEventLeftMouseUp;
        if (strcmp(command, "move") == 0) { move_to(at); return 0; }
        if (strcmp(command, "click") == 0) { click(at, down, up, kCGMouseButtonLeft, 0, 1); return 0; }
        if (strcmp(command, "dblclick") == 0) { click(at, down, up, kCGMouseButtonLeft, 0, 2); return 0; }
        if (strcmp(command, "altclick") == 0) { click(at, down, up, kCGMouseButtonLeft, kCGEventFlagMaskAlternate, 1); return 0; }
        if (strcmp(command, "cmdclick") == 0) { click(at, down, up, kCGMouseButtonLeft, kCGEventFlagMaskCommand, 1); return 0; }
        if (strcmp(command, "shiftclick") == 0) { click(at, down, up, kCGMouseButtonLeft, kCGEventFlagMaskShift, 1); return 0; }
        if (strcmp(command, "rclick") == 0) { click(at, kCGEventRightMouseDown, kCGEventRightMouseUp, kCGMouseButtonRight, 0, 1); return 0; }
        if (strcmp(command, "mclick") == 0) { click(at, kCGEventOtherMouseDown, kCGEventOtherMouseUp, kCGMouseButtonCenter, 0, 1); return 0; }
    }
    if (strcmp(command, "drag") == 0 && argc == 6) { drag(point(argv, 2), point(argv, 4)); return 0; }
    if (strcmp(command, "scroll") == 0 && argc == 5) {
        move_to(point(argv, 2));
        const int lines = atoi(argv[4]);
        for (int i = 0; i < abs(lines); ++i)  // one line per event: a large step would be cut short
            post(CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, (int32_t)(lines > 0 ? -1 : 1)));
        return 0;
    }
    if (strcmp(command, "window") == 0 && argc == 7)
        return place_window((pid_t)atoi(argv[2]), point(argv, 3), CGSizeMake(atof(argv[5]), atof(argv[6])));
    fprintf(stderr, "usage: desk_input trusted|key|type|click|rclick|mclick|dblclick|altclick|cmdclick|shiftclick|move|drag|scroll|window ...\n");
    return 2;
}
