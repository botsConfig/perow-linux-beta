// Video and sound on macOS (by roman a. s. arco): the video fills the tab, repeats or gives its current picture; the list
// "What is playing"; the playing video in a small box while other tabs are used. The page scripts, the rules and the
// texts are in video_tools.hpp, playing.hpp and playing_state.hpp; nothing here is stored. Members of BrowserApp::Impl,
// included inside it. Names start with mm_. Everything runs on the main thread.
//
// For the toolbar: mac_playing_visible() says whether the music button is shown (update_toolbar_state() is called when
// that changes), mac_playing_clicked() is its action.
#pragma once

struct MmPlayed {  // what is known about a tab's sound
    WKWebView* __weak view = nil;
    playing::Since since;
    playing::Info info;
    playing::SoundFrames sound;
    bool refused = false;  // Play left it paused
};
struct MmRow {
    WKWebView* __weak view = nil;
    std::string title, site, note;
    bool paused = false, muted = false, can_pause = true, video = false, in_corner = false;
};

std::function<void(WKWebView*)> mm_select;        // shows that tab (set in init_ui)
std::function<void(const std::string&)> mm_run;   // runs a keybinds.hpp action (set in init_ui)

NSHashTable<WKWebView*>* mm_filled = [NSHashTable weakObjectsHashTable];  // a video fills the tab: Escape takes it back
std::vector<MmPlayed> mm_tabs;
HoreyeusMediaSound* mm_heard = nil;
bool mm_ticking = false, mm_wanted = false;  // mm_wanted: some tab has a row
int mm_ticks = 0;

NSPopover* mm_pop = nil;  // the list
HoreyeusMediaPopDelegate* mm_pop_delegate = nil;
NSView* mm_list = nil;
std::vector<MmRow> mm_shown;
std::map<int, NSView*> mm_cells;  // row * 4 + column -> the box behind that stop
NSMutableArray* mm_list_targets = nil;
int mm_row = 0, mm_col = 0;
std::int64_t mm_list_closed_at = 0;

WKWebView* mm_corner_view = nil;  // the tab whose video is in the box; nil: no box
NSView* mm_box = nil;
NSView* mm_holder = nil;  // where the web view stands inside the box
NSButton* mm_other_btn = nil;
NSButton* mm_close_btn = nil;  // the corner box's other two buttons, worded again after a language change
NSButton* mm_back_btn = nil;
NSLayoutConstraint* mm_box_lead = nil;
NSLayoutConstraint* mm_box_trail = nil;
NSLayoutConstraint* mm_box_bottom = nil;
NSMutableArray* mm_box_targets = nil;
bool mm_left = false, mm_offered = false;  // the offer is made once per start
WKWebView* __weak mm_front = nil;
NSMapTable<WKWebView*, NSNumber*>* mm_seen = [NSMapTable weakToStrongObjectsMapTable];  // when each tab was last in front
unsigned long long mm_seq = 0;

// ==================== SHARED ====================
static std::int64_t mm_now() {
    return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                         std::chrono::steady_clock::now().time_since_epoch()).count());
}
static NSString* mm_ns(const std::string& s) { return [NSString stringWithUTF8String:s.c_str()] ?: @""; }
static NSString* mm_say_ns(const std::string& s) { return mm_ns(ui_i18n::say(s)); }
void mm_say(const std::string& text) {
    if (!text.empty()) show_toast(ui_i18n::say(text));
}
static WKContentWorld* mm_world() { return [WKContentWorld worldWithName:mm_ns(video_tools::kWorld)]; }
static std::string mm_url(WKWebView* wv) { return wv.URL.absoluteString.UTF8String ?: ""; }

// goudp:// app views and built-in pages get no script.
bool mm_scripted(WKWebView* wv) const {
    const size_t i = index_of(wv);
    return i < tabs.size() && !(i < tab_goudp.size() && tab_goudp[i]) && video_tools::offered(mm_url(wv));
}

// One script of the video tools in their own world. `done` is not called once the tab or the window is gone.
void mm_eval(WKWebView* wv, const std::string& script, std::function<void(WKWebView*, const std::string&)> done = {}) {
    if (!wv) return;
    auto guard = alive;
    Impl* me = this;
    WKWebView* __weak weak = wv;
    [wv evaluateJavaScript:mm_ns(script) inFrame:nil inContentWorld:mm_world() completionHandler:^(id result, NSError* error) {
        WKWebView* v = weak;
        if (!done || !guard->load() || !v || me->index_of(v) >= me->tabs.size()) return;
        std::string code;
        if (!error && [result isKindOfClass:[NSString class]]) code = ((NSString*)result).UTF8String ?: "";
        done(v, code);
    }];
}

// ==================== WEB VIEW SETUP AND TAB HOOKS ====================
// makeWebViewIsolated: every frame says when it is heard, from a script world that pages cannot reach.
void mm_setup(WKUserContentController* ucc) {
    if (!mm_heard) {
        mm_heard = [[HoreyeusMediaSound alloc] init];
        auto guard = alive;
        Impl* me = this;
        mm_heard.heard = ^(WKScriptMessage* message) {
            if (guard->load()) me->mm_sound_message(message);
        };
    }
    WKUserScript* watch = [[WKUserScript alloc] initWithSource:mm_ns(playing::sound_watch_script("perowSound"))
                                                 injectionTime:WKUserScriptInjectionTimeAtDocumentEnd
                                              forMainFrameOnly:NO
                                                inContentWorld:mm_world()];
    [ucc addUserScript:watch];
    [ucc addScriptMessageHandler:mm_heard contentWorld:mm_world() name:@"perowSound"];
}

// A new document in a tab: nothing fills it any more, its sound is unknown and the box lets it go.
void mm_document_left(WKWebView* wv) {
    [mm_filled removeObject:wv];
    if (wv && wv == mm_corner_view) mm_corner_drop();
    mm_forget(wv);
}

// The view of a tab is about to go (tab closed or its view replaced): no script for it any more.
void mm_tab_closing(WKWebView* wv) {
    if (!wv) return;
    [mm_filled removeObject:wv];
    [mm_seen removeObjectForKey:wv];
    if (wv == mm_corner_view) {
        NSView* box = mm_box;
        mm_corner_clear();
        if (wv.superview != box.subviews.firstObject) [wv closeAllMediaPresentationsWithCompletionHandler:^{}];
        [wv removeFromSuperview];
        [box removeFromSuperview];
    }
    mm_forget(wv);
}

// The selected tab may have changed. Looked at after the switch: only then are the tab list and selection complete.
void mm_tab_shown() {
    auto guard = alive;
    Impl* me = this;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (guard->load()) me->mm_after_switch();
    });
}
void mm_after_switch() {
    mm_corner_check();
    WKWebView* wv = active_view();
    WKWebView* prev = mm_front;
    if (wv == prev) return;
    mm_front = wv;
    if (wv) [mm_seen setObject:@(++mm_seq) forKey:wv];
    // The box's video was in full screen and another tab was chosen with the keyboard: the page leaves full screen.
    if (mm_corner_view && mm_corner_view.superview != mm_holder) mm_eval(mm_corner_view, video_tools::leave_full_screen_script());
    if (prev) mm_left_behind(prev);
}

// ==================== VIDEO TOOLS ====================
// Puts a video that fills its tab back. True when there was one.
bool mm_leave(WKWebView* wv) {
    if (!wv || ![mm_filled containsObject:wv]) return false;
    [mm_filled removeObject:wv];
    mm_eval(wv, video_tools::unfill_script());
    return true;
}

// The video actions of keybinds.hpp.
void mm_video(const std::string& action) {
    if (action == "video_corner") {
        if (mm_corner_view && mm_select) mm_select(mm_corner_view);
        else mm_to_corner(active_view(), true);
        return;
    }
    WKWebView* wv = active_view();
    if (!wv) return;
    if (!mm_scripted(wv)) { mm_say(video_tools::result_text("none")); return; }
    if (action == "video_frame") { mm_save_frame(wv); return; }
    Impl* me = this;
    mm_eval(wv, action == "video_fill" ? video_tools::fill_script() : video_tools::repeat_script(),
            [me](WKWebView* v, const std::string& code) {
                if (code == "filled") [me->mm_filled addObject:v];
                else if (code == "unfilled") [me->mm_filled removeObject:v];
                me->mm_say(video_tools::result_text(code));
            });
}

// ==================== THE PICTURE ====================
fs::path mm_picture_path(const std::string& url) const {
    std::tm when{};
    platform::local_time_safe(std::time(nullptr), when);
    return port::unique_download_path(config.download_folder(platform::downloads_dir()), port::screenshot_file_name(url, when));
}

void mm_save_frame(WKWebView* wv) {
    Impl* me = this;
    const std::string url = mm_url(wv);
    mm_eval(wv, video_tools::frame_script(), [me, url](WKWebView* v, const std::string& code) {
        video_tools::Rect rect;
        int view_width = 0;
        if (code.rfind("png:", 0) == 0) {
            const std::string bytes = video_tools::decode_png(code.substr(4));
            bool saved = false;
            fs::path dest;
            if (!bytes.empty()) {
                dest = me->mm_picture_path(url);
                std::ofstream out(dest, std::ios::binary);
                out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                out.close();
                saved = !out.fail();
            }
            me->mm_say(saved ? "Picture saved: " + dest.filename().string() : std::string("The picture could not be saved."));
        } else if (video_tools::parse_screen(code, rect, view_width)) {
            me->mm_save_from_view(v, rect, view_width, url);
        } else {
            me->mm_say(video_tools::result_text(code));
        }
    });
}

// The picture as the page shows it, for a video the site does not let a script read.
void mm_save_from_view(WKWebView* wv, const video_tools::Rect& rect, int view_width, const std::string& url) {
    const std::string failed = "The picture could not be saved.";
    const NSSize shown = wv.bounds.size;
    // Points of the view per page pixel (page zoom).
    const video_tools::Rect cut = video_tools::crop(rect, shown.width / view_width, static_cast<int>(shown.width),
                                                    static_cast<int>(shown.height));
    if (cut.w <= 0 || cut.h <= 0) { mm_say(failed); return; }
    WKSnapshotConfiguration* conf = [[WKSnapshotConfiguration alloc] init];
    conf.rect = CGRectMake(cut.x, cut.y, cut.w, cut.h);
    auto guard = alive;
    Impl* me = this;
    const std::string page = url;  // the block's own copy, not the caller's reference
    [wv takeSnapshotWithConfiguration:conf completionHandler:^(NSImage* image, NSError* error) {
        if (!guard->load()) return;
        NSData* tiff = error ? nil : image.TIFFRepresentation;
        NSBitmapImageRep* rep = tiff ? [[NSBitmapImageRep alloc] initWithData:tiff] : nil;
        NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        const fs::path dest = me->mm_picture_path(page);
        if (png && [png writeToFile:mm_ns(dest.string()) atomically:YES])
            me->mm_say("Picture saved in the size shown on the page: " + dest.filename().string());
        else
            me->mm_say(failed);
    }];
}

// ==================== KEYS ====================
// handleKey: the keys of the open list, and Escape for a video that fills the tab. True when the key was used.
bool mm_key(NSEvent* event) {
    if (event.type != NSEventTypeKeyDown) return false;
    const NSEventModifierFlags f = event.modifierFlags;
    if (f & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption)) return false;
    if (mm_list_open()) return mm_list_key(event.keyCode, (f & NSEventModifierFlagShift) != 0);
    if (event.keyCode != 53 || !kb_recording.empty() || event.window != window || window.attachedSheet) return false;
    return mm_leave(active_view());
}

// ==================== WHAT THE TABS PLAY ====================
MmPlayed* mm_played(WKWebView* wv, bool make = false) {
    for (MmPlayed& p : mm_tabs)
        if (p.view == wv) return &p;
    if (!make) return nullptr;
    mm_tabs.push_back(MmPlayed{});
    mm_tabs.back().view = wv;
    return &mm_tabs.back();
}

void mm_sound_message(WKScriptMessage* message) {
    WKWebView* wv = message.webView;
    if (!wv || index_of(wv) >= tabs.size() || ![message.body isKindOfClass:[NSString class]]) return;
    const std::string body = ((NSString*)message.body).UTF8String ?: "";
    MmPlayed* p = mm_played(wv, body.size() >= 2 && body.compare(body.size() - 2, 2, ":1") == 0);
    if (!p) return;
    const bool was = p->sound.audible();
    if (p->sound.note(body) && was != p->sound.audible()) mm_sound_changed(wv);
}

void mm_sound_changed(WKWebView* wv) {
    MmPlayed* p = mm_played(wv);
    if (!p) return;
    playing::sound_changed(p->since, p->sound.audible(), mm_now());
    if (p->sound.audible()) p->refused = false;
    mm_wake();
    mm_read(wv);
    mm_update();
}

bool mm_audible(WKWebView* wv) {
    const MmPlayed* p = mm_played(wv);
    return p && p->sound.audible();
}

// A frame that was removed from its page may never have said that it went silent: the engine knows whether anything plays.
// Asked only when the page's own script does not see the sound.
void mm_check_engine(WKWebView* wv) {
    const MmPlayed* now = mm_played(wv);
    if (!now || !now->sound.audible() || (now->info.ok && !now->info.paused)) return;
    auto guard = alive;
    Impl* me = this;
    WKWebView* __weak weak = wv;
    [wv requestMediaPlaybackStateWithCompletionHandler:^(WKMediaPlaybackState state) {
        WKWebView* v = weak;
        if (!guard->load() || !v || state == WKMediaPlaybackStatePlaying) return;
        MmPlayed* p = me->mm_played(v);
        if (!p || !p->sound.audible()) return;
        p->sound.heard.clear();
        me->mm_sound_changed(v);
    }];
}

// The pages are asked only while something can change: sound, an open list, a video in the corner, a row on its way out.
void mm_wake() {
    if (mm_ticking) return;
    mm_ticking = true;
    mm_ticks = 0;
    mm_tick_later();
}
void mm_tick_later() {
    auto guard = alive;
    Impl* me = this;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(500 * NSEC_PER_MSEC)), dispatch_get_main_queue(), ^{
        if (guard->load()) me->mm_tick();
    });
}
void mm_tick() {
    const bool read = ++mm_ticks % 2 == 0;  // the pages are asked once a second
    const std::int64_t now = mm_now();
    // The box's page is asked with or without a row: it may take its video back at any time.
    WKWebView* held = mm_corner_view;
    bool more = held != nil;
    if (held && read) mm_read(held);
    for (const MmPlayed& p : mm_tabs) {
        WKWebView* wv = p.view;
        if (!wv || wv == held || !playing::ask_again(p.since, p.info, now, mm_list_open())) continue;
        more = true;
        if (read) { mm_check_engine(wv); mm_read(wv); }
    }
    mm_update();
    if (more) mm_tick_later();
    else mm_ticking = false;
}

void mm_read(WKWebView* wv) {
    if (!mm_scripted(wv)) return;
    Impl* me = this;
    mm_eval(wv, playing::info_script(), [me](WKWebView* v, const std::string& json) {
        const playing::Info info = playing::parse_info(json);
        // The page took its video back without a load (pushState, a new video element): an ordinary tab again.
        if (info.unfilled && v == me->mm_corner_view) me->mm_corner_drop();
        if (MmPlayed* p = me->mm_played(v)) {
            p->info = info;
            if (info.ok && !info.paused) p->refused = false;
        }
        me->mm_update();
    });
}

// A new document, or the tab is closed: what was known about its sound is gone.
void mm_forget(WKWebView* wv) {
    std::erase_if(mm_tabs, [wv](const MmPlayed& p) { return p.view == wv; });
    auto guard = alive;
    Impl* me = this;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (guard->load()) me->mm_update();
    });
}

// The name of the piece with its artist when the website gives one, else the name of the tab. From the page: cut short.
static std::string mm_title(WKWebView* wv, const playing::Info& info) {
    if (!info.title.empty()) return info.artist.empty() ? info.title : info.title + " \xE2\x80\x94 " + info.artist;
    return wv.title.length ? std::string(wv.title.UTF8String ?: "") : mm_url(wv);
}

std::vector<MmRow> mm_rows() {
    std::vector<MmRow> rows;
    const std::int64_t now = mm_now();
    for (WKWebView* wv : tabs) {
        const MmPlayed* p = mm_played(wv);
        if (!p || !playing::listed(p->since, p->info, now)) continue;
        const bool scripted = mm_scripted(wv);
        MmRow row;
        row.view = wv;
        row.title = playing::clean_text(mm_title(wv, p->info));
        row.site = playing::clean_text(PrivacyManager::extract_site_host(mm_url(wv)));
        row.muted = [muted_views containsObject:wv];
        row.can_pause = scripted && !p->info.foreign;
        row.paused = row.can_pause && p->info.ok ? p->info.paused || p->info.ended : !p->sound.audible();
        row.in_corner = wv == mm_corner_view;
        row.video = row.in_corner || (scripted && p->info.video && !p->info.foreign && wv != split_view);
        if (row.can_pause && p->refused) row.note = "Press Play on the page itself.";
        row.note = playing::row_note(row.can_pause, row.note);
        rows.push_back(std::move(row));
    }
    return rows;
}

void mm_update() {
    const std::int64_t now = mm_now();
    std::erase_if(mm_tabs, [now](MmPlayed& p) { return !p.view || playing::settle(p.since, p.info, now); });
    const bool wanted = !mm_rows().empty();
    if (wanted != mm_wanted) {
        mm_wanted = wanted;
        update_toolbar_state();
    }
    mm_list_refresh();
}

void mm_play_pause(WKWebView* wv) {
    MmPlayed* p = mm_scripted(wv) ? mm_played(wv) : nullptr;
    if (!p) return;
    const bool play = p->info.ok ? p->info.paused || p->info.ended : !p->sound.audible();
    p->refused = false;
    mm_eval(wv, playing::play_script(play));
    // A website may refuse or undo it: the state read back after half a second decides.
    auto guard = alive;
    Impl* me = this;
    WKWebView* __weak weak = wv;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(500 * NSEC_PER_MSEC)), dispatch_get_main_queue(), ^{
        WKWebView* v = weak;
        if (!guard->load() || !v || me->index_of(v) >= me->tabs.size()) return;
        me->mm_eval(v, playing::info_script(), [me, play](WKWebView* x, const std::string& json) {
            MmPlayed* known = me->mm_played(x);
            if (!known) return;
            known->info = playing::parse_info(json);
            known->refused = play && known->info.paused;
            me->mm_update();
        });
    });
}

// ==================== THE TOOLBAR BUTTON ====================
bool mac_playing_visible() const { return mm_wanted; }

// Opens or closes the list. It hangs under `anchor`, else under the button that was just clicked, else the address bar.
void mac_playing_clicked(NSView* anchor = nil) {
    if (mm_list_open()) { mm_list_close(); return; }
    if (mm_now() - mm_list_closed_at < 250) return;  // the click on the button that just closed it
    mm_shown = mm_rows();
    if (mm_shown.empty()) return;
    NSEvent* click = NSApp.currentEvent;
    if (!anchor && click.window == window && (click.type == NSEventTypeLeftMouseUp || click.type == NSEventTypeLeftMouseDown)) {
        NSView* hit = [window.contentView hitTest:click.locationInWindow];
        if ([hit isKindOfClass:[NSButton class]]) anchor = hit;
    }
    if (!anchor) anchor = url_box ? url_box : url_field;
    if (!anchor || !anchor.window) return;
    if (!mm_pop) {
        mm_pop = [[NSPopover alloc] init];
        mm_pop.behavior = NSPopoverBehaviorTransient;  // a click outside closes it
        mm_pop_delegate = [[HoreyeusMediaPopDelegate alloc] init];
        auto guard = alive;
        Impl* me = this;
        mm_pop_delegate.closed = ^{
            if (guard->load()) me->mm_list_closed_at = mm_now();
        };
        mm_pop.delegate = mm_pop_delegate;
        mm_list = [[HoreyeusMediaRows alloc] initWithFrame:NSMakeRect(0, 0, 370, 100)];
        NSViewController* vc = [[NSViewController alloc] init];
        vc.view = mm_list;
        mm_pop.contentViewController = vc;
    }
    mm_pop.appearance = window.appearance;
    mm_row = mm_col = 0;
    mm_list_build();
    [mm_pop showRelativeToRect:anchor.bounds ofView:anchor preferredEdge:anchor.isFlipped ? NSRectEdgeMaxY : NSRectEdgeMinY];
    [mm_list.window makeKeyWindow];
    for (const MmPlayed& p : mm_tabs) mm_read(p.view);  // the rows may be old: ask the pages
    mm_wake();
}

// ==================== THE LIST ====================
bool mm_list_open() const { return mm_pop && mm_pop.shown; }

void mm_list_close() {
    if (mm_list_open()) [mm_pop performClose:nil];
}

// Columns of a row: 0 title, 1 play, 2 mute, 3 the corner.
bool mm_has_stop(int row, int col) const {
    if (row < 0 || row >= static_cast<int>(mm_shown.size()) || col < 0 || col > 3) return false;
    const MmRow& r = mm_shown[static_cast<size_t>(row)];
    return col == 1 ? r.can_pause : col == 3 ? r.video : true;
}

static NSTextField* mm_label(const std::string& text, NSFont* font, NSColor* colour, NSRect frame) {
    NSTextField* l = [NSTextField labelWithString:mm_ns(text)];
    l.font = font;
    l.textColor = colour;
    l.lineBreakMode = NSLineBreakByTruncatingTail;
    l.translatesAutoresizingMaskIntoConstraints = YES;  // placed by frame
    l.frame = frame;
    return l;
}

// A borderless button that runs `block`; `name` is what a screen reader says. `targets` keeps the block's holder.
static NSButton* mm_button(NSImage* image, const std::string& title, const std::string& tip, const std::string& name,
                           NSRect frame, NSMutableArray* targets, void (^block)(void)) {
    HoreyeusP2Block* target = [[HoreyeusP2Block alloc] init];
    target.block = block;
    [targets addObject:target];
    NSButton* b = [NSButton buttonWithTitle:mm_ns(title) target:target action:@selector(fire:)];
    b.bordered = NO;
    b.refusesFirstResponder = YES;
    if (image) {
        b.image = image;
        b.imagePosition = title.empty() ? NSImageOnly : NSImageLeft;
    }
    if (!tip.empty()) b.toolTip = mm_ns(tip);
    b.accessibilityLabel = mm_ns(name);
    b.translatesAutoresizingMaskIntoConstraints = YES;  // placed by frame
    b.frame = frame;
    return b;
}

// The block that presses a stop of the list, after the button's own action has returned.
void (^mm_press_block(int row, int col))(void) {
    auto guard = alive;
    Impl* me = this;
    return ^{
        dispatch_async(dispatch_get_main_queue(), ^{
            if (guard->load() && me->mm_list_open()) me->mm_press(row, col);
        });
    };
}

void mm_list_build() {
    for (NSView* v in [mm_list.subviews copy]) [v removeFromSuperview];
    mm_cells.clear();
    mm_list_targets = [NSMutableArray array];
    const ThemePalette p = config.palette();
    NSColor* fg = hy_color(p.fg);
    NSColor* muted = hy_color(p.muted);
    const CGFloat w = 370, side = 34, gap = 6, left = 5, right = w - 5, line = 44;
    const CGFloat round = std::min(corners::native_radius(config.corner_style, 34, reskin_control_radius(config)), 17);
    mm_list.wantsLayer = YES;
    mm_list.layer.backgroundColor = hy_color(p.panel).CGColor;

    NSView* rows = [[HoreyeusMediaRows alloc] initWithFrame:NSZeroRect];
    auto cell = [&](int row, int col, NSRect frame) {
        NSView* c = [[NSView alloc] initWithFrame:frame];
        c.wantsLayer = YES;
        c.layer.cornerRadius = round;
        c.layer.borderColor = hy_color(p.accent).CGColor;
        [rows addSubview:c];
        mm_cells[row * 4 + col] = c;
    };
    CGFloat y = 0;
    for (size_t i = 0; i < mm_shown.size(); ++i) {
        const MmRow& row = mm_shown[i];
        const int n = static_cast<int>(i);
        const CGFloat top = y + (line - side) / 2;
        const NSRect mute = NSMakeRect(right - side, top, side, side);
        const NSRect play = NSMakeRect(right - 2 * side - gap, top, side, side);
        const NSRect title = NSMakeRect(left, y, right - 2 * side - 2 * gap - left, line);
        cell(n, 0, title);
        cell(n, 1, play);
        cell(n, 2, mute);
        NSImage* note_img = hy_symbol(@"music.note", @"", 14);
        if (note_img) {
            NSImageView* icon = [NSImageView imageViewWithImage:note_img];
            icon.contentTintColor = fg;
            icon.translatesAutoresizingMaskIntoConstraints = YES;
            icon.frame = NSMakeRect(left + 8, y + 12, 22, 20);
            [rows addSubview:icon];
        }
        const CGFloat x = left + 38, tw = NSMaxX(title) - x - 6;
        [rows addSubview:mm_label(row.title, hy_ui_font(13), fg, NSMakeRect(x, y + 5, tw, 18))];
        [rows addSubview:mm_label(row.site, hy_ui_font(11), muted, NSMakeRect(x, y + 23, tw, 16))];
        // Over the two labels: the whole title area is the button that goes to the tab.
        [rows addSubview:mm_button(nil, "", row.title + "\n" + row.site, playing::named(row.title, row.site), title,
                                   mm_list_targets, mm_press_block(n, 0))];

        const std::string play_words = ui_i18n::say(playing::play_label(row.paused));
        NSButton* pb = mm_button(hy_symbol(row.paused ? @"play.fill" : @"pause.fill", mm_ns(play_words), 14), "", play_words,
                                 playing::named(play_words, row.title), play, mm_list_targets, mm_press_block(n, 1));
        pb.enabled = row.can_pause;
        pb.contentTintColor = fg;
        [rows addSubview:pb];
        const std::string mute_words = ui_i18n::say(playing::mute_label(row.muted));
        NSButton* mb = mm_button(hy_symbol(row.muted ? @"speaker.slash.fill" : @"speaker.wave.2.fill", mm_ns(mute_words), 14), "",
                                 mute_words, playing::named(mute_words, row.title), mute, mm_list_targets, mm_press_block(n, 2));
        mb.contentTintColor = fg;
        [rows addSubview:mb];
        y += line;
        if (!row.note.empty()) {
            NSTextField* note = [NSTextField wrappingLabelWithString:mm_say_ns(row.note)];
            note.font = hy_ui_font(11);
            note.textColor = muted;
            note.preferredMaxLayoutWidth = right - 5 - 43;
            note.translatesAutoresizingMaskIntoConstraints = YES;
            const CGFloat h = std::ceil(note.fittingSize.height);
            note.frame = NSMakeRect(43, y, right - 5 - 43, h);
            [rows addSubview:note];
            y += h + 4;
        }
        if (row.video) {
            const std::string words = ui_i18n::say(playing::corner_label(row.in_corner));
            NSButton* cb = mm_button(nil, words, "", words, NSZeroRect, mm_list_targets, mm_press_block(n, 3));
            cb.font = hy_ui_font(13);
            cb.contentTintColor = fg;
            [cb sizeToFit];
            const NSRect at = NSMakeRect(43, y + 1, std::min<CGFloat>(cb.frame.size.width + 24, right - 43), 30);
            NSView* edge = [[NSView alloc] initWithFrame:at];
            edge.wantsLayer = YES;
            edge.layer.cornerRadius = round;
            edge.layer.borderWidth = 1;
            edge.layer.borderColor = hy_color(p.border).CGColor;
            [rows addSubview:edge];
            cell(n, 3, at);
            cb.frame = at;
            [rows addSubview:cb];
            y += 34;
        }
        y += 4;
    }
    const CGFloat content = y + 4, head = 32;
    // It scrolls from 400 points of rows on, or earlier in a low window.
    const CGFloat most = std::clamp<CGFloat>(window.frame.size.height - 160, 100, 400);
    const CGFloat visible = std::min(content, most);
    rows.frame = NSMakeRect(0, 0, w, content);
    NSScrollView* scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, head, w, visible)];
    scroll.drawsBackground = NO;
    scroll.hasVerticalScroller = content > visible;
    scroll.documentView = rows;
    [mm_list addSubview:scroll];
    [mm_list addSubview:mm_label(ui_i18n::say("What is playing"), hy_ui_font(12), muted, NSMakeRect(17, 8, w - 25, 18))];
    mm_list.frame = NSMakeRect(0, 0, w, head + visible);
    mm_pop.contentSize = NSMakeSize(w, head + visible);
    mm_highlight();
}

void mm_highlight() {
    for (const auto& [at, view] : mm_cells) {
        const bool focused = at == mm_row * 4 + mm_col;
        view.layer.borderWidth = focused ? 1 : 0;
        if (focused) [view scrollRectToVisible:view.bounds];  // the keyboard scrolls the list with it
    }
}

void mm_list_refresh() {
    if (!mm_list_open()) return;
    std::vector<MmRow> rows = mm_rows();
    if (rows.empty()) { mm_list_close(); return; }
    const bool same = std::equal(rows.begin(), rows.end(), mm_shown.begin(), mm_shown.end(), [](const MmRow& a, const MmRow& b) {
        return a.view == b.view && a.title == b.title && a.site == b.site && a.note == b.note && a.paused == b.paused &&
               a.muted == b.muted && a.can_pause == b.can_pause && a.video == b.video && a.in_corner == b.in_corner;
    });
    if (same) return;
    // The same row as before; one that went gives the keyboard to the row now in its place.
    WKWebView* was = mm_row >= 0 && mm_row < static_cast<int>(mm_shown.size()) ? mm_shown[static_cast<size_t>(mm_row)].view : nil;
    mm_shown = std::move(rows);
    mm_row = std::min(mm_row, static_cast<int>(mm_shown.size()) - 1);
    for (size_t i = 0; i < mm_shown.size(); ++i)
        if (mm_shown[i].view == was) mm_row = static_cast<int>(i);
    if (!mm_has_stop(mm_row, mm_col)) mm_col = 0;
    mm_list_build();
}

void mm_press(int row, int col) {
    if (!mm_has_stop(row, col)) return;
    const MmRow r = mm_shown[static_cast<size_t>(row)];  // a copy: the calls below may build the list again
    WKWebView* wv = r.view;
    if (!wv || index_of(wv) >= tabs.size()) return;
    if (col == 0 || (col == 3 && r.in_corner)) {
        mm_list_close();
        if (mm_select) mm_select(wv);
        return;
    }
    if (col == 1) mm_play_pause(wv);
    else if (col == 2) toggle_mute_of(wv);
    else mm_to_corner(wv, true);
    mm_update();
}

// Up and Down go from row to row, Left and Right within one, Tab through everything; Return and Space press.
bool mm_list_key(unsigned short key, bool shift) {
    const int rows = static_cast<int>(mm_shown.size());
    if (key == 53) { mm_list_close(); return true; }
    if (key == 36 || key == 76 || key == 49) {
        mm_press_block(mm_row, mm_col)();
        return true;
    }
    if (key == 126 || key == 125) {
        const int to = mm_row + (key == 126 ? -1 : 1);
        if (to >= 0 && to < rows) mm_row = to;
        if (!mm_has_stop(mm_row, mm_col)) mm_col = 0;
    } else if (key == 123 || key == 124) {
        const int step = key == 123 ? -1 : 1;
        for (int c = mm_col + step; c >= 0 && c <= 3; c += step)
            if (mm_has_stop(mm_row, c)) { mm_col = c; break; }
    } else if (key == 48) {
        const int step = shift ? -1 : 1, all = rows * 4;
        for (int i = 1; i <= all; ++i) {
            const int at = ((mm_row * 4 + mm_col + step * i) % all + all) % all;
            if (mm_has_stop(at / 4, at % 4)) { mm_row = at / 4; mm_col = at % 4; break; }
        }
    } else {
        return false;
    }
    mm_highlight();
    return true;
}

// ==================== LEAVING A TAB ====================
void mm_left_behind(WKWebView* wv) {
    Impl* me = this;
    auto still_left = [me](WKWebView* v) {
        return me->index_of(v) < me->tabs.size() && v != me->active_view() && v != me->split_view && v != me->mm_corner_view &&
               me->mm_scripted(v) && me->mm_audible(v);
    };
    if (!still_left(wv) || (mm_offered && !config.video_corner)) return;
    mm_eval(wv, playing::info_script(), [me, still_left](WKWebView* v, const std::string& json) {
        const playing::Info info = playing::parse_info(json);
        if (!info.ok || !info.video || info.paused || info.ended || info.foreign || !still_left(v)) return;
        if (me->config.video_corner) { me->mm_to_corner(v, false); return; }
        if (me->mm_offered || !me->mm_room().w) return;
        me->mm_offered = true;
        auto guard = me->alive;
        WKWebView* __weak weak = v;
        me->show_toast_action(ui_i18n::say("The video keeps playing."), ui_i18n::say("Show in the corner"), [me, guard, weak]() {
            WKWebView* t = weak;
            if (guard->load() && t) me->mm_to_corner(t, true);
        }, 7000);
    });
}

// ==================== THE BOX IN THE CORNER ====================
// The picture of a box in this window; 0 x 0 when the page area is too small.
playing::Size mm_room() const {
    if (!window || !pages_view) return {};
    return playing::box_size(static_cast<int>(pages_view.bounds.size.width), static_cast<int>(pages_view.bounds.size.height),
                             static_cast<int>(window.contentView.bounds.size.width));
}

void mm_to_corner(WKWebView* wv, bool say_why) {
    if (!wv || index_of(wv) >= tabs.size() || wv == split_view || wv == mm_corner_view) return;
    if (!mm_scripted(wv)) {
        if (say_why) mm_say("There is no video on this page.");
        return;
    }
    if (!mm_room().w) {
        if (say_why) mm_say("The window is too small for that.");
        return;
    }
    mm_leave(wv);  // a video that fills the tab is put back first
    Impl* me = this;
    mm_eval(wv, video_tools::fill_script(), [me, say_why](WKWebView* v, const std::string& code) {
        if (code != "filled") {
            if (say_why) me->mm_say(video_tools::result_text(code));
            return;
        }
        [me->mm_filled addObject:v];
        if (v == me->split_view || v == me->mm_corner_view) { me->mm_leave(v); return; }
        if (v == me->active_view()) {  // the corner is for watching beside another tab: show the one used before
            if (!say_why) { me->mm_leave(v); return; }  // by itself: the user is back already and stays
            WKWebView* other = nil;
            for (WKWebView* o : me->tabs)
                if (o != v && o != me->split_view && o != me->mm_corner_view &&
                    (!other || [me->mm_seen objectForKey:o].unsignedLongLongValue > [me->mm_seen objectForKey:other].unsignedLongLongValue))
                    other = o;
            if (other && me->mm_select) me->mm_select(other);
            else if (me->mm_run) me->mm_run("new_tab");
            if (me->active_view() == v) { me->mm_leave(v); return; }
        }
        if (!me->mm_corner_open(v)) me->mm_leave(v);
    });
}

// A filled tab's view goes into a new box. A second video replaces the first.
bool mm_corner_open(WKWebView* wv) {
    const playing::Size size = mm_room();
    const size_t i = index_of(wv);
    if (!size.w || !root_view || i >= tabs.size()) return false;
    mm_corner_close();
    NSTabViewItem* item = [tab_view tabViewItemAtIndex:static_cast<NSInteger>(i)];
    if (item.view != wv) return false;
    item.view = [[NSView alloc] initWithFrame:NSZeroRect];  // the tab's own slot holds an empty view meanwhile
    [wv removeFromSuperview];

    const ThemePalette p = config.palette();
    const CGFloat line = 32, side = 28, bw = size.w + 2, bh = size.h + line + 2;
    NSView* box = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, bw, bh)];
    box.wantsLayer = YES;
    box.layer.backgroundColor = hy_color(p.bar).CGColor;
    box.layer.borderColor = hy_color(p.strong).CGColor;
    box.layer.borderWidth = 1;
    box.layer.cornerRadius = std::min(corners::native_radius(config.corner_style, 36, reskin_control_radius(config)), 12);
    box.layer.masksToBounds = YES;
    NSView* holder = [[NSView alloc] initWithFrame:NSMakeRect(1, 1, size.w, size.h)];
    [box addSubview:holder];  // the first subview (mm_tab_closing relies on it)
    wv.translatesAutoresizingMaskIntoConstraints = YES;
    wv.frame = holder.bounds;
    wv.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [holder addSubview:wv];

    mm_corner_view = wv;
    mm_box = box;
    mm_holder = holder;
    mm_box_targets = [NSMutableArray array];
    auto guard = alive;
    Impl* me = this;
    const CGFloat by = size.h + 1 + (line - side) / 2;
    const std::string close_name = ui_i18n::say("Close the video in the corner");
    NSButton* close = mm_button(hy_symbol(@"xmark", mm_ns(close_name), 13), "", ui_i18n::say("Close"), close_name,
                                NSMakeRect(bw - 3 - side, by, side, side), mm_box_targets, ^{
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!guard->load() || !me->mm_corner_view) return;
            me->mm_eval(me->mm_corner_view, playing::play_script(false));
            me->mm_corner_close();
        });
    });
    const std::string other_name = ui_i18n::say("Move to the other side");
    mm_other_btn = mm_button(nil, "", other_name, other_name, NSMakeRect(bw - 7 - 2 * side, by, side, side), mm_box_targets, ^{
        if (!guard->load()) return;
        me->mm_left = !me->mm_left;
        me->mm_corner_place();
    });
    const std::string back_name = ui_i18n::say(playing::corner_label(true));
    NSButton* back = mm_button(nil, back_name, "", back_name, NSZeroRect, mm_box_targets, ^{
        dispatch_async(dispatch_get_main_queue(), ^{
            // Selecting the tab puts the view back.
            if (guard->load() && me->mm_corner_view && me->mm_select) me->mm_select(me->mm_corner_view);
        });
    });
    back.font = hy_ui_font(11);
    mm_close_btn = close;
    mm_back_btn = back;
    mm_corner_words();
    for (NSButton* b : {back, mm_other_btn, close}) {
        b.contentTintColor = hy_color(p.fg);
        [box addSubview:b];
    }
    const MmPlayed* known = mm_played(wv);
    const std::string words = playing::clean_text(mm_title(wv, known ? known->info : playing::Info{}));
    NSTextField* title = mm_label(words, hy_ui_font(12), hy_color(p.fg),
                                  NSMakeRect(12, size.h + 8, std::max<CGFloat>(0, NSMinX(back.frame) - 18), 17));
    title.toolTip = mm_ns(words);
    [box addSubview:title];

    mm_eval(wv, video_tools::box_script());  // the video's own full screen button may work from here
    mm_eval(wv, video_tools::hide_bars_script());
    box.translatesAutoresizingMaskIntoConstraints = NO;
    [root_view addSubview:box];
    mm_box_lead = [box.leadingAnchor constraintEqualToAnchor:pages_view.leadingAnchor constant:16];
    mm_box_trail = [box.trailingAnchor constraintEqualToAnchor:pages_view.trailingAnchor constant:-16];
    mm_box_bottom = [box.bottomAnchor constraintEqualToAnchor:pages_view.bottomAnchor constant:-16];
    [NSLayoutConstraint activateConstraints:@[[box.widthAnchor constraintEqualToConstant:bw],
                                              [box.heightAnchor constraintEqualToConstant:bh], mm_box_bottom]];
    mm_corner_place();
    // The keyboard stays in the page in front; a new tab keeps its address bar.
    if (![window.firstResponder isKindOfClass:[NSText class]]) [window makeFirstResponder:active_view()];
    mm_wake();
    mm_update();
    return true;
}

// The words of the corner box's buttons; "back to the tab" is as wide as its words in the language.
void mm_corner_words() {
    if (!mm_close_btn || !mm_back_btn || !mm_other_btn) return;
    const std::string close_name = ui_i18n::say("Close the video in the corner");
    const std::string other_name = ui_i18n::say("Move to the other side");
    const std::string back_name = ui_i18n::say(playing::corner_label(true));
    mm_close_btn.toolTip = mm_ns(ui_i18n::say("Close"));
    mm_close_btn.accessibilityLabel = mm_ns(close_name);
    mm_other_btn.toolTip = mm_ns(other_name);
    mm_other_btn.accessibilityLabel = mm_ns(other_name);
    mm_back_btn.title = mm_ns(back_name);
    mm_back_btn.accessibilityLabel = mm_ns(back_name);
    [mm_back_btn sizeToFit];
    const NSRect close = mm_close_btn.frame;
    const CGFloat side = close.size.height, back_w = mm_back_btn.frame.size.width + 12;
    mm_back_btn.frame = NSMakeRect(NSMinX(mm_other_btn.frame) - 4 - back_w, close.origin.y, back_w, side);
}

// At the lower right or left of the page area. At the left the address of a hovered link shows below.
void mm_corner_place() {
    if (!mm_box) return;
    mm_box_lead.active = NO;
    mm_box_trail.active = NO;
    (mm_left ? mm_box_lead : mm_box_trail).active = YES;
    mm_box_bottom.constant = mm_left ? -48 : -16;
    mm_other_btn.image = hy_symbol(mm_left ? @"arrow.right" : @"arrow.left", mm_say_ns("Move to the other side"), 13);
}

void mm_corner_clear() {
    mm_corner_view = nil;
    mm_box = nil;
    mm_holder = nil;
    mm_other_btn = nil;
    mm_close_btn = nil;
    mm_back_btn = nil;
    mm_box_lead = nil;
    mm_box_trail = nil;
    mm_box_bottom = nil;
    mm_box_targets = nil;
}

// Takes the box down: the view goes back to its tab and the video to its place.
void mm_corner_drop() {
    WKWebView* wv = mm_corner_view;
    if (!wv) return;
    NSView* box = mm_box;
    NSView* holder = mm_holder;
    mm_corner_clear();
    mm_eval(wv, video_tools::show_bars_script());
    auto guard = alive;
    Impl* me = this;
    void (^restore)(void) = ^{
        if (guard->load() && me->mm_corner_view != wv) {
            const size_t i = me->index_of(wv);
            if (i < me->tabs.size() && me->split_view != wv) {
                [wv removeFromSuperview];
                [me->tab_view tabViewItemAtIndex:static_cast<NSInteger>(i)].view = wv;
                me->mm_leave(wv);
                // Selected while it was held, the tab was not told that it is shown (zoom, bookmarks bar, wake-up).
                if (me->active_view() == wv && me->wake_view) me->wake_view(wv);
            }
        }
        [box removeFromSuperview];
    };
    // In full screen WebKit holds the view in a window of its own: that ends before the view is moved.
    if (wv.superview != holder) {
        box.hidden = YES;
        [wv closeAllMediaPresentationsWithCompletionHandler:restore];
    } else {
        restore();
    }
}

void mm_corner_close() {
    if (!mm_corner_view) return;
    mm_corner_drop();
    mm_update();
}

// A held tab that is shown as a tab again (selected, or the other side of a split) gets its view back.
void mm_corner_check() {
    WKWebView* held = mm_corner_view;
    if (held && (index_of(held) >= tabs.size() || held == active_view() || held == split_view)) mm_corner_close();
}
