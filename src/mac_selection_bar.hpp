#pragma once
// The bar at the selected text on macOS (by roman a. s. arco): copy, search, highlight, link, sums and measures, "Not on
// this website". What is read and which buttons there are comes from selection_bar.hpp. It opens after a real button
// release on a page (or by the action), never on the page's word: see the watcher in mac_page_tools.hpp. The window takes
// no keyboard; opened with the keyboard its keys come through the browser's key monitor. Included by mac_page_tools.hpp.

static constexpr int kSbDelayMs = 150, kSbAwayMs = 8000;
static constexpr CGFloat kSbHeight = 36, kSbPad = 4;

static selection_bar::Place sb_place(Impl* impl, WKWebView* wv) {
    selection_bar::Place place;
    place.url = web_address(impl, wv);
    place.goudp_tab = is_tab(impl, wv) && !scriptable(impl, wv);
    place.full_screen = (impl->window.styleMask & NSWindowStyleMaskFullScreen) != 0;
    place.is_private = is_private(impl, wv);
    return place;
}

static void sb_close(HoreyeusBaseMacController* c) {
    if (!c.impl->page_tools) return;
    SelectionBar& sb = state_of(c.impl).bar;
    ++sb.serial;
    ++sb.timer;
    sb.keyboard = sb.more = false;
    sb.focus = -1;
    sb.view = nil;
    sb.drawn = nil;
    sb.items.clear();
    if (!sb.panel) return;
    NSPanel* panel = sb.panel;
    sb.panel = nil;
    [c.impl->window removeChildWindow:panel];
    [panel orderOut:nil];
}

// It closes by itself when it is left alone.
static void sb_away(HoreyeusBaseMacController* c) {
    const unsigned timer = ++state_of(c.impl).bar.timer;
    later(c, kSbAwayMs, [timer](HoreyeusBaseMacController* me) {
        if (state_of(me.impl).bar.timer == timer) sb_close(me);
    });
}

static void sb_show_focus(Impl* impl) {
    SelectionBar& sb = state_of(impl).bar;
    const ThemePalette p = impl->config.palette();
    for (NSUInteger i = 0; i < sb.drawn.count; ++i) {
        NSButton* b = sb.drawn[i];
        const bool focused = sb.keyboard && static_cast<int>(i) == sb.focus;
        paint(b, focused ? p.card : p.panel, focused ? p.accent : p.panel, corner(impl, static_cast<int>(kSbHeight - 2 * kSbPad)));
    }
}

static void sb_press(HoreyeusBaseMacController* c, size_t item);

static NSButton* sb_button(HoreyeusBaseMacController* c, const std::string& title, const std::string& tip, NSString* symbol,
                           NSFont* font) {
    const ThemePalette p = c.impl->config.palette();
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = c.impl->alive;
    const size_t item = state_of(c.impl).bar.drawn.count;
    HoreyeusPtButton* b = button("", tip, ^{
        HoreyeusBaseMacController* me = weak_c;
        // Not from inside the click itself: pressing takes the button away.
        if (me && alive->load() && me.impl) later(me, 0, [item](HoreyeusBaseMacController* x) { sb_press(x, item); });
    });
    b.translatesAutoresizingMaskIntoConstraints = YES;
    b.bordered = NO;
    NSImage* image = symbol ? hy_symbol(symbol, words(tip), 14) : nil;
    const std::string shown = title.empty() && !image ? tip : title;
    b.attributedTitle = [[NSAttributedString alloc] initWithString:p3::nss(shown)
                                                        attributes:@{NSFontAttributeName : font,
                                                                     NSForegroundColorAttributeName : hy_color(p.fg)}];
    if (image) {
        b.image = image;
        b.imagePosition = shown.empty() ? NSImageOnly : NSImageLeading;
        b.contentTintColor = hy_color(p.fg);
    }
    return b;
}

// Lays the buttons out, sizes and places the window.
static void sb_layout(HoreyeusBaseMacController* c) {
    using selection_bar::Do;
    Impl* impl = c.impl;
    SelectionBar& sb = state_of(impl).bar;
    const ThemePalette p = impl->config.palette();
    HoreyeusPtView* content = [[HoreyeusPtView alloc] initWithFrame:NSZeroRect];
    sb.drawn = [NSMutableArray array];
    sb.items.clear();
    const CGFloat h = kSbHeight - 2 * kSbPad;
    CGFloat width = 0, height = 0;
    auto add = [&](NSButton* b, int index, CGFloat x, CGFloat y, CGFloat w) {
        b.frame = NSMakeRect(x, y, w, h);
        [content addSubview:b];
        [sb.drawn addObject:b];
        sb.items.push_back(index);
    };
    if (sb.more) {
        CGFloat w = 220;  // wider when the words of the language need it
        CGFloat y = kSbPad;
        for (size_t i = 0; i < sb.buttons.size(); ++i) {
            const Do what = sb.buttons[i].what;
            if (what != Do::Never && what != Do::Off) continue;
            NSButton* b = sb_button(c, ui_i18n::say(sb.buttons[i].label), "", what == Do::Never ? @"xmark" : @"trash", hy_ui_font(13));
            w = std::max<CGFloat>(w, b.intrinsicContentSize.width + 16);
            add(b, static_cast<int>(i), kSbPad, y, w);
            y += h + 2;
        }
        for (NSButton* b in sb.drawn) b.frame = NSMakeRect(kSbPad, b.frame.origin.y, w, h);
        width = w + 2 * kSbPad;
        height = y - 2 + kSbPad;
    } else {
        CGFloat x = kSbPad;
        bool more = false;
        auto next = [&](NSButton* b, int index, bool icon) {
            const CGFloat w = icon ? 34 : b.intrinsicContentSize.width + 16;
            add(b, index, x, kSbPad, w);
            x += w + 2;
        };
        for (size_t i = 0; i < sb.buttons.size(); ++i) {
            const selection_bar::Button& spec = sb.buttons[i];
            const int at = static_cast<int>(i);
            if (spec.what == Do::Never || spec.what == Do::Off) {
                more = true;
            } else if (spec.what == Do::Result) {  // a number with its unit: not translated
                next(sb_button(c, spec.label, "Copy " + spec.label, nil, [NSFont boldSystemFontOfSize:13]), at, false);
                NSView* line = [[NSView alloc] initWithFrame:NSMakeRect(x + 2, kSbPad + 4, 1, h - 8)];
                line.wantsLayer = YES;
                line.layer.backgroundColor = hy_color(p.border).CGColor;
                [content addSubview:line];
                x += 7;
            } else if (spec.what == Do::Link) {
                next(sb_button(c, "", spec.label, @"link", hy_ui_font(13)), at, true);
            } else {
                const std::string tip = spec.what == Do::Search ? selection_bar::shown(spec.value) : std::string();
                next(sb_button(c, ui_i18n::say(spec.label), tip, nil, hy_ui_font(13)), at, false);
            }
        }
        if (more) next(sb_button(c, "", "More", @"ellipsis", hy_ui_font(13)), -1, true);
        width = x - 2 + kSbPad;
        height = kSbHeight;
    }
    content.frame = NSMakeRect(0, 0, width, height);
    paint(content, p.panel, p.border, corner(impl, static_cast<int>(kSbHeight)));
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = impl->alive;
    content.onHover = ^(BOOL inside) {
        HoreyeusBaseMacController* me = weak_c;
        if (!me || !alive->load() || !me.impl) return;
        if (inside) ++state_of(me.impl).bar.timer;  // it stays while the pointer is on it
        else if (state_of(me.impl).bar.panel) sb_away(me);
    };
    [content watchHover];

    WKWebView* wv = sb.view;
    const NSRect page = [impl->window convertRectToScreen:[wv convertRect:wv.bounds toView:nil]];
    const pt_logic::Box spot = pt_logic::bar_spot({page.origin.x, page.origin.y, page.size.width, page.size.height},
                                                  sb.at.x, sb.at.y, width, height, sb.keyboard);
    sb.panel.contentView = content;
    [sb.panel setFrame:NSMakeRect(spot.x, spot.y, spot.w, spot.h) display:YES];
    sb_show_focus(impl);
}

static void sb_show(HoreyeusBaseMacController* c, WKWebView* wv, const selection_bar::Read& read, NSPoint at, bool keyboard) {
    Impl* impl = c.impl;
    const selection_bar::Place place = sb_place(impl, wv);
    std::vector<selection_bar::Button> found = selection_bar::buttons(impl->config, place, read);
    if (found.empty() || !impl->window) return;
    sb_close(c);
    SelectionBar& sb = state_of(impl).bar;
    sb.buttons = std::move(found);
    sb.text = read.text;
    sb.site = SitePrefs::host_of(place.url);
    sb.view = wv;
    sb.at = at;
    sb.keyboard = keyboard;
    HoreyeusPtPanel* panel = [[HoreyeusPtPanel alloc]
        initWithContentRect:NSMakeRect(0, 0, 10, 10)
                  styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                    backing:NSBackingStoreBuffered
                      defer:NO];
    panel.releasedWhenClosed = NO;
    panel.opaque = NO;
    panel.backgroundColor = [NSColor clearColor];
    panel.hasShadow = YES;
    panel.hidesOnDeactivate = YES;
    sb.panel = panel;
    sb_layout(c);
    if (keyboard) {  // Copy has the focus first
        for (size_t i = 0; i < sb.items.size(); ++i)
            if (sb.items[i] >= 0 && sb.buttons[static_cast<size_t>(sb.items[i])].what == selection_bar::Do::Copy)
                sb.focus = static_cast<int>(i);
        sb_show_focus(impl);
    }
    [impl->window addChildWindow:panel ordered:NSWindowAbove];
    sb_away(c);
}

// Asks the page for its selection, then shows the bar.
static void sb_ask(HoreyeusBaseMacController* c, WKWebView* wv, NSPoint at, bool keyboard) {
    Impl* impl = c.impl;
    if (wv != impl->active_view() || !selection_bar::offered(impl->config, sb_place(impl, wv))) return;
    const unsigned serial = state_of(impl).bar.serial;
    __weak HoreyeusBaseMacController* weak_c = c;
    __weak WKWebView* weak_wv = wv;
    auto alive = impl->alive;
    run(wv, kSelectionWorld, selection_bar::read_script(), [weak_c, weak_wv, alive, serial, at, keyboard](bool has, std::string answer) {
        HoreyeusBaseMacController* me = weak_c;
        WKWebView* view = weak_wv;
        if (!me || !view || !has || !alive->load() || !me.impl) return;
        if (serial != state_of(me.impl).bar.serial || me.impl->active_view() != view) return;
        sb_show(me, view, selection_bar::parse(answer), at, keyboard);
    });
}

// The button was released after a drag or a double click: a little later the page is asked.
static void sb_released(HoreyeusBaseMacController* c, WKWebView* wv) {
    sb_close(c);
    const NSPoint at = [NSEvent mouseLocation];
    const unsigned serial = state_of(c.impl).bar.serial;
    __weak WKWebView* weak_wv = wv;
    later(c, kSbDelayMs, [weak_wv, serial, at](HoreyeusBaseMacController* me) {
        WKWebView* view = weak_wv;
        if (view && state_of(me.impl).bar.serial == serial) sb_ask(me, view, at, false);
    });
}

// The action: the bar at the top of the page, for the keyboard.
static void sb_open_keyboard(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    WKWebView* wv = impl->active_view();
    if (!scriptable(impl, wv)) return;
    sb_close(c);
    run(wv, kSelectionWorld, "window.__sblive=false;''");
    sb_ask(c, wv, NSMakePoint(0, 0), true);
}

static void sb_act(HoreyeusBaseMacController* c, WKWebView* src, const selection_bar::Button& spec, const std::string& text) {
    using selection_bar::Do;
    Impl* impl = c.impl;
    UserConfig& cfg = impl->config;
    switch (spec.what) {
        case Do::Copy:
            if (spec.value == "page") {  // longer than what was read: the page hands over all of it
                __weak HoreyeusBaseMacController* weak_c = c;
                auto alive = impl->alive;
                run(src, kSelectionWorld, "String(window.getSelection())", [weak_c, alive](bool has, std::string all) {
                    HoreyeusBaseMacController* me = weak_c;
                    if (me && has && alive->load() && me.impl) me.impl->copy_to_clipboard(all);
                });
            } else {
                impl->copy_to_clipboard(text);
            }
            break;
        case Do::Result:
            impl->copy_to_clipboard(spec.value);
            toast(impl, "Copied");
            break;
        case Do::Search: {
            const std::string q = ui_life::clean_selection(text);
            if (q.empty() || !scriptable(impl, src)) break;
            const size_t i = impl->index_of(src);
            const ui_life::TabMode m = ui_life::inherited_tab_mode(impl->tab_isolated[i], impl->tab_tor[i], cfg.tor_whole_browser);
            p3::open_tab(c, cfg.search_url_for(url_encode(q)), true, m.isolated, m.tor);
            break;
        }
        case Do::Highlight:
            [c runAction:"highlight"];
            break;
        case Do::Link:
            [c runAction:"copy_text_link"];
            break;
        case Do::Never: {  // "Not on this website"
            if (is_private(impl, src)) break;  // it would store the address
            const std::string site = spec.value;
            if (site.empty()) break;
            std::string& list = cfg.selection_bar_never_sites;
            // The newest stands first: a full list loses its oldest entry.
            list = UserConfig::sanitize_selection_bar_never_sites(list.empty() ? site : site + "," + list);
            cfg.save();
            __weak HoreyeusBaseMacController* weak_c = c;
            auto alive = impl->alive;
            impl->show_toast_action(ui_i18n::say("The bar stays away on " + site + "."), ui_i18n::say("Undo"), [weak_c, alive, site]() {
                HoreyeusBaseMacController* me = weak_c;
                if (!me || !alive->load() || !me.impl) return;
                UserConfig& now = me.impl->config;
                std::istringstream in(now.selection_bar_never_sites);
                std::string kept;
                for (std::string h; std::getline(in, h, ',');)
                    if (h != site) kept += (kept.empty() ? "" : ",") + h;
                now.selection_bar_never_sites = kept;
                now.save();
            }, 7000);
            break;
        }
        case Do::Off:  // "Never show this bar"; Settings turns it on again
            cfg.selection_bar = false;
            cfg.save();
            break;
    }
}

static void sb_press(HoreyeusBaseMacController* c, size_t item) {
    Impl* impl = c.impl;
    SelectionBar& sb = state_of(impl).bar;
    if (!sb.panel || item >= sb.items.size()) return;
    if (sb.items[item] < 0) {  // "More": the bar's content is replaced in the same place
        sb.more = true;
        sb.focus = sb.keyboard ? 0 : -1;
        sb_layout(c);
        sb_away(c);
        return;
    }
    const selection_bar::Button spec = sb.buttons[static_cast<size_t>(sb.items[item])];
    const std::string text = sb.text, site = sb.site;
    WKWebView* src = sb.view;
    sb_close(c);
    // Nothing happens unless the page shown is still on the website the bar was opened on.
    if (!src || site.empty() || src != impl->active_view() || SitePrefs::host_of(sb_place(impl, src).url) != site) return;
    sb_act(c, src, spec, text);
}

// Keys while the keyboard is in the bar: the arrows go round, Escape closes, Return and Space press. True = used up.
static bool sb_key(HoreyeusBaseMacController* c, unsigned short code, bool shift) {
    Impl* impl = c.impl;
    SelectionBar& sb = state_of(impl).bar;
    constexpr unsigned short kReturn = 36, kTab = 48, kSpace = 49, kEscape = 53, kEnter = 76;
    constexpr unsigned short kLeft = 123, kRight = 124, kDown = 125, kUp = 126;
    const bool back = code == kLeft || code == kUp || (code == kTab && shift);
    const int n = static_cast<int>(sb.items.size());
    if (n && (back || code == kRight || code == kDown || code == kTab)) {
        sb.focus = sb.focus < 0 ? 0 : (sb.focus + (back ? n - 1 : 1)) % n;
        sb_show_focus(impl);
        sb_away(c);
        return true;
    }
    if (code == kReturn || code == kEnter || code == kSpace) {
        if (sb.focus >= 0) sb_press(c, static_cast<size_t>(sb.focus));
        return true;
    }
    sb_close(c);
    return code == kEscape;
}
