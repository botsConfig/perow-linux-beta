#pragma once
// The link preview on macOS (by roman a. s. arco): Alt+click, Alt+Enter or "Preview Link" show a link's page in a card
// over the present one. The rules are in peek.hpp. The card holds a real background tab: its view is moved into the card
// and moved back when the card goes. Included by mac_page_tools.hpp.

static constexpr CGFloat kPkLine = 48;

static peek::Place pk_place(Impl* impl, bool goudp) {
    peek::Place place;
    place.goudp_tab = goudp;
    place.split_open = impl->split_view != nil;
    place.width = static_cast<int>(impl->pages_view.bounds.size.width);
    place.height = static_cast<int>(impl->pages_view.bounds.size.height);
    return place;
}

static bool pk_offered(HoreyeusBaseMacController* c, WKWebView* src, const std::string& url) {
    Impl* impl = c.impl;
    if (!impl->window || !is_tab(impl, src) || src != impl->active_view() || state_of(impl).peek.view) return false;
    return peek::offered(url, pk_place(impl, p3::tab_is_goudp(impl, impl->index_of(src))));
}

// The title and address change without telling: looked at a few times a second while the card is open.
static void pk_refresh(HoreyeusBaseMacController* c, unsigned serial) {
    Impl* impl = c.impl;
    Peek& pk = state_of(impl).peek;
    if (serial != pk.serial || !pk.card) return;
    WKWebView* wv = pk.view;
    // The tab was given another view, or something else took the view out of the card.
    if (!is_tab(impl, wv) || wv.superview != pk.card) { pk_release(c); return; }
    const std::string address = page_address(impl, wv).empty() ? p3::url_of(wv) : page_address(impl, wv);
    const peek::Line line = peek::line_of(p3::stdstr(wv.title), address, pk.loading);
    pk.title.stringValue = line.waiting ? words("Loading\xE2\x80\xA6") : p3::nss(line.title);
    pk.address.stringValue = p3::nss(line.address);
    pk.badge.stringValue = line.not_secure ? words("Not secure") : @"";
    later(c, 250, [serial](HoreyeusBaseMacController* me) { pk_refresh(me, serial); });
}

static void pk_layout(HoreyeusBaseMacController* c) {
    if (!c.impl->page_tools) return;
    Peek& pk = state_of(c.impl).peek;
    if (!pk.card) return;
    const CGFloat side = peek::side_margin(static_cast<int>(c.impl->pages_view.bounds.size.width));
    pk.left.constant = side;
    pk.right.constant = -side;
}

static void pk_build(HoreyeusBaseMacController* c, WKWebView* wv) {
    Impl* impl = c.impl;
    Peek& pk = state_of(impl).peek;
    const ThemePalette p = impl->config.palette();
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = impl->alive;
    // Not from inside the click itself: it takes the card's views away.
    auto soon = [weak_c, alive](void (*fn)(HoreyeusBaseMacController*)) {
        HoreyeusBaseMacController* me = weak_c;
        if (me && alive->load() && me.impl) later(me, 0, fn);
    };

    HoreyeusPtView* dim = [[HoreyeusPtView alloc] initWithFrame:NSZeroRect];
    dim.translatesAutoresizingMaskIntoConstraints = NO;
    dim.wantsLayer = YES;
    dim.layer.backgroundColor = hy_color("#000000", 0.38).CGColor;
    dim.onClick = ^{ soon(pk_close); };  // a click beside the card closes it

    HoreyeusPtView* card = [[HoreyeusPtView alloc] initWithFrame:NSZeroRect];
    card.translatesAutoresizingMaskIntoConstraints = NO;
    paint(card, p.panel, p.border, corner(impl, static_cast<int>(kPkLine)));
    card.layer.masksToBounds = YES;

    NSTextField* title = label([NSFont boldSystemFontOfSize:13], p.fg);
    NSTextField* address = label(hy_ui_font(11), p.muted);
    address.lineBreakMode = NSLineBreakByTruncatingMiddle;
    NSTextField* badge = label(hy_ui_font(11), p.danger);
    [badge setContentCompressionResistancePriority:NSLayoutPriorityRequired forOrientation:NSLayoutConstraintOrientationHorizontal];
    HoreyeusPtButton* keep = button("Open as tab", horeyeus::mac_sentence(impl->config.ui_language, "Open as tab (Ctrl+Enter)", "Ctrl+Enter", true), ^{ soon(pk_keep); });
    HoreyeusPtButton* close = button("\xE2\x9C\x95", "Close the preview (Esc)", ^{ soon(pk_close); });

    for (NSView* v in @[ badge, title, address, keep, close, wv ]) [card addSubview:v];
    [impl->window.contentView addSubview:dim];
    [impl->window.contentView addSubview:card];
    wv.translatesAutoresizingMaskIntoConstraints = NO;
    NSLayoutConstraint* left = [card.leadingAnchor constraintEqualToAnchor:impl->pages_view.leadingAnchor constant:32];
    NSLayoutConstraint* right = [card.trailingAnchor constraintEqualToAnchor:impl->pages_view.trailingAnchor constant:-32];
    [NSLayoutConstraint activateConstraints:@[
        [dim.leadingAnchor constraintEqualToAnchor:impl->pages_view.leadingAnchor],
        [dim.trailingAnchor constraintEqualToAnchor:impl->pages_view.trailingAnchor],
        [dim.topAnchor constraintEqualToAnchor:impl->pages_view.topAnchor],
        [dim.bottomAnchor constraintEqualToAnchor:impl->pages_view.bottomAnchor],
        left, right,
        [card.topAnchor constraintEqualToAnchor:impl->pages_view.topAnchor constant:peek::kEdge],
        [card.bottomAnchor constraintEqualToAnchor:impl->pages_view.bottomAnchor constant:-peek::kEdge],
        [badge.leadingAnchor constraintEqualToAnchor:card.leadingAnchor constant:12],
        [badge.topAnchor constraintEqualToAnchor:card.topAnchor constant:16],
        [title.leadingAnchor constraintEqualToAnchor:badge.trailingAnchor constant:8],
        [title.trailingAnchor constraintLessThanOrEqualToAnchor:keep.leadingAnchor constant:-10],
        [title.topAnchor constraintEqualToAnchor:card.topAnchor constant:6],
        [address.leadingAnchor constraintEqualToAnchor:title.leadingAnchor],
        [address.trailingAnchor constraintLessThanOrEqualToAnchor:keep.leadingAnchor constant:-10],
        [address.topAnchor constraintEqualToAnchor:title.bottomAnchor constant:2],
        [close.trailingAnchor constraintEqualToAnchor:card.trailingAnchor constant:-9],
        [close.topAnchor constraintEqualToAnchor:card.topAnchor constant:9],
        [keep.trailingAnchor constraintEqualToAnchor:close.leadingAnchor constant:-8],
        [keep.centerYAnchor constraintEqualToAnchor:close.centerYAnchor],
        [wv.topAnchor constraintEqualToAnchor:card.topAnchor constant:kPkLine],
        [wv.leadingAnchor constraintEqualToAnchor:card.leadingAnchor constant:1],
        [wv.trailingAnchor constraintEqualToAnchor:card.trailingAnchor constant:-1],
        [wv.bottomAnchor constraintEqualToAnchor:card.bottomAnchor constant:-1],
    ]];
    pk.dim = dim;
    pk.card = card;
    pk.title = title;
    pk.address = address;
    pk.badge = badge;
    pk.left = left;
    pk.right = right;
}

// A link of the page in front (or of the card) is to be looked at.
static void pk_open(HoreyeusBaseMacController* c, WKWebView* src, const std::string& url) {
    Impl* impl = c.impl;
    if (!is_tab(impl, src)) return;
    State& st = state_of(impl);
    if (st.peek.view) {
        NSURL* next = [NSURL URLWithString:p3::nss(url)];
        if (st.peek.view == src && next && peek::offered(url, pk_place(impl, false)))
            [src loadRequest:[NSURLRequest requestWithURL:next]];  // only one card
        return;
    }
    if (!pk_offered(c, src, url)) return;
    const size_t from = impl->index_of(src);
    const ui_life::TabMode m =
        ui_life::inherited_tab_mode(impl->tab_isolated[from], impl->tab_tor[from], impl->config.tor_whole_browser);
    WKWebView* wv = p3::open_tab(c, url, false, m.isolated, m.tor);
    const size_t at = impl->index_of(wv);
    if (!wv || at >= impl->tabs.size()) return;
    // The tab keeps an empty view while its page is in the card.
    NSTabViewItem* item = [impl->tab_view tabViewItemAtIndex:static_cast<NSInteger>(at)];
    item.view = [[NSView alloc] initWithFrame:NSZeroRect];
    st.peek.item = item;
    st.peek.view = wv;
    st.peek.under = src;
    st.peek.loading = true;
    sb_close(c);
    pk_build(c, wv);
    pk_layout(c);
    pk_refresh(c, ++st.peek.serial);
}

// Takes the card down; its view goes back to its tab.
static void pk_release(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    Peek& pk = state_of(impl).peek;
    if (!pk.card) return;
    WKWebView* wv = pk.view;
    pk.view = nil;
    pk.under = nil;
    ++pk.serial;
    if (wv) {
        wv.translatesAutoresizingMaskIntoConstraints = YES;
        if (wv.superview == pk.card) {
            [wv removeFromSuperview];
            if (is_tab(impl, wv)) pk.item.view = wv;  // by the item: a tab may be half removed just now
        }
    } else {
        for (NSView* left_over in [pk.card.subviews copy])
            if ([left_over isKindOfClass:[WKWebView class]]) [left_over removeFromSuperview];
    }
    pk.item = nil;
    [pk.dim removeFromSuperview];
    [pk.card removeFromSuperview];
    pk.dim = pk.card = nil;
    pk.title = pk.address = pk.badge = nil;
    pk.left = pk.right = nil;
}

// The card and its tab go.
static void pk_close(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    WKWebView* wv = state_of(impl).peek.view;
    pk_release(c);
    if (is_tab(impl, wv)) [c closeTabAtIndex:static_cast<NSInteger>(impl->index_of(wv))];
    focus_page(impl);
}

// The card's page becomes an ordinary tab in front.
static void pk_keep(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    WKWebView* wv = state_of(impl).peek.view;
    pk_release(c);
    if (is_tab(impl, wv)) [c selectTabAtIndex:static_cast<NSInteger>(impl->index_of(wv))];
}
