#pragma once
// Tools inside pages on macOS (by roman a. s. arco): "Go to the top / the end of the page", the reading aids, the watcher of
// websites, and the hooks of all the tools. The other tools are in the mac_*.hpp files included below. Behaviour, scripts
// and checks are those of the Windows and Linux ports (the shared headers). Included once, at global scope, from
// browser_ui_macos.mm after port_mac_part3.inc: the controller is complete there and p3's helpers are visible.
// Everything runs on the main thread; whatever waits for WebKit keeps the controller weakly and checks the alive flag.

#include "find_list.hpp"
#include "find_seed.hpp"
#include "gtk_highlights.hpp"  // the part without GTK: the checks of what a page answers, Undo, export
#include "highlights_api.hpp"
#include "mac_page_tools_logic.hpp"
#include "page_pictures.hpp"
#include "page_scroll.hpp"
#include "page_watch.hpp"
#include "peek_api.hpp"
#include "reading_aids.hpp"
#include "selection_bar_api.hpp"

namespace horeyeus {
namespace pt {

using Impl = BrowserApp::Impl;

static constexpr const char* kSelectionWorld = "perowSelection";  // the watcher and the bar at the selected text
static constexpr const char* kLineWorld = "perow-reading-line";
static constexpr const char* kFindWorld = "pw-find-list";
static constexpr const char* kHighlightWorld = "perow-highlights";
static constexpr const char* kPeekWorld = "perow-peek";

// ==================== WHAT THE TOOLS KEEP ====================
struct FindLine { int row; std::string heading; };  // row < 0: a heading

struct Find {
    NSView* panel = nil;
    NSTextField* field = nil;
    NSTextField* title = nil;
    NSTableView* table = nil;
    NSLayoutConstraint* height = nil;
    NSButton* case_box = nil;
    NSButton* words_box = nil;
    NSButton* accents_box = nil;
    NSButton* pattern_box = nil;
    HoreyeusPtListSource* source = nil;
    find_list::Options options;  // kept while the browser runs
    find_list::Result result;
    std::vector<FindLine> lines;
    int current = -1;
    unsigned seq = 0;  // number of the search: an answer to an older one is dropped
    bool pending = false, scheduled = false, step_wanted = false, step_back = false;
    __weak WKWebView* view = nil;  // the page the list belongs to
};

struct SelectionBar {
    NSPanel* panel = nil;
    __weak WKWebView* view = nil;
    unsigned serial = 0;  // grows with everything that makes an awaited answer too late
    unsigned timer = 0;   // number of the "close by itself" timer
    bool keyboard = false, more = false;
    int focus = -1;
    NSPoint at{};  // on the screen: where the button was released
    std::string text, site;
    std::vector<selection_bar::Button> buttons;
    NSMutableArray<NSButton*>* drawn = nil;
    std::vector<int> items;  // per drawn button: its place in `buttons`, -1 = "More"
};

struct Peek {
    __weak WKWebView* view = nil;   // the tab whose view is in the card
    __weak WKWebView* under = nil;  // the tab the card lies over
    NSTabViewItem* item = nil;      // the card's tab, which holds an empty view meanwhile (indices can move)
    NSView* dim = nil;
    NSView* card = nil;
    NSTextField* title = nil;
    NSTextField* address = nil;
    NSTextField* badge = nil;
    NSLayoutConstraint* left = nil;
    NSLayoutConstraint* right = nil;
    unsigned serial = 0;
    bool loading = false;
};

struct State {
    NSMapTable<WKWebView*, NSString*>* committed = [NSMapTable weakToStrongObjectsMapTable];
    NSMapTable<WKWebView*, NSNumber*>* watching = [NSMapTable weakToStrongObjectsMapTable];
    unsigned watch_gen = 0;
    NSMapTable<WKUserContentController*, WKUserScript*>* aid_scripts = [NSMapTable weakToStrongObjectsMapTable];
    NSMapTable<WKUserContentController*, NSString*>* aid_keys = [NSMapTable weakToStrongObjectsMapTable];
    std::string aid_shown;  // what the open documents were last given
    bool aid_shown_known = false;
    NSHashTable<WKWebView*>* line_on = [NSHashTable weakObjectsHashTable];
    NSMapTable<WKWebView*, NSString*>* show_later = [NSMapTable weakToStrongObjectsMapTable];  // "Show on the page"
    Find find;
    SelectionBar bar;
    Peek peek;
    HoreyeusPtScriptHandler* pictures = nil;
    NSMutableSet<HoreyeusPtDownload*>* saving = [NSMutableSet set];
    id resize_observer = nil;
};

// ==================== SMALL HELPERS ====================
static State& state_of(Impl* impl) {
    if (!impl->page_tools) impl->page_tools = std::make_shared<State>();
    return *impl->page_tools;
}
static NSString* words(const std::string& text) { return p3::nss(ui_i18n::say(text)); }
static void toast(Impl* impl, const std::string& text) { impl->show_toast(ui_i18n::say(text)); }

static bool is_tab(Impl* impl, WKWebView* wv) { return wv && impl->index_of(wv) < impl->tabs.size(); }
// A page of a tab that takes the browser's scripts: never a goudp:// app.
static bool scriptable(Impl* impl, WKWebView* wv) { return is_tab(impl, wv) && !p3::tab_is_goudp(impl, impl->index_of(wv)); }
static bool is_private(Impl* impl, WKWebView* wv) { return p3::tab_private(impl, impl->index_of(wv)); }

// The address of the page that is shown (never the one still on its way).
static std::string page_address(Impl* impl, WKWebView* wv) {
    if (!wv) return std::string();
    return pt_logic::shown_address(wv.loading, p3::url_of(wv), p3::stdstr([state_of(impl).committed objectForKey:wv]));
}
// The address of a website a tool may work on; "" for built-in, error and goudp pages.
static std::string web_address(Impl* impl, WKWebView* wv) {
    if (!scriptable(impl, wv) || p3::view_shows_error_page(wv)) return std::string();
    const std::string url = page_address(impl, wv);
    return p3::is_web(url) ? url : std::string();
}

// Runs `fn` later, if the window is still there.
static void later(HoreyeusBaseMacController* c, int ms, std::function<void(HoreyeusBaseMacController*)> fn) {
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = c.impl->alive;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * (int64_t)(NSEC_PER_SEC / 1000)), dispatch_get_main_queue(), ^{
        HoreyeusBaseMacController* me = weak_c;
        if (me && alive->load() && me.impl) fn(me);
    });
}

// A script in a world of the browser's own. `done` (optional) gets the answer when it is a text.
static void run(WKWebView* wv, const char* world, const std::string& js, std::function<void(bool, std::string)> done = nullptr) {
    if (!wv || js.empty()) return;
    void (^handler)(id, NSError*) = nil;
    if (done) {
        handler = ^(id result, NSError* error) {
            const bool has = !error && [result isKindOfClass:[NSString class]];
            done(has, has ? p3::stdstr((NSString*)result) : std::string());
        };
    }
    [wv evaluateJavaScript:p3::nss(js) inFrame:nil inContentWorld:[WKContentWorld worldWithName:p3::nss(world)] completionHandler:handler];
}

static void focus_page(Impl* impl) {
    if (impl->window && impl->active_view()) [impl->window makeFirstResponder:impl->active_view()];
}

static CGFloat corner(Impl* impl, int height) {
    return corners::native_radius(impl->config.corner_style, height, reskin_control_radius(impl->config));
}
static void paint(NSView* view, const std::string& fill, const std::string& border, CGFloat radius) {
    view.wantsLayer = YES;
    view.layer.backgroundColor = hy_color(fill).CGColor;
    view.layer.borderColor = hy_color(border).CGColor;
    view.layer.borderWidth = 1;
    view.layer.cornerRadius = radius;
}
static NSTextField* label(NSFont* font, const std::string& color) {
    NSTextField* l = [NSTextField labelWithString:@""];
    l.font = font;
    l.textColor = hy_color(color);
    l.lineBreakMode = NSLineBreakByTruncatingTail;
    l.translatesAutoresizingMaskIntoConstraints = NO;
    [l setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
    return l;
}
static HoreyeusPtButton* button(const std::string& title, const std::string& tip, void (^press)(void)) {
    HoreyeusPtButton* b = [HoreyeusPtButton buttonWithTitle:words(title) target:nil action:nil];
    b.target = b;
    b.action = @selector(ptFire:);
    b.onPress = press;
    if (!tip.empty()) b.toolTip = words(tip);
    b.translatesAutoresizingMaskIntoConstraints = NO;
    return b;
}

// ==================== THE TOOLS ====================
static void watch(HoreyeusBaseMacController* c, WKWebView* wv);
static void run_action(HoreyeusBaseMacController* c, const std::string& action);
static void sb_close(HoreyeusBaseMacController* c);
static void sb_released(HoreyeusBaseMacController* c, WKWebView* wv);
static void sb_open_keyboard(HoreyeusBaseMacController* c);
static bool sb_key(HoreyeusBaseMacController* c, unsigned short code, bool shift);
static void pk_open(HoreyeusBaseMacController* c, WKWebView* src, const std::string& url);
static void pk_release(HoreyeusBaseMacController* c);
static void pk_close(HoreyeusBaseMacController* c);
static void pk_keep(HoreyeusBaseMacController* c);
static void pk_layout(HoreyeusBaseMacController* c);
static bool pk_offered(HoreyeusBaseMacController* c, WKWebView* src, const std::string& url);
static void fl_show(HoreyeusBaseMacController* c);
static void fl_close(HoreyeusBaseMacController* c, bool give_focus_back);
static void fl_size(HoreyeusBaseMacController* c);
static bool fl_field_focused(HoreyeusBaseMacController* c);
static bool fl_table_key(HoreyeusBaseMacController* c, unsigned short code);
static void hl_add(HoreyeusBaseMacController* c);
static void hl_loaded(HoreyeusBaseMacController* c, WKWebView* wv);
static std::string hl_key(Impl* impl, WKWebView* wv);
static void pp_open(HoreyeusBaseMacController* c);

#include "mac_find_list.hpp"
#include "mac_highlights.hpp"
#include "mac_peek.hpp"
#include "mac_pictures.hpp"
#include "mac_selection_bar.hpp"

// ==================== READING AIDS: THE SHEET ====================
static std::string ra_script(Impl* impl) {
    const std::string css = reading_aids::sheet(impl->config, !impl->config.palette().is_light);
    return reading_aids::sheet_script(css, css.empty() ? std::vector<std::string>() : reading_aids::sites(impl->config.aid_skip_sites));
}

// Makes the script every new document runs follow the settings. WebKit removes user scripts only all at once.
static void ra_follow(Impl* impl, WKUserContentController* ucc, const std::string& script) {
    if (!ucc) return;
    State& st = state_of(impl);
    const std::string key = reading_aids::any(impl->config) ? script : std::string();
    if (p3::stdstr([st.aid_keys objectForKey:ucc]) == key) return;
    WKUserScript* mine = [st.aid_scripts objectForKey:ucc];
    if (mine) {
        NSArray<WKUserScript*>* all = [ucc.userScripts copy];
        [ucc removeAllUserScripts];
        for (WKUserScript* other in all)
            if (other != mine) [ucc addUserScript:other];
        [st.aid_scripts removeObjectForKey:ucc];
    }
    if (!key.empty()) {
        WKUserScript* fresh = [[WKUserScript alloc] initWithSource:p3::nss(script)
                                                    injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                                 forMainFrameOnly:NO];
        [ucc addUserScript:fresh];
        [st.aid_scripts setObject:fresh forKey:ucc];
    }
    [st.aid_keys setObject:p3::nss(key) forKey:ucc];
}

// The settings or the theme changed: new documents and the ones shown.
void settings_changed(BrowserApp::Impl* impl) {
    if (!impl) return;
    State& st = state_of(impl);
    const std::string script = ra_script(impl);
    const bool changed = st.aid_shown_known && st.aid_shown != script;
    st.aid_shown = script;
    st.aid_shown_known = true;
    for (WKWebView* wv : impl->tabs) {
        if (!scriptable(impl, wv)) continue;
        ra_follow(impl, wv.configuration.userContentController, script);
        if (changed && !web_address(impl, wv).empty()) p3::eval_js(wv, script);
    }
}

// "Turn reading aids off for this site", offered in the quick find for a website tab.
static std::string aid_host(Impl* impl) {
    const std::string url = web_address(impl, impl->active_view());
    return url.empty() ? std::string() : reading_aids::host_of(url);
}
std::string aid_row(HoreyeusBaseMacController* c) {
    const std::string host = aid_host(c.impl);
    if (host.empty()) return std::string();
    return ui_i18n::say(reading_aids::site_skipped(c.impl->config, host) ? "Turn reading aids on for this site"
                                                                          : "Turn reading aids off for this site");
}
void toggle_aid_site(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    UserConfig& cfg = impl->config;
    const std::string host = aid_host(impl);
    if (host.empty()) return;
    const bool skipped = reading_aids::site_skipped(cfg, host);
    if (!reading_aids::any(cfg)) { p3::open_tab(c, "perow://settings/?tab=browsing#reading-aids", true, false, false); return; }
    if (skipped) reading_aids::allow_site(cfg, host);
    else if (!reading_aids::add_site(cfg, host)) { toast(impl, "The list of sites without reading aids is full."); return; }
    cfg.save();
    settings_changed(impl);
    p3::reload_pages(impl, "perow://settings");  // the list there
    toast(impl, std::string(skipped ? "Reading aids on for " : "Reading aids off for ") + host);
}

// ==================== THE READING LINE ====================
static bool rl_on(Impl* impl) {
    WKWebView* wv = impl->active_view();
    return wv && [state_of(impl).line_on containsObject:wv];
}
static void rl_set(Impl* impl, bool on) {
    WKWebView* wv = impl->active_view();
    if (!scriptable(impl, wv)) return;
    if (on) [state_of(impl).line_on addObject:wv];
    else [state_of(impl).line_on removeObject:wv];
    run(wv, kLineWorld, reading_aids::line_script(on));
}
static void rl_toggle(Impl* impl) {
    WKWebView* wv = impl->active_view();
    const std::string url = scriptable(impl, wv) && !p3::view_shows_error_page(wv) ? page_address(impl, wv) : std::string();
    if (!p3::is_web(url) && !p3::starts(url, "file://")) { toast(impl, "The reading line works on websites and files."); return; }
    const bool on = !rl_on(impl);
    rl_set(impl, on);
    if (on) toast(impl, "Reading line on. Alt+Up and Alt+Down move it, Escape ends it.");
}

// ==================== ACTIONS ====================
static void scroll_page(Impl* impl, bool end) {
    WKWebView* wv = impl->active_view();
    if (!scriptable(impl, wv)) return;
    const bool smooth = !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
    run(wv, kSelectionWorld, page_scroll::go_js(end, smooth));
}

static void run_action(HoreyeusBaseMacController* c, const std::string& action) {
    Impl* impl = c.impl;
    if (action == "scroll_top" || action == "scroll_bottom") scroll_page(impl, action == "scroll_bottom");
    else if (action == "reading_line") rl_toggle(impl);
    else if (action == "pictures") pp_open(c);
    else if (action == "find_list") fl_show(c);
    else if (action == "highlight") hl_add(c);
    else if (action == "selection_tools") sb_open_keyboard(c);
}
void action(HoreyeusBaseMacController* c, const std::string& name) {
    if (c && c.impl) run_action(c, name);
}

// A shortcut while the link preview is open: closing the tab closes the card (true); anything else makes a tab of it first.
bool shortcut(HoreyeusBaseMacController* c, const std::string& name) {
    if (!c.impl->page_tools || !state_of(c.impl).peek.view) return false;
    if (peek::for_action(name) == peek::Next::Close) { pk_close(c); return true; }
    pk_keep(c);
    return false;
}

// ==================== WHAT THE USER DOES ON A PAGE ====================
static void page_event(HoreyeusBaseMacController* c, WKWebView* wv, const std::string& message) {
    passkeys::Json j;
    if (!passkeys::json_parse(message, j, 2)) return;
    const std::string what = j.get_string("e");
    Impl* impl = c.impl;
    if (what == "link") pk_open(c, wv, j.get_string("u"));
    else if (wv != impl->active_view()) return;
    else if (what == "up") sb_released(c, wv);
    else if (what == "off" && !state_of(impl).bar.keyboard) sb_close(c);
}

// The watcher of page_watch.hpp answers one thing at a time and is armed again for the next one.
static void watch(HoreyeusBaseMacController* c, WKWebView* wv) {
    Impl* impl = c.impl;
    if (web_address(impl, wv).empty()) return;
    State& st = state_of(impl);
    if ([st.watching objectForKey:wv]) return;
    const unsigned gen = ++st.watch_gen;
    [st.watching setObject:@(gen) forKey:wv];
    __weak HoreyeusBaseMacController* weak_c = c;
    __weak WKWebView* weak_wv = wv;
    auto alive = impl->alive;
    [wv callAsyncJavaScript:p3::nss("return " + page_watch::watch_js() + ";")
                  arguments:@{}
                    inFrame:nil
             inContentWorld:[WKContentWorld worldWithName:p3::nss(kSelectionWorld)]
          completionHandler:^(id result, NSError* error) {
              HoreyeusBaseMacController* me = weak_c;
              WKWebView* view = weak_wv;
              if (!me || !view || !alive->load() || !me.impl) return;
              State& now = state_of(me.impl);
              NSNumber* armed = [now.watching objectForKey:view];
              if (!armed || armed.unsignedIntValue != gen) return;
              [now.watching removeObjectForKey:view];
              if (error || ![result isKindOfClass:[NSString class]]) return;  // a new document: armed again when it has loaded
              watch(me, view);
              page_event(me, view, p3::stdstr((NSString*)result));
          }];
}

// ==================== WHAT HAPPENS TO A TAB ====================
// A new view (not a goudp:// app's), before its first page loads.
void attach(HoreyeusBaseMacController* c, WKUserContentController* ucc) {
    if (!c || !c.impl) return;
    Impl* impl = c.impl;
    State& st = state_of(impl);
    ra_follow(impl, ucc, ra_script(impl));
    if (!st.resize_observer) {
        __weak HoreyeusBaseMacController* weak_c = c;
        auto alive = impl->alive;
        st.resize_observer = [[NSNotificationCenter defaultCenter]
            addObserverForName:NSWindowDidResizeNotification
                        object:nil
                         queue:[NSOperationQueue mainQueue]
                    usingBlock:^(NSNotification* note) {
                        HoreyeusBaseMacController* me = weak_c;
                        if (!me || !alive->load() || !me.impl || note.object != me.impl->window) return;
                        sb_close(me);
                        pk_layout(me);
                        fl_size(me);
                    }];
    }
}

// A new document is shown: what the tools kept about the old one is gone.
void committed(HoreyeusBaseMacController* c, WKWebView* wv) {
    Impl* impl = c.impl;
    if (!impl || !is_tab(impl, wv)) return;
    State& st = state_of(impl);
    [st.committed setObject:p3::nss(p3::url_of(wv)) forKey:wv];
    [st.watching removeObjectForKey:wv];
    [st.line_on removeObject:wv];
    if (st.peek.view == wv) st.peek.loading = true;
    if (st.find.panel && st.find.view == wv) fl_close(c, false);
    if (st.bar.view == wv) sb_close(c);  // the selected text belongs to the old document
}

// A navigation of the tab came to its end.
void loaded(HoreyeusBaseMacController* c, WKWebView* wv) {
    Impl* impl = c.impl;
    if (!impl || !scriptable(impl, wv)) return;
    State& st = state_of(impl);
    if (st.peek.view == wv) st.peek.loading = false;
    hl_loaded(c, wv);
    watch(c, wv);
}

void closing(HoreyeusBaseMacController* c, WKWebView* wv) {
    Impl* impl = c.impl;
    if (!impl || !wv || !impl->page_tools) return;
    State& st = state_of(impl);
    if (st.peek.view == wv || st.peek.under == wv) pk_release(c);  // its view goes back to its tab before a tab is removed
    if (st.bar.view == wv) sb_close(c);
    if (st.find.panel && st.find.view == wv) fl_close(c, false);
    [st.committed removeObjectForKey:wv];
    [st.watching removeObjectForKey:wv];
    [st.line_on removeObject:wv];
    [st.show_later removeObjectForKey:wv];
}

// A download was cancelled from the list: WebKit tells its delegate nothing then, so the owner is told here.
void download_cancelled(Impl* impl, WKDownload* download) {
    if (!impl || !download || !impl->page_tools) return;
    for (HoreyeusPtDownload* holder in [state_of(impl).saving allObjects])
        if (holder.transfer == download && holder.done) holder.done(NO);
}

bool in_card(Impl* impl, WKWebView* wv) { return wv && impl->page_tools && state_of(impl).peek.view == wv; }

// The card goes when another tab is shown, its page stays as an ordinary tab. A tab opened in the background is selected
// for a moment only, so this looks once the selection has settled.
static void pk_after_switch(HoreyeusBaseMacController* c) {
    State& st = state_of(c.impl);
    NSTabViewItem* item = [c.impl->tab_view selectedTabViewItem];
    if (!st.peek.view || st.peek.under == item.view) return;
    WKWebView* carded = st.peek.view;
    const bool its_own = item == st.peek.item;
    pk_release(c);
    if (its_own) [c p1TabShown:carded];
}

// Another tab is shown.
void tab_selected(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    if (!impl || !impl->page_tools) return;
    State& st = state_of(impl);
    // The tab view's own selection: a tab that is just being added is not in impl->tabs yet.
    NSTabViewItem* item = [impl->tab_view selectedTabViewItem];
    NSView* cur = item.view;
    if (st.bar.view != cur) sb_close(c);
    if (st.peek.view && st.peek.under != cur) later(c, 0, pk_after_switch);
    if (st.find.panel && st.find.view != item.view) fl_close(c, false);
}

// ==================== KEYS ====================
// Keys for a field of the tools' own: no browser shortcut takes them.
bool own_keys(HoreyeusBaseMacController* c, NSEvent* event) {
    if (!c.impl->page_tools || !fl_field_focused(c)) return false;
    const NSEventModifierFlags f = event.modifierFlags;
    return !(f & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption));
}

// Keys the tools take before the shortcuts. True = used up.
bool key(HoreyeusBaseMacController* c, NSEvent* event) {
    Impl* impl = c.impl;
    if (!impl->page_tools) return false;
    State& st = state_of(impl);
    const unsigned short code = event.keyCode;
    const NSEventModifierFlags f = event.modifierFlags;
    const bool cmd = f & (NSEventModifierFlagCommand | NSEventModifierFlagControl);
    const bool opt = f & NSEventModifierFlagOption, shift = f & NSEventModifierFlagShift;
    constexpr unsigned short kReturn = 36, kEnter = 76, kEscape = 53, kDown = 125, kUp = 126;
    if (!cmd && !opt && st.bar.panel && st.bar.keyboard && sb_key(c, code, shift)) return true;
    if (!cmd && !opt && !shift && fl_table_key(c, code)) return true;
    NSResponder* first = impl->window.firstResponder;
    const bool typing = [first isKindOfClass:[NSText class]];  // a field of the browser's own is edited
    if (st.peek.view && !opt && !shift) {
        if ((code == kReturn || code == kEnter) && cmd && !typing) { pk_keep(c); return true; }
        if (code == kEscape && !cmd && !typing) {
            WKWebView* wv = st.peek.view;
            if ([first isKindOfClass:[NSView class]] && [(NSView*)first isDescendantOf:wv]) {  // the page gets the key too
                __weak HoreyeusBaseMacController* weak_c = c;
                __weak WKWebView* weak_wv = wv;
                auto alive = impl->alive;
                run(wv, kPeekWorld, peek::field_js(), [weak_c, weak_wv, alive](bool, std::string answer) {
                    HoreyeusBaseMacController* me = weak_c;
                    if (!me || !alive->load() || answer == "field" || !weak_wv || state_of(me.impl).peek.view != weak_wv) return;
                    later(me, 0, [](HoreyeusBaseMacController* x) { pk_close(x); });
                });
                return false;
            }
            later(c, 0, [](HoreyeusBaseMacController* x) { pk_close(x); });
            return true;
        }
    }
    if (!typing && rl_on(impl)) {  // Escape ends the reading line, Option+Up and Option+Down move it
        if (code == kEscape && !cmd && !opt && !shift) { rl_set(impl, false); return true; }
        if (opt && !cmd && !shift && (code == kUp || code == kDown)) {
            run(impl->active_view(), kLineWorld, reading_aids::line_step_script(code == kUp ? -1 : 1));
            return true;
        }
    }
    return false;
}

// ==================== CONTEXT MENU ====================
void context_menu(HoreyeusBaseMacController* c, WKWebView* wv, NSMenu* menu, const std::string& link) {
    Impl* impl = c.impl;
    if (!scriptable(impl, wv)) return;
    bool selection = false;  // WebKit offers "Copy" when text is selected
    for (NSMenuItem* item in menu.itemArray)
        if ([item.identifier isEqualToString:@"WKMenuItemIdentifierCopy"]) selection = true;
    __weak HoreyeusBaseMacController* weak_c = c;
    __weak WKWebView* weak_wv = wv;
    // The entry belongs to this page: its tab comes to the front first.
    auto on_page = [weak_c, weak_wv](void (*fn)(HoreyeusBaseMacController*)) {
        HoreyeusBaseMacController* me = weak_c;
        WKWebView* view = weak_wv;
        if (!me || !view || !is_tab(me.impl, view)) return;
        if (me.impl->active_view() != view) [me selectTabAtIndex:static_cast<NSInteger>(me.impl->index_of(view))];
        fn(me);
    };
    if (!link.empty() && pk_offered(c, wv, link)) {
        const std::string url = link;
        p1_add(menu, words("Preview Link"), ^{
            HoreyeusBaseMacController* me = weak_c;
            WKWebView* view = weak_wv;
            if (me && view) pk_open(me, view, url);
        });
    }
    if (selection && !is_private(impl, wv) && !hl_key(impl, wv).empty())
        p1_add(menu, words("Highlight"), ^{ on_page(hl_add); });
    if (!web_address(impl, wv).empty())
        p1_add(menu, words("Pictures on this page"), ^{ on_page(pp_open); });
}

}  // namespace pt
}  // namespace horeyeus
