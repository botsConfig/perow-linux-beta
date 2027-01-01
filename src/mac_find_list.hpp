#pragma once
// The list of all matches on macOS (by roman a. s. arco): a panel over the lower part of the page with its own search
// field, the ticks and one line per match. The search scripts and the words are in find_list.hpp; they run in a world of
// their own. (WebKit's own find cannot be read, so the panel has the field.) Included by mac_page_tools.hpp.

static constexpr CGFloat kFlControls = 72;  // the search row and the row with the ticks
static constexpr CGFloat kFlRow = 26, kFlHead = 22;

static bool fl_field_focused(HoreyeusBaseMacController* c) {
    Find& fl = state_of(c.impl).find;
    return fl.panel && fl.field.currentEditor != nil;
}

static std::string fl_text(Find& fl) { return p3::stdstr(fl.field.stringValue); }
// The page the panel searches: the tab it was opened or last searched on, while that one is shown.
static WKWebView* fl_page(Impl* impl) {
    Find& fl = state_of(impl).find;
    WKWebView* wv = impl->active_view();
    return fl.panel && fl.view == wv && scriptable(impl, wv) ? wv : nil;
}

static void fl_size(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    if (!impl->page_tools) return;
    Find& fl = state_of(impl).find;
    if (!fl.panel) return;
    CGFloat lines = 0;
    for (const FindLine& l : fl.lines) lines += l.row < 0 ? kFlHead : kFlRow;
    if (lines > 0) lines += 6;
    fl.height.constant = pt_logic::list_height(kFlControls, lines, impl->window.contentView.bounds.size.height);
}

static void fl_clear_lines(Find& fl) {
    fl.result = find_list::Result();
    fl.lines.clear();
    fl.current = -1;
}

static void fl_fill(HoreyeusBaseMacController* c, find_list::Result result) {
    Find& fl = state_of(c.impl).find;
    fl_clear_lines(fl);
    fl.result = std::move(result);
    std::string heading;
    for (size_t i = 0; i < fl.result.rows.size(); ++i) {
        if (fl.result.rows[i].heading != heading) {
            heading = fl.result.rows[i].heading;
            fl.lines.push_back({-1, heading});
        }
        fl.lines.push_back({static_cast<int>(i), std::string()});
    }
    fl.title.stringValue = words(find_list::title(fl.result));
    [fl.table reloadData];
    fl_size(c);
}

// The table row of match `row`, -1 when it has none.
static NSInteger fl_line_of(Find& fl, int row) {
    for (size_t i = 0; i < fl.lines.size(); ++i)
        if (fl.lines[i].row == row && row >= 0) return static_cast<NSInteger>(i);
    return -1;
}

static void fl_set_current(Find& fl, int row) {
    fl.current = row >= 0 && row < static_cast<int>(fl.result.rows.size()) ? row : -1;
    const NSInteger line = fl_line_of(fl, fl.current);
    if (line < 0) return;
    [fl.table selectRowIndexes:[NSIndexSet indexSetWithIndex:static_cast<NSUInteger>(line)] byExtendingSelection:NO];
    [fl.table scrollRowToVisible:line];
}

static void fl_walk(HoreyeusBaseMacController* c, bool back);

static void fl_search(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    Find& fl = state_of(impl).find;
    if (!fl.panel) return;
    const unsigned seq = ++fl.seq;
    fl.pending = fl.scheduled = false;
    WKWebView* wv = impl->active_view();
    fl.view = wv;
    const std::string text = fl_text(fl);
    find_list::Result none;
    if (is_tab(impl, wv) && !scriptable(impl, wv)) none.error = "goudp:// pages cannot be searched.";
    else if (!scriptable(impl, wv)) none.error = find_list::kUnsearchable;
    else if (text.empty()) none.error = "Type the words to search for.";
    else if (fl.options.pattern) none.error = find_list::refuse(text);
    if (!none.error.empty()) {
        fl.step_wanted = false;
        fl_fill(c, std::move(none));
        return;
    }
    fl.pending = true;
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = impl->alive;
    run(wv, kFindWorld, find_list::search_script(text, fl.options), [weak_c, alive, seq](bool has, std::string json) {
        HoreyeusBaseMacController* me = weak_c;
        if (!me || !alive->load() || !me.impl) return;
        Find& now = state_of(me.impl).find;
        if (seq != now.seq || !fl_page(me.impl)) return;
        now.pending = false;
        find_list::Result result;
        if (has) result = find_list::parse(json);
        else result.error = find_list::kUnsearchable;
        fl_fill(me, std::move(result));
        if (std::exchange(now.step_wanted, false)) fl_walk(me, now.step_back);
    });
}

// The list renews itself 200 ms after typing stops.
static void fl_schedule(HoreyeusBaseMacController* c) {
    Find& fl = state_of(c.impl).find;
    const unsigned seq = ++fl.seq;
    fl.pending = fl.step_wanted = false;
    fl.scheduled = true;
    later(c, 200, [seq](HoreyeusBaseMacController* me) {
        if (state_of(me.impl).find.seq == seq) fl_search(me);
    });
}

// Jumps to the match of line `row`. When the page changed since the search, the list is renewed once.
static void fl_choose(HoreyeusBaseMacController* c, int row, bool again) {
    Impl* impl = c.impl;
    Find& fl = state_of(impl).find;
    fl_set_current(fl, row);
    WKWebView* wv = fl_page(impl);
    if (fl.current < 0 || !wv) return;
    const unsigned seq = fl.seq;
    std::string js = find_list::go_script(fl.result.rows[static_cast<size_t>(fl.current)].index);
    if (again) js = find_list::search_script(fl_text(fl), fl.options) + ";\n" + js;
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = impl->alive;
    const int line = fl.current;
    run(wv, kFindWorld, js, [weak_c, alive, seq, again, line](bool has, std::string answer) {
        HoreyeusBaseMacController* me = weak_c;
        if (!me || !has || !alive->load() || !me.impl) return;
        if (seq != state_of(me.impl).find.seq || !fl_page(me.impl)) return;
        if (answer == "lost" && !again) fl_choose(me, line, true);
        else if (answer == "gone") fl_search(me);
    });
}

static void fl_walk(HoreyeusBaseMacController* c, bool back) {
    Find& fl = state_of(c.impl).find;
    if (fl.scheduled || fl.pending) {  // the lines are older than the text: step when the new ones are there
        fl.step_wanted = true;
        fl.step_back = back;
        if (fl.scheduled) {
            fl_search(c);
        }
        return;
    }
    const int next = find_list::step(fl.current, static_cast<int>(fl.result.rows.size()), back);
    if (next >= 0) fl_choose(c, next, false);
}

static void fl_focus_field(HoreyeusBaseMacController* c) {
    Find& fl = state_of(c.impl).find;
    [c.impl->window makeFirstResponder:fl.field];
    [fl.field selectText:nil];
}

static void fl_ticks(Find& fl) {
    fl.case_box.state = fl.options.match_case ? NSControlStateValueOn : NSControlStateValueOff;
    fl.words_box.state = fl.options.whole_words ? NSControlStateValueOn : NSControlStateValueOff;
    fl.accents_box.state = fl.options.ignore_accents ? NSControlStateValueOn : NSControlStateValueOff;
    fl.pattern_box.state = fl.options.pattern ? NSControlStateValueOn : NSControlStateValueOff;
}

static HoreyeusPtButton* fl_tick(HoreyeusBaseMacController* c, const std::string& title, const std::string& tip, void (^press)(void)) {
    HoreyeusPtButton* b = [HoreyeusPtButton checkboxWithTitle:words(title) target:nil action:nil];
    b.target = b;
    b.action = @selector(ptFire:);
    b.onPress = press;
    b.toolTip = words(tip);
    b.translatesAutoresizingMaskIntoConstraints = NO;
    return b;
}

static NSView* fl_cell(HoreyeusBaseMacController* c, NSInteger index) {
    Impl* impl = c.impl;
    Find& fl = state_of(impl).find;
    if (index < 0 || static_cast<size_t>(index) >= fl.lines.size()) return nil;
    const FindLine& line = fl.lines[static_cast<size_t>(index)];
    const ThemePalette p = impl->config.palette();
    NSTextField* out = label(hy_ui_font(13), line.row < 0 ? p.muted : p.fg);
    out.translatesAutoresizingMaskIntoConstraints = YES;
    if (line.row < 0) {
        out.stringValue = p3::nss(line.heading);
        out.font = [NSFont boldSystemFontOfSize:11];
        return out;
    }
    const find_list::Row& row = fl.result.rows[static_cast<size_t>(line.row)];
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    auto part = [&](const std::string& s, NSFont* font) {
        NSAttributedString* a = [[NSAttributedString alloc] initWithString:p3::nss(s)
                                                                attributes:@{NSFontAttributeName : font,
                                                                             NSForegroundColorAttributeName : hy_color(p.fg)}];
        [text appendAttributedString:a];
    };
    part(row.before, hy_ui_font(13));
    part(row.match, [NSFont boldSystemFontOfSize:13]);
    part(row.after, hy_ui_font(13));
    out.attributedStringValue = text;
    return out;
}

static void fl_create(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    Find& fl = state_of(impl).find;
    const ThemePalette p = impl->config.palette();
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = impl->alive;
    // Runs what a control was made for, if the panel is still there.
    auto with = [weak_c, alive](void (*fn)(HoreyeusBaseMacController*)) {
        HoreyeusBaseMacController* me = weak_c;
        if (me && alive->load() && me.impl && state_of(me.impl).find.panel) fn(me);
    };

    HoreyeusPtView* panel = [[HoreyeusPtView alloc] initWithFrame:NSZeroRect];
    panel.translatesAutoresizingMaskIntoConstraints = NO;
    paint(panel, p.bar, p.border, 0);

    HoreyeusPtListSource* source = [[HoreyeusPtListSource alloc] init];
    NSTextField* field = [[NSTextField alloc] initWithFrame:NSZeroRect];
    field.translatesAutoresizingMaskIntoConstraints = NO;
    field.font = hy_ui_font(13);
    field.placeholderString = words("Type the words to search for.");
    field.delegate = source;

    NSButton* case_box = fl_tick(c, "Aa", "Match case", ^{
        with([](HoreyeusBaseMacController* me) {
            Find& f = state_of(me.impl).find;
            f.options.match_case = !f.options.match_case;
            f.options.ignore_accents = !f.options.match_case;  // match case tells accents apart
            fl_ticks(f);
            fl_search(me);
        });
    });
    NSButton* words_box = fl_tick(c, "Whole words",
                                  "Whole words only. Chinese and Japanese text is not split into words: "
                                  "there this finds the same as without the tick.", ^{
        with([](HoreyeusBaseMacController* me) {
            Find& f = state_of(me.impl).find;
            f.options.whole_words = !f.options.whole_words;
            fl_ticks(f);
            fl_search(me);
        });
    });
    NSButton* accents_box = fl_tick(c, "Ignore accents", "Letters match with and without accents", ^{
        with([](HoreyeusBaseMacController* me) {
            Find& f = state_of(me.impl).find;
            f.options.ignore_accents = !f.options.ignore_accents;
            fl_ticks(f);
            fl_search(me);
        });
    });
    NSButton* pattern_box = fl_tick(c, "Pattern", "Search for a regular expression, as in JavaScript", ^{
        with([](HoreyeusBaseMacController* me) {
            Find& f = state_of(me.impl).find;
            f.options.pattern = !f.options.pattern;
            fl_ticks(f);
            fl_search(me);
        });
    });
    NSButton* renew = button("Renew", "Search the page again", ^{ with(fl_search); });
    NSButton* copy = button("Copy all", "Copy the matches, one per line", ^{
        with([](HoreyeusBaseMacController* me) { me.impl->copy_to_clipboard(find_list::copy_text(state_of(me.impl).find.result)); });
    });
    NSButton* close = button("X", "Close the list", ^{
        with([](HoreyeusBaseMacController* me) { fl_close(me, true); });
    });
    NSTextField* title = label(hy_ui_font(13), p.fg);

    NSStackView* top = [[NSStackView alloc] initWithFrame:NSZeroRect];
    NSStackView* ticks = [[NSStackView alloc] initWithFrame:NSZeroRect];
    for (NSStackView* row in @[ top, ticks ]) {
        row.translatesAutoresizingMaskIntoConstraints = NO;
        row.orientation = NSUserInterfaceLayoutOrientationHorizontal;
        row.spacing = 8;
    }
    [top addArrangedSubview:field];
    [top addArrangedSubview:case_box];
    for (NSView* v in @[ title, words_box, accents_box, pattern_box, renew, copy, close ]) [ticks addArrangedSubview:v];

    NSTableView* table = [[NSTableView alloc] initWithFrame:NSZeroRect];
    NSTableColumn* column = [[NSTableColumn alloc] initWithIdentifier:@"match"];
    column.resizingMask = NSTableColumnAutoresizingMask;
    [table addTableColumn:column];
    table.headerView = nil;
    table.backgroundColor = hy_color(p.bar);
    table.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
    table.dataSource = source;
    table.delegate = source;
    table.target = source;
    table.action = @selector(ptClick:);
    NSScrollView* scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    scroll.documentView = table;
    scroll.hasVerticalScroller = YES;
    scroll.drawsBackground = NO;

    source.count = ^NSInteger {
        HoreyeusBaseMacController* me = weak_c;
        return me && alive->load() ? static_cast<NSInteger>(state_of(me.impl).find.lines.size()) : 0;
    };
    source.cell = ^NSView*(NSInteger row) {
        HoreyeusBaseMacController* me = weak_c;
        return me && alive->load() ? fl_cell(me, row) : nil;
    };
    source.height = ^CGFloat(NSInteger row) {
        HoreyeusBaseMacController* me = weak_c;
        if (!me || !alive->load()) return kFlRow;
        const Find& f = state_of(me.impl).find;
        return static_cast<size_t>(row) < f.lines.size() && f.lines[static_cast<size_t>(row)].row < 0 ? kFlHead : kFlRow;
    };
    source.selectable = ^BOOL(NSInteger row) {
        HoreyeusBaseMacController* me = weak_c;
        if (!me || !alive->load()) return NO;
        const Find& f = state_of(me.impl).find;
        return static_cast<size_t>(row) < f.lines.size() && f.lines[static_cast<size_t>(row)].row >= 0;
    };
    source.clicked = ^{
        with([](HoreyeusBaseMacController* me) {
            Find& f = state_of(me.impl).find;
            const NSInteger at = f.table.clickedRow;
            if (at >= 0 && static_cast<size_t>(at) < f.lines.size() && f.lines[static_cast<size_t>(at)].row >= 0)
                fl_choose(me, f.lines[static_cast<size_t>(at)].row, false);
        });
    };
    source.changed = ^{ with(fl_schedule); };
    source.command = ^BOOL(SEL selector) {
        HoreyeusBaseMacController* me = weak_c;
        if (!me || !alive->load() || !me.impl) return NO;
        Find& f = state_of(me.impl).find;
        if (selector == @selector(insertNewline:)) {
            fl_walk(me, (NSApp.currentEvent.modifierFlags & NSEventModifierFlagShift) != 0);
            return YES;
        }
        if (selector == @selector(cancelOperation:)) {
            later(me, 0, [](HoreyeusBaseMacController* x) { fl_close(x, true); });  // not from inside the field's own key
            return YES;
        }
        if (selector == @selector(moveDown:)) {
            if (!f.result.rows.empty()) {
                [me.impl->window makeFirstResponder:f.table];
                fl_set_current(f, std::max(0, f.current));
            }
            return YES;
        }
        return NO;
    };

    [panel addSubview:top];
    [panel addSubview:ticks];
    [panel addSubview:scroll];
    [impl->window.contentView addSubview:panel];
    NSLayoutConstraint* height = [panel.heightAnchor constraintEqualToConstant:kFlControls];
    [NSLayoutConstraint activateConstraints:@[
        [panel.leadingAnchor constraintEqualToAnchor:impl->pages_view.leadingAnchor],
        [panel.trailingAnchor constraintEqualToAnchor:impl->pages_view.trailingAnchor],
        [panel.bottomAnchor constraintEqualToAnchor:impl->pages_view.bottomAnchor],
        height,
        [top.topAnchor constraintEqualToAnchor:panel.topAnchor constant:6],
        [top.leadingAnchor constraintEqualToAnchor:panel.leadingAnchor constant:8],
        [field.widthAnchor constraintEqualToConstant:280],
        [ticks.topAnchor constraintEqualToAnchor:top.bottomAnchor constant:6],
        [ticks.leadingAnchor constraintEqualToAnchor:panel.leadingAnchor constant:12],
        [ticks.trailingAnchor constraintEqualToAnchor:panel.trailingAnchor constant:-8],
        [scroll.topAnchor constraintEqualToAnchor:ticks.bottomAnchor constant:4],
        [scroll.leadingAnchor constraintEqualToAnchor:panel.leadingAnchor constant:8],
        [scroll.trailingAnchor constraintEqualToAnchor:panel.trailingAnchor constant:-8],
        [scroll.bottomAnchor constraintEqualToAnchor:panel.bottomAnchor],
    ]];
    fl.panel = panel;
    fl.field = field;
    fl.title = title;
    fl.table = table;
    fl.height = height;
    fl.case_box = case_box;
    fl.words_box = words_box;
    fl.accents_box = accents_box;
    fl.pattern_box = pattern_box;
    fl.source = source;
    fl_ticks(fl);
}

static void fl_show(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    Find& fl = state_of(impl).find;
    if (!impl->window || !impl->pages_view) return;
    if (fl.panel) { fl_focus_field(c); fl_search(c); return; }
    fl_clear_lines(fl);
    fl_create(c);
    WKWebView* wv = impl->active_view();
    fl.view = wv;
    fl_focus_field(c);
    fl_search(c);
    // The words selected on the page become the search text, as in the find bar.
    if (!scriptable(impl, wv)) return;
    __weak HoreyeusBaseMacController* weak_c = c;
    auto alive = impl->alive;
    const std::string had = fl_text(fl);
    run(wv, kFindWorld, "String(window.getSelection()).slice(0,1000)", [weak_c, alive, had](bool has, std::string text) {
        HoreyeusBaseMacController* me = weak_c;
        if (!me || !has || !alive->load() || !me.impl || !fl_page(me.impl)) return;
        Find& f = state_of(me.impl).find;
        const std::string seed = find_seed::seed_from_selection(text);
        if (seed.empty() || fl_text(f) != had) return;
        f.field.stringValue = p3::nss(seed);
        fl_focus_field(me);
        fl_search(me);
    });
}

static void fl_close(HoreyeusBaseMacController* c, bool give_focus_back) {
    Find& fl = state_of(c.impl).find;
    if (!fl.panel) return;
    ++fl.seq;
    fl.pending = fl.scheduled = fl.step_wanted = false;
    fl_clear_lines(fl);
    // A control that goes away must not keep the keyboard.
    if (give_focus_back || fl_field_focused(c) || c.impl->window.firstResponder == fl.table) focus_page(c.impl);
    fl.field.delegate = nil;
    fl.table.dataSource = nil;
    fl.table.delegate = nil;
    [fl.panel removeFromSuperview];
    fl.panel = nil;
    fl.field = nil;
    fl.title = nil;
    fl.table = nil;
    fl.height = nil;
    fl.case_box = fl.words_box = fl.accents_box = fl.pattern_box = nil;
    fl.source = nil;
}

// Keys while the list itself has the keyboard. True = used up.
static bool fl_table_key(HoreyeusBaseMacController* c, unsigned short code) {
    Find& fl = state_of(c.impl).find;
    if (!fl.panel || c.impl->window.firstResponder != fl.table) return false;
    const int total = static_cast<int>(fl.result.rows.size());
    if (code == 53) fl_close(c, true);                                  // Escape
    else if (code == 36 || code == 76 || code == 49) fl_choose(c, fl.current, false);  // Return, Enter, Space
    else if (code == 126 && fl.current <= 0) fl_focus_field(c);         // Up
    else if (code == 126) fl_set_current(fl, fl.current - 1);
    else if (code == 125 && fl.current + 1 < total) fl_set_current(fl, fl.current + 1);  // Down
    else if (code != 125) return false;
    return true;
}
