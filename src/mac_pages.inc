// macOS port of the start page's day cards, feeds, "All open tabs", bulk bookmarks, user scripts, profiles and website
// apps (by roman a. s. arco). Prototypes: mac_pages.hpp. Included by browser_ui_macos.mm after port_mac_part3.inc, so
// the helpers of part 3 (p3::) and the controller's methods are known here. Everything runs on the main thread.

namespace horeyeus {
namespace mp {

using Impl = BrowserApp::Impl;

namespace {

bool g_home_private = true;  // the start page being built stands in a private tab: no saved titles for it
uint64_t g_tabs_from = 0;    // the tab "All open tabs" was opened from: while it is read, the shown tab is the page itself
std::map<std::string, int64_t> g_feed_tried;
std::set<std::string> g_feed_in_flight;

std::string words(const std::string& text) { return ui_i18n::say(text); }
void toast(Impl* impl, const std::string& text) {
    if (!text.empty()) impl->show_toast(words(text));
}
bool starts(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }
std::string shown_address(Impl* impl, WKWebView* wv) {  // an unloaded tab keeps its address
    const std::string u = wv ? impl->life_session_address(wv) : std::string();
    return u == "about:blank" ? std::string() : u;
}
WKWebView* tab_by_id(Impl* impl, uint64_t id) {
    for (WKWebView* wv : impl->tabs)
        if (tab_extra(wv).tab_id == id) return wv;
    return nil;
}
bool shows(WKWebView* wv, const char* prefix) { return wv && starts(p3::url_of(wv), prefix); }
void load(WKWebView* wv, const std::string& address) {
    NSURL* url = [NSURL URLWithString:p3::nss(address)];
    if (wv && url) [wv loadRequest:[NSURLRequest requestWithURL:url]];
}
void open_page(HoreyeusBaseMacController* c, const std::string& address) {
    [c createTabWithUrl:p3::nss(address) isolated:NO tor:NO];
}
std::string program_path() { return (std::filesystem::path(platform::executable_dir()) / "perow").string(); }
std::vector<std::string> program_args() {  // the program and the profile this window runs in
    std::vector<std::string> args{program_path()};
    const std::string profile = profiles::profile_option(profiles::active_id());
    if (!profile.empty()) args.push_back(profile);
    return args;
}

// ==================== THE START PAGE ====================
// The date, to-do list, new articles and reading list. Saved titles are not read for a private tab.
void set_day_source(Impl* impl) {
    auto alive = impl->alive;
    home_day::source() = [impl, alive]() {
        home_day::Day day;
        day.data_root = UserConfig::data_root_dir();
        day.is_private = g_home_private;
        if (day.is_private || !alive || !alive->load()) return day;
        const std::vector<feeds::Feed> followed = feeds::feeds(day.data_root);
        day.follows = !followed.empty();
        for (const feeds::Feed& f : followed)  // the last load that worked: a failed one keeps the old articles
            if (f.error.empty()) day.loaded = std::max(day.loaded, f.tried);
        if (day.follows) day.articles = home_day::newest(day.data_root, 5);
        std::vector<const ReadingItem*> unread;  // the list is newest first; the card shows the 3 oldest
        for (auto it = impl->reading.items().rbegin(); it != impl->reading.items().rend(); ++it)
            if (!it->read) unread.push_back(&*it);
        std::stable_sort(unread.begin(), unread.end(), [](const ReadingItem* a, const ReadingItem* b) { return a->added < b->added; });
        if (unread.size() > 3) unread.resize(3);
        for (const ReadingItem* item : unread)
            day.read.push_back({item->url, reading_page::shown_title(*item), reading_minutes(item->words)});
        return day;
    };
}

// ==================== FEEDS ====================
// The page's own reload keeps filter and scroll position and waits while something is typed into the address field.
void feeds_reload(Impl* impl, WKWebView* except) {
    for (WKWebView* wv : impl->tabs)
        if (wv != except && shows(wv, "perow://feeds"))
            p3::eval_js(wv, builtin_answers::only_builtin("window.__feedsReload?window.__feedsReload():location.reload()"));
}
// Why nothing was added, or the feeds to choose from: the page reads it from its address (feeds_page.hpp).
void feeds_answer(WKWebView* wv, const std::string& typed, const std::string& error,
                  const std::vector<std::pair<std::string, std::string>>& choices) {
    load(wv, feeds::result_address(typed, error, choices));
}

// perow://feeds (feed_fetch.hpp): feeds are loaded on a worker thread; afterwards every open feeds page is loaded again.
// Everything the page posts is checked again here.
void feeds_message(HoreyeusBaseMacController* c, WKWebView* sender, const std::string& msg) {
    Impl* impl = c.impl;
    const std::string root = UserConfig::data_root_dir();
    const size_t colon = msg.find(':');
    const size_t index = impl->index_of(sender);
    if (colon == std::string::npos || index >= impl->tabs.size()) return;
    const std::string what = msg.substr(0, colon + 1);
    std::string value = msg.substr(colon + 1);
    const bool marked = what == "feed-add:" && feeds::fetch::take_mark(value);  // not typed by the user
    const bool address = !feeds::fetch::clean_address(value).empty();
    if (what == "feed-remove:") {
        if (!address) return;
        toast(impl, feeds::remove(root, value));
        feeds_reload(impl, nil);
        return;
    }
    if (what == "feed-read:") {  // {"url":..,"id":..}
        std::map<std::string, std::string> f;
        if (value.size() > 16384 || !p3::json_members(value, f)) return;
        const std::string url = f["url"], id = f["id"];
        if (feeds::fetch::clean_address(url).empty() || id.empty() || id.size() > 2048) return;
        feeds::mark_read(root, url, id);
        return;
    }
    if (what == "feed-read-all:") {  // one feed's address, or nothing for all feeds
        if (!value.empty() && !address) return;
        feeds::mark_read(root, value, std::string());
        feeds_reload(impl, nil);
        return;
    }
    if (what != "feed-add:" && !(what == "feeds-refresh:" && (value == "auto" || value == "now"))) return;
    const bool isolated = impl->tab_isolated[index], tor_tab = impl->tab_tor[index];
    feeds::fetch::Policy policy;
    policy.user_agent = impl->build_user_agent();
    policy.tor = impl->config.tor_whole_browser || tor_tab;  // no Tor route on this system: nothing is loaded then
    policy.private_tab = policy.tor || isolated;
    policy.rules = impl->config;
    policy.stop = feeds::fetch::stop_flag();
    const bool may_load = feeds::fetch::tab_may_load(impl->config.tor_whole_browser, isolated, tor_tab);
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    auto alive = impl->alive;
    __weak HoreyeusBaseMacController* weak = c;
    if (what == "feed-add:") {
        if (!may_load) { feeds_answer(sender, value, feeds::fetch::kNormalTab, {}); return; }
        const uint64_t id = tab_extra(sender).tab_id;
        std::thread([weak, alive, id, root, value, policy, now, marked]() {
            feeds::fetch::Added res;
            if (!feeds::fetch::tor_ready(policy)) res.error = feeds::fetch::kTorNotReady;
            else res = feeds::fetch::add_address(root, value, policy, now, {}, marked);
            dispatch_async(dispatch_get_main_queue(), ^{
                HoreyeusBaseMacController* me = weak;
                if (!me || !alive || !alive->load() || res.stopped) return;
                // The asking tab gets an answer only while it still shows the feeds page.
                WKWebView* t = tab_by_id(me.impl, id);
                if (!shows(t, "perow://feeds")) t = nil;
                if (!res.error.empty() || !res.choices.empty()) {
                    if (t) feeds_answer(t, value, res.error, res.choices);
                    return;
                }
                feeds_reload(me.impl, t);
                if (t)  // the field still holds what was just added: no waiting for it to lose the focus
                    p3::eval_js(t, builtin_answers::only_builtin("var q=document.getElementById('fd-url');if(q&&q.value.trim()===" +
                                   p3::js_lit(value) + ")location.reload();else window.__feedsReload?window.__feedsReload():location.reload()"));
            });
        }).detach();
        return;
    }
    std::vector<std::string> urls = feeds::fetch::wanted(feeds::feeds(root), g_feed_tried, value == "auto", now);
    urls.erase(std::remove_if(urls.begin(), urls.end(), [](const std::string& u) { return g_feed_in_flight.count(u) != 0; }),
               urls.end());
    if (urls.empty()) return;
    if (!may_load) { feeds_answer(sender, std::string(), feeds::fetch::kNormalTab, {}); return; }
    if (!feeds::fetch::tor_ready(policy)) {  // nothing is loaded; a result page does not ask again by itself
        feeds_answer(sender, std::string(), feeds::fetch::kTorNotReady, {});
        return;
    }
    for (const std::string& u : urls) { g_feed_tried[u] = now; g_feed_in_flight.insert(u); }
    std::thread([weak, alive, root, urls, policy]() {
        const std::vector<std::string> left = feeds::fetch::refresh(root, urls, policy);
        dispatch_async(dispatch_get_main_queue(), ^{
            HoreyeusBaseMacController* me = weak;
            if (!me || !alive || !alive->load()) return;
            for (const std::string& u : urls) g_feed_in_flight.erase(u);
            for (const std::string& u : left) g_feed_tried.erase(u);  // stopped: still due
            feeds_reload(me.impl, nil);
        });
    }).detach();
}

// The shown tab is a website that is neither private nor an app of its own.
bool ordinary_web(Impl* impl) {
    const size_t i = impl->active_index();
    return i < impl->tabs.size() && !p3::tab_private(impl, i) && !p3::tab_is_goudp(impl, i) &&
           p3::is_web(shown_address(impl, impl->tabs[i]));
}

// "Add this page's feed" (Quick find): the feed the website on screen names. Asked in a script world of its own, which
// the page cannot change.
void add_page_feed(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    if (!ordinary_web(impl)) return;
    WKWebView* wv = impl->active_view();
    const std::string page = p3::url_of(wv);
    __weak HoreyeusBaseMacController* weak = c;
    __weak WKWebView* weak_view = wv;
    auto alive = impl->alive;
    [wv evaluateJavaScript:p3::nss(feeds::fetch::page_feed_script()) inFrame:nil inContentWorld:[WKContentWorld defaultClientWorld]
         completionHandler:^(id result, NSError* error) {
             HoreyeusBaseMacController* me = weak;
             WKWebView* view = weak_view;
             if (!me || !view || !alive || !alive->load() || error || ![result isKindOfClass:[NSString class]]) return;
             // The link counts only while the page that answered is still shown.
             if (me.impl->active_view() != view || p3::url_of(view) != page) return;
             const std::string link = feeds::fetch::clean_address(p3::stdstr((NSString*)result));  // a public page may not name a local address
             if (link.empty() || !feeds::fetch::redirect_allowed(page, link, false)) { toast(me.impl, feeds::fetch::kNoFeed); return; }
             open_page(me, "perow://feeds/?add=" + url_encode(link));
         }];
}

// ==================== ALL OPEN TABS (perow://tabs/) ====================
// The tabs of this window in strip order, without `self`, the tab that shows the page.
std::vector<tabs_page::TabRow> tab_rows(Impl* impl, WKWebView* self) {
    std::vector<tabs_page::TabRow> rows;
    const size_t cur = impl->active_index();
    for (size_t i = 0; i < impl->tabs.size(); ++i) {
        WKWebView* wv = impl->tabs[i];
        if (wv == self) continue;
        HoreyeusTabExtra* extra = tab_extra(wv);
        tabs_page::TabRow r;
        r.id = extra.tab_id;
        r.url = impl->life_session_address(wv);
        r.kind = tabs_page::classify(r.url, impl->tab_isolated[i], impl->tab_tor[i] || impl->config.tor_whole_browser,
                                     p3::tab_is_goudp(impl, i));
        r.title = r.kind == tabs_page::Kind::Page ? tabs_page::page_name(r.url)
                  : ui_life::shown_title(p3::stdstr(wv.title), r.url, words("New Tab"));
        r.pinned = impl->tab_pinned[i];
        r.muted = [impl->muted_views containsObject:wv];
        r.unloaded = extra.sleeping || extra.lazy;
        r.playing = [impl->playing_views containsObject:wv];
        r.current = cur < impl->tabs.size() && impl->tabs[cur] == self ? r.id == g_tabs_from : i == cur;
        rows.push_back(tabs_page::private_row(std::move(r)));
    }
    return rows;
}

// The numbers only select among this window's tabs; the tab showing the page is never one of them.
void tabs_message(HoreyeusBaseMacController* c, WKWebView* sender, const std::string& msg) {
    Impl* impl = c.impl;
    auto index_of_id = [impl, sender](uint64_t id) -> size_t {
        WKWebView* wv = tab_by_id(impl, id);
        return wv && wv != sender ? impl->index_of(wv) : impl->tabs.size();
    };
    if (starts(msg, "tabs-select:")) {
        const std::vector<uint64_t> ids = tabs_page::parse_ids(msg.substr(12), 1);
        if (ids.empty()) return;
        const size_t i = index_of_id(ids[0]);
        if (i < impl->tabs.size()) [c selectTabAtIndex:static_cast<NSInteger>(i)];
        else load(sender, "perow://tabs/");  // that tab is gone: a new list drops its row
    } else if (starts(msg, "tabs-close:")) {
        // By number, looked up one at a time: closing changes the list.
        for (const uint64_t id : tabs_page::parse_ids(msg.substr(11))) {
            const size_t i = index_of_id(id);
            if (i < impl->tabs.size()) [c closeTabAtIndex:static_cast<NSInteger>(i)];
        }
    } else if (starts(msg, "tabs-bookmark:")) {
        const tabs_page::SavePayload save = tabs_page::parse_save_payload(msg.substr(14));
        if (!save.ok) return;
        size_t saved = 0, already = 0;
        for (auto id = save.ids.rbegin(); id != save.ids.rend(); ++id) {  // new bookmarks go first: keeps the list order
            const size_t i = index_of_id(*id);
            if (i >= impl->tabs.size() || p3::tab_private(impl, i) || p3::tab_is_goudp(impl, i)) continue;
            const std::string url = impl->life_session_address(impl->tabs[i]);
            if (!p3::is_web(url)) continue;
            if (impl->bookmarks.find_equivalent(url)) { ++already; continue; }
            const std::string title = p3::stdstr(impl->tabs[i].title);
            impl->bookmarks.add_or_update_page(url, title == "New Tab" ? std::string() : title);
            impl->bookmarks.move_to_folder(url, save.folder);
            ++saved;
        }
        if (saved) impl->bookmarks_changed();
        toast(impl, tabs_page::saved_message(saved, already));
    }
}

void show_tabs_page(HoreyeusBaseMacController* c) {
    WKWebView* cur = c.impl->active_view();
    if (cur && !shows(cur, "perow://tabs")) g_tabs_from = tab_extra(cur).tab_id;
    [c openPageTab:@"perow://tabs/" reusing:@[@"perow://tabs"]];
}

// ==================== BOOKMARKS: MANY AT ONCE ====================
// Many bookmarks or a whole folder at once (bookmarks_bulk.hpp): one message, one save, one reload.
void bookmarks_bulk_message(HoreyeusBaseMacController* c, const std::string& payload) {
    Impl* impl = c.impl;
    const auto request = bookmarks_bulk::parse(payload);
    if (!request) return;
    const bookmarks_bulk::Outcome done = bookmarks_bulk::apply(impl->bookmarks, *request);
    for (const auto& url : done.removed) [c forgetBookmarkIconForUrl:url];
    impl->bookmarks_changed();
    p3::reload_pages(impl, "perow://bookmarks");
    toast(impl, done.message);
}

// ==================== PROFILES ====================
std::string profile_name() {
    return profiles_gtk::is_main(profiles::active_id()) ? std::string() : profiles::active_name();
}
// Main looks as before; another profile's window says which one it is.
void retitle(NSWindow* window) {
    const std::string name = profile_name();
    if (!window || name.empty()) return;
    window.title = p3::nss(profiles_gtk::titled(ui_i18n::say("PEROW // by roman a. s. arco"), profiles::active_id(), name));
    window.titleVisibility = NSWindowTitleVisible;
}
// Create, rename, delete and open of perow://profiles (profiles_gtk.hpp). The page loads itself again after each.
void profiles_message(Impl* impl, const std::string& msg) {
    const size_t colon = msg.find(':');
    std::map<std::string, std::string> f;
    if (colon == std::string::npos || msg.size() > 1024 || !p3::json_members(msg.substr(colon + 1), f)) return;
    toast(impl, profiles_gtk::handle(msg.substr(0, colon + 1), f["id"], f["name"]));
    retitle(impl->window);
}
// What a deleted profile stored in the keychain (the keys of the AI companion) goes with it.
void set_keyring_erase() {
    profiles::keyring_erase() = [](const std::string& account) {
        NSDictionary* query = @{(__bridge id)kSecClass: (__bridge id)kSecClassGenericPassword,
                                (__bridge id)kSecAttrService: @"org.horeyeus.ai",
                                (__bridge id)kSecAttrAccount: p3::nss(account)};
        return SecItemDelete((__bridge CFDictionaryRef)query) == errSecSuccess;
    };
}

// ==================== USER SCRIPTS ====================
// Marks our scripts among those of a view, so they can be replaced and nothing else is touched.
constexpr const char* kScriptMark = "/*perow-user-script*/\n";
std::filesystem::file_time_type g_scripts_seen{};
bool g_scripts_tor = false;

// The change mark another window renames into place after a change (gtk_user_scripts::tell_windows).
std::filesystem::file_time_type scripts_mark() {
    std::error_code ec;
    const auto at = std::filesystem::last_write_time(gtk_user_scripts::changed_mark(UserConfig::data_root_dir()), ec);
    return ec ? std::filesystem::file_time_type{} : at;
}
bool may_script(Impl* impl, size_t i) {
    return i < impl->tabs.size() && gtk_user_scripts::may_run(p3::tab_is_goudp(impl, i), impl->tab_isolated[i], impl->tab_tor[i],
                                                              impl->config.tor_whole_browser);
}
// Gives the view the scripts that are on, in place of those it had. `may`: an ordinary tab; any other gets none.
void attach_scripts(WKUserContentController* ucc, bool may) {
    NSString* mark = [NSString stringWithUTF8String:kScriptMark];
    NSArray<WKUserScript*>* held = [ucc.userScripts copy];
    bool had = false;
    for (WKUserScript* s in held) had = had || [s.source hasPrefix:mark];
    if (had) {
        [ucc removeAllUserScripts];
        for (WKUserScript* s in held)
            if (![s.source hasPrefix:mark]) [ucc addUserScript:s];
    }
    if (!may) return;
    for (const user_scripts::Script& s : user_scripts::all(UserConfig::data_root_dir())) {
        gtk_user_scripts::Ready ready;
        if (!gtk_user_scripts::prepare(s, ready)) continue;
        WKUserScript* script = [[WKUserScript alloc] initWithSource:p3::nss(kScriptMark + builtin_answers::injected_script(ready))
                                                      injectionTime:WKUserScriptInjectionTimeAtDocumentStart
                                                   forMainFrameOnly:YES];
        [ucc addUserScript:script];
    }
}
void rebuild_scripts(Impl* impl) {
    g_scripts_seen = scripts_mark();
    g_scripts_tor = impl->config.tor_whole_browser;
    for (size_t i = 0; i < impl->tabs.size(); ++i)
        attach_scripts(impl->tabs[i].configuration.userContentController, may_script(impl, i));
}
void scripts_message(Impl* impl, WKWebView* sender, const std::string& msg) {
    const gtk_user_scripts::Request request = gtk_user_scripts::parse_message(msg);
    if (request.kind == gtk_user_scripts::Request::None) return;
    const std::string why = gtk_user_scripts::apply(UserConfig::data_root_dir(), request);
    // The page says itself when a switch or Remove failed; for Add the reason is only known here.
    if (request.kind == gtk_user_scripts::Request::Add) toast(impl, why);
    rebuild_scripts(impl);
    load(sender, "perow://scripts/");
}

bool may_bookmarklet(Impl* impl) {
    const size_t i = impl->active_index();
    if (i >= impl->tabs.size()) return false;
    return gtk_user_scripts::may_start(p3::url_of(impl->tabs[i]), p3::tab_is_goudp(impl, i), impl->tab_isolated[i], impl->tab_tor[i],
                                       impl->config.tor_whole_browser);
}
// A bookmarklet: run once on the shown website, and only there.
void run_bookmarklet(Impl* impl, const std::string& id) {
    WKWebView* wv = impl->active_view();
    if (!may_bookmarklet(impl) || wv.loading) return;  // while loading the address names a page that is not shown yet
    for (const user_scripts::Script& s : gtk_user_scripts::bookmarklets(UserConfig::data_root_dir(), true))
        if (s.id == id) {
            p3::eval_js(wv, "if(location.protocol==='http:'||location.protocol==='https:'){\n" + s.code + "\n}");
            return;
        }
}

// "Add", after the press: the page's text is read now and stored as a new script, which is off. Only a text page with a
// user script header: never a bookmarklet.
void add_script_page(HoreyeusBaseMacController* c, uint64_t tab, const std::string& url) {
    Impl* impl = c.impl;
    WKWebView* wv = tab_by_id(impl, tab);
    if (!wv || p3::url_of(wv) != url || !may_script(impl, impl->index_of(wv))) return;
    __weak HoreyeusBaseMacController* weak = c;
    auto alive = impl->alive;
    NSString* read = @"(function(){var p=document.body&&document.body.firstElementChild,s=p&&p.tagName==='PRE'?p.textContent:'';"
                     @"return JSON.stringify({t:String(document.contentType),n:s.length,s:s.length>512000?'':s});})()";
    [wv evaluateJavaScript:read inFrame:nil inContentWorld:[WKContentWorld defaultClientWorld]
         completionHandler:^(id result, NSError* error) {
             HoreyeusBaseMacController* me = weak;
             if (!me || !alive || !alive->load() || error || ![result isKindOfClass:[NSString class]]) return;
             passkeys::Json j;
             const std::string answer = p3::stdstr((NSString*)result);
             const passkeys::Json *type = nullptr, *text = nullptr;
             if (answer.size() <= 6 * gtk_user_scripts::kMaxBytes + 256 && passkeys::json_parse(answer, j, 2)) {
                 type = j.find("t");
                 text = j.find("s");
             }
             std::string problem, id;
             if (!type || !text || !type->is_string() || !text->is_string() || !gtk_user_scripts::text_type(type->string))
                 problem = gtk_user_scripts::kUnreadable;
             else if (text->string.empty() || text->string.size() > gtk_user_scripts::kMaxBytes)
                 problem = text->string.empty() ? gtk_user_scripts::kUnreadable : gtk_user_scripts::kTooLarge;
             else
                 problem = user_scripts::add(UserConfig::data_root_dir(), text->string, id, user_scripts::Take::HeaderOnly);
             if (!problem.empty()) { toast(me.impl, problem); return; }
             gtk_user_scripts::tell_windows(UserConfig::data_root_dir());
             user_scripts::just_added() = id;  // before the page of scripts is drawn
             rebuild_scripts(me.impl);
             open_page(me, "perow://scripts/");
         }];
}
// The shown tab is a ".user.js" page that may be added: never in an isolated or Tor tab.
bool on_script_page(Impl* impl) {
    const size_t i = impl->active_index();
    return may_script(impl, i) && gtk_user_scripts::user_js_address(p3::url_of(impl->tabs[i]));
}

// ==================== WEBSITE APPS: THE PAGE perow://apps/ ====================
std::filesystem::path apps_folder() { return mac_app::apps_folder(std::getenv("HOME")); }

// Another window of an app, in this profile. The address goes through the environment (start_url.hpp).
void open_app(Impl* impl, const std::string& url) {
    std::vector<std::string> args = program_args();
    args.push_back("--app");
    if (!app_window::valid_address(url) || !start_url::spawn_detached(program_path(), args, url))
        toast(impl, "Could not open a new window.");
}

// The website's icon as a square of 128 pixels, a size an .icns file has a place for.
std::string icon_png(NSImage* image) {
    if (!image) return std::string();
    NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
                                                                    pixelsWide:128
                                                                    pixelsHigh:128
                                                                 bitsPerSample:8
                                                               samplesPerPixel:4
                                                                      hasAlpha:YES
                                                                      isPlanar:NO
                                                                colorSpaceName:NSCalibratedRGBColorSpace
                                                                   bytesPerRow:0
                                                                  bitsPerPixel:0];
    if (!rep) return std::string();
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [image drawInRect:NSMakeRect(0, 0, 128, 128) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    [NSGraphicsContext restoreGraphicsState];
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return png ? std::string(static_cast<const char*>(png.bytes), png.length) : std::string();
}

// "Keep me signed in on this website": the site goes on the list of "Stay signed in", as on Linux.
void keep_signed_in(Impl* impl, app_window::PageStep& step) {
    // The app of a website with the rule "iso" or "tor" keeps no sign-in: the website is not put on the list.
    const std::string rule = site_modes::mode_for_address(impl->site_rules, step.keep_url, impl->account.api_origin,
                                                          impl->config.tor_whole_browser);
    if (rule == "iso" || rule == "tor") {
        step.toast = "Isolated tabs always forget your sign-ins.";
    } else if (!step.keep_url.empty() && !impl->config.tor_whole_browser) {
        const std::string site = site_modes::base_domain(PrivacyManager::extract_site_host(step.keep_url));
        const std::string path = impl->config.config_path();
        const bool saved = kept_cookies::set_site(impl->config, impl->privacy, path, site, true);
        if (!saved || !kept_cookies::is_on(impl->config, impl->privacy, path, site)) step.toast = kept_cookies::kListNotSaved;
    }
}

// One message of the page (app_window::page_message), then what macOS adds: the app in ~/Applications.
void apps_message(HoreyeusBaseMacController* c, WKWebView* sender, const std::string& msg) {
    Impl* impl = c.impl;
    std::map<std::string, std::string> fields;
    std::string icon;
    if (starts(msg, "app-create:")) {
        if (msg.size() > 8192 || !p3::json_members(msg.substr(11), fields)) return;
        // The icon the website shows in an open tab goes into the app.
        const std::string host = favicon_cache::host_of(fields["url"]);
        for (size_t i = 0; i < impl->tabs.size() && icon.empty() && !host.empty(); ++i) {
            WKWebView* wv = impl->tabs[i];
            if (p3::tab_private(impl, i) || p3::tab_is_goudp(impl, i) || favicon_cache::host_of(p3::url_of(wv)) != host) continue;
            icon = icon_png([impl->tab_icons objectForKey:wv]);
        }
    }
    app_window::PageStep step = app_window::page_message(msg, fields, icon);
    keep_signed_in(impl, step);
    if (step.created) {
        const std::string url = step.open_url;
        bool linked = false;
        for (const site_apps::App& a : site_apps::list())
            if (a.url == url) linked = mac_app::write_bundle(apps_folder(), a, program_path(), icon);
        if (!linked) {
            toast(impl, site_apps::kNotWritten);
        } else {
            __weak HoreyeusBaseMacController* weak = c;
            impl->show_toast_action(words(step.toast), words("Open"), [weak, url]() {
                HoreyeusBaseMacController* me = weak;
                if (me && me.impl) open_app(me.impl, url);
            }, 8000);
        }
    } else if (!step.open_url.empty()) {
        open_app(impl, step.open_url);
    } else {
        if (starts(msg, "app-remove:") && step.reload) mac_app::remove_bundle(apps_folder(), msg.substr(11), profiles::active_id());
        toast(impl, step.toast);
    }
    if (step.reload && shows(sender, "perow://apps") && impl->index_of(sender) < impl->tabs.size())
        load(sender, "perow://apps/");  // an empty form, the list as it is now
}

// "Make this website an app": where it leads, or "" when it is not offered for the shown tab.
std::string app_add_address(Impl* impl) {
    const size_t i = impl->active_index();
    if (i >= impl->tabs.size()) return std::string();
    WKWebView* wv = impl->tabs[i];
    const std::string url = shown_address(impl, wv);
    if (!p3::is_web(url)) return std::string();
    return app_window::add_address(url, p3::stdstr(wv.title), p3::tab_private(impl, i) || p3::tab_is_goudp(impl, i));
}

// ==================== WEBSITE APPS: THE WINDOW ("--app=") ====================
// One website, no tab strip and no toolbar: the window's title bar holds the title, and the address line (app_window.hpp)
// appears above the page while the page is not the app's website. A pop-up of the website (a sign-in) is a tab of this
// window that covers the app until it closes; every other new tab is a normal window.
std::string g_app_name;
NSView* g_line = nil;
NSTextField* g_line_part[4] = {nil, nil, nil, nil};  // "Not secure", what is wrong, host, address
NSTimer* g_app_timer = nil;

void make_address_line(Impl* impl) {
    if (g_line || !impl->top_bar || !impl->root_view) return;
    const ThemePalette p = impl->config.palette();
    g_line = [[NSView alloc] initWithFrame:NSZeroRect];
    g_line.translatesAutoresizingMaskIntoConstraints = NO;
    g_line.wantsLayer = YES;
    g_line.layer.backgroundColor = hy_color(p.bar).CGColor;
    g_line.hidden = YES;
    NSColor* const colors[4] = {[NSColor systemRedColor], hy_color(p.muted), hy_color(p.fg), hy_color(p.muted)};
    NSStackView* row = [[NSStackView alloc] initWithFrame:NSZeroRect];
    row.orientation = NSUserInterfaceLayoutOrientationHorizontal;
    row.spacing = 10;
    row.translatesAutoresizingMaskIntoConstraints = NO;
    for (int k = 0; k < 4; ++k) {
        NSTextField* t = [NSTextField labelWithString:@""];
        t.textColor = colors[k];
        t.font = [NSFont systemFontOfSize:13];
        // The end of the host is never cut away: a host too long for the line loses its front.
        t.lineBreakMode = k == 2 ? NSLineBreakByTruncatingHead : NSLineBreakByTruncatingTail;
        [t setContentCompressionResistancePriority:(k == 3 ? NSLayoutPriorityDefaultLow - 1 : NSLayoutPriorityDefaultLow)
                                    forOrientation:NSLayoutConstraintOrientationHorizontal];
        [row addArrangedSubview:t];
        g_line_part[k] = t;
    }
    [g_line addSubview:row];
    [impl->root_view addSubview:g_line];
    [NSLayoutConstraint activateConstraints:@[
        [g_line.leadingAnchor constraintEqualToAnchor:impl->top_bar.leadingAnchor],
        [g_line.trailingAnchor constraintEqualToAnchor:impl->top_bar.trailingAnchor],
        [g_line.topAnchor constraintEqualToAnchor:impl->top_bar.topAnchor],
        [g_line.bottomAnchor constraintEqualToAnchor:impl->top_bar.bottomAnchor],
        [row.leadingAnchor constraintEqualToAnchor:g_line.leadingAnchor constant:12],
        [row.trailingAnchor constraintLessThanOrEqualToAnchor:g_line.trailingAnchor constant:-12],
        [row.centerYAnchor constraintEqualToAnchor:g_line.centerYAnchor],
    ]];
}

}  // namespace

// ==================== ENTRY POINTS ====================
bool app() { return app_window::active(); }

void window_setup(NSWindow* window) {
    if (app()) {
        const std::string name = "PerowApp-" + std::to_string(std::hash<std::string>{}(app_window::state().address));
        [window setFrameAutosaveName:@""];
        [window setFrameAutosaveName:p3::nss(name)];
        window.titleVisibility = NSWindowTitleVisible;
    }
    retitle(window);
}

NSArray<NSString*>* window_args(NSString* url) {
    const std::string profile = profiles::profile_option(profiles::active_id());  // "" for Main
    return profile.empty() ? @[url] : @[p3::nss(profile), url];
}

bool app_open(HoreyeusBaseMacController* c) {
    if (!app()) return false;
    const std::string address = app_window::state().address;
    site_apps::App entry;
    g_app_name = site_apps::find_in(site_apps::applications_dir(), address, profiles::active_id(), entry)
                     ? entry.name : app_window::bare_host(app_window::web(address).host);
    open_page(c, address);
    return true;
}

void start(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    if (!impl) return;
    set_day_source(impl);
    set_keyring_erase();
    if (!app()) return;
    make_address_line(impl);
    // The page changes its address and title without a navigation, so the window is looked at twice a second.
    __weak HoreyeusBaseMacController* weak = c;
    g_app_timer = [NSTimer scheduledTimerWithTimeInterval:0.5 repeats:YES block:^(NSTimer* timer) {
        HoreyeusBaseMacController* me = weak;
        if (!me) { [timer invalidate]; return; }
        app_refresh(me);
    }];
    app_refresh(c);
}

void stop() {
    [g_app_timer invalidate];
    g_app_timer = nil;
    home_day::source() = nullptr;
    feeds::fetch::stop_all();
}

void app_refresh(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    if (!app() || !impl || impl->tabs.empty() || !impl->window) return;
    WKWebView* cur = impl->active_view();
    const std::string address = app_window::state().address, shown = shown_address(impl, cur);
    const app_window::Facts f = app_window::facts(address, shown, p3::view_shows_error_page(cur), cur != impl->tabs.front());
    const std::string page_title = p3::stdstr(cur.title);
    NSString* title = p3::nss(app_window::title(address, g_app_name, shown, page_title == "New Tab" ? std::string() : page_title,
                                                words("Unknown address")));
    if (![impl->window.title isEqualToString:title]) impl->window.title = title;
    // No tab strip, toolbar, bookmarks bar or command line; put back here after anything that shows one again.
    impl->top_bar.hidden = YES;
    impl->tab_strip.hidden = YES;
    impl->strip_line.hidden = YES;
    impl->strip_h.constant = 0;
    impl->strip_w.constant = 0;
    impl->bm_bar.hidden = YES;
    impl->bm_h.constant = 0;
    impl->cmd_field.hidden = YES;
    impl->cmd_h.constant = 0;
    const bool line = f.show && !impl->in_media_fs;
    impl->bar_h.constant = line ? 28 : 0;
    g_line.hidden = !line;
    if (!line) return;
    const std::string part[4] = {f.not_secure ? words("Not secure") : std::string(), f.words.empty() ? std::string() : words(f.words),
                                 f.host.empty() ? words("Unknown address") : f.host, f.address};
    for (int k = 0; k < 4; ++k) {
        g_line_part[k].stringValue = p3::nss(part[k]);
        g_line_part[k].hidden = part[k].empty();
    }
}

static void open_outside(Impl* impl, const std::string& url, bool wants_private) {
    const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    toast(impl, app_window::open_outside(url.empty() ? impl->config.new_tab_url() : url, wants_private, [](const std::string& u) {
        return start_url::spawn_detached(program_path(), program_args(), u);
    }, now));
}

bool app_takes_tab(HoreyeusBaseMacController* c, const std::string& url, bool wants_private) {
    if (!app() || c.impl->tabs.empty()) return false;
    open_outside(c.impl, url, wants_private);
    return true;
}

bool app_close_popup(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    if (!app() || impl->tabs.size() < 2 || impl->active_view() == impl->tabs.front()) return false;
    [c closeTabAtIndex:static_cast<NSInteger>(impl->active_index())];
    return true;
}

bool app_last_tab(HoreyeusBaseMacController* c, NSInteger index) {
    if (!app() || c.impl->tabs.size() != 1 || index != 0) return false;
    [c.impl->window performClose:nil];
    return true;
}

bool app_link_leaves(HoreyeusBaseMacController* c, WKWebView* wv, WKNavigationAction* action) {
    Impl* impl = c.impl;
    if (!app() || action.navigationType != WKNavigationTypeLinkActivated || impl->index_of(wv) >= impl->tabs.size()) return false;
    const bool new_window = action.targetFrame == nil;
    if (!new_window && !action.targetFrame.mainFrame) return false;
    const std::string target = p3::stdstr(action.request.URL.absoluteString);
    if (!app_window::leaves(app_window::state().address, shown_address(impl, wv), target, app_window::Nav::Link, new_window)) return false;
    open_outside(impl, target, false);
    return true;
}

bool message(HoreyeusBaseMacController* c, WKWebView* wv, const std::string& msg, const std::string& source) {
    Impl* impl = c.impl;
    if (!impl || !wv) return false;
    auto on = [&source](const char* page) { return starts(source, page); };
    // The start page's to-do list and articles (home_day.hpp). The answer holds the list: only for the start page.
    if ((starts(msg, "todo-") || starts(msg, "home-article-")) && on("perow://home")) {
        const home_day::Answer answer = home_day::handle(UserConfig::data_root_dir(), msg, std::time(nullptr));
        if (!answer.script.empty()) p3::eval_js(wv, builtin_answers::only_builtin(answer.script));
        return true;
    }
    if ((starts(msg, "feed-") || starts(msg, "feeds-")) && on("perow://feeds")) { feeds_message(c, wv, msg); return true; }
    if (starts(msg, "bookmarks-bulk:") && on("perow://bookmarks")) { bookmarks_bulk_message(c, msg.substr(15)); return true; }
    if (starts(msg, "profile-") && on("perow://profiles")) { profiles_message(impl, msg); return true; }
    if (starts(msg, "tabs-") && on("perow://tabs")) { tabs_message(c, wv, msg); return true; }
    if (starts(msg, "app-") && on("perow://apps")) { apps_message(c, wv, msg); return true; }
    if (starts(msg, "script-") && on("perow://scripts")) { scripts_message(impl, wv, msg); return true; }
    return false;
}

bool serve(HoreyeusBaseSchemeHandler* h, WKWebView* wv, id<WKURLSchemeTask> task, const std::string& host) {
    Impl* impl = h.impl;
    if (!impl) return false;
    if (host == "home") {  // the page itself is built by the caller
        const size_t i = impl->index_of(wv);
        g_home_private = i >= impl->tabs.size() || p3::tab_private(impl, i) || p3::tab_is_goudp(impl, i);
        return false;
    }
    if (host != "tabs") return false;
    p3::send_html(impl, task, tabs_page::tabs_page_html(tab_rows(impl, wv), &impl->config));
    return true;
}

void add_user_scripts(WKUserContentController* ucc, const UserConfig& config, bool isolated, bool tor_tab) {
    attach_scripts(ucc, gtk_user_scripts::may_run(false, isolated, tor_tab, config.tor_whole_browser));
}

void before_load(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    if (impl && (scripts_mark() != g_scripts_seen || impl->config.tor_whole_browser != g_scripts_tor)) rebuild_scripts(impl);
}

// A ".user.js" page: offered once it is read.
void on_finish(HoreyeusBaseMacController* c, WKWebView* wv) {
    Impl* impl = c.impl;
    app_refresh(c);
    if (!impl || wv != impl->active_view() || !on_script_page(impl)) return;
    const uint64_t tab = tab_extra(wv).tab_id;
    const std::string url = p3::url_of(wv);
    __weak HoreyeusBaseMacController* weak = c;
    impl->show_toast_action(words(gtk_user_scripts::kAskText), words("Add"), [weak, tab, url]() {
        HoreyeusBaseMacController* me = weak;
        if (me && me.impl) add_script_page(me, tab, url);
    }, 15000);
}

bool run_action(HoreyeusBaseMacController* c, const std::string& action) {
    Impl* impl = c.impl;
    if (app()) {  // actions that need the tab strip or the toolbar an app window does not have
        static const char* const kNone[] = {"tab_switcher", "tab_search", "palette", "focus_url", "split", "tabs_page", "reopen_tab",
                                            "reopen_window", "recently_closed", "pin_tab", "bookmarks_bar", "menu", "move_tab_left",
                                            "move_tab_right", "ai_panel", "close_other_tabs", "close_tabs_right", "duplicate_tab",
                                            "reading_list", "notes", "new_iso_tab", "new_tor_tab",
                                            "side_panel"};  // its button and menu row are not there either
        for (const char* none : kNone)
            if (action == none) { toast(impl, app_window::kNoSwitch); return true; }
    }
    if (action == "tabs_page") show_tabs_page(c);
    else if (action == "feeds") [c openPageTab:@"perow://feeds/" reusing:@[@"perow://feeds"]];
    else if (action == "profiles") [c openPageTab:@"perow://profiles/" reusing:@[@"perow://profiles"]];
    else if (action == "make_app") {
        const std::string address = app_add_address(impl);
        if (!address.empty()) open_page(c, address);
    }
    else if (action == "add_page_feed") add_page_feed(c);
    else if (action == "add_user_script") {
        if (on_script_page(impl)) add_script_page(c, tab_extra(impl->active_view()).tab_id, p3::url_of(impl->active_view()));
    }
    else if (starts(action, "run_script:")) run_bookmarklet(impl, action.substr(11));
    else return false;
    return true;
}

void palette_rows(HoreyeusBaseMacController* c, bool fresh, const std::function<void(const std::string&, const std::string&)>& add) {
    Impl* impl = c.impl;
    if (may_bookmarklet(impl))
        for (const user_scripts::Script& s : gtk_user_scripts::bookmarklets(UserConfig::data_root_dir(), fresh))
            add(words("Run: " + s.name), "run_script:" + s.id);
    if (on_script_page(impl)) add(words("Add this user script"), "add_user_script");
    if (ordinary_web(impl)) add(words("Add this page's feed"), "add_page_feed");
    if (!app_add_address(impl).empty()) add(words("Make this website an app"), "make_app");
    add(words("Feeds"), "feeds");
    add(words("User scripts"), "page:perow://scripts/");
    add(words("Profiles"), "profiles");
}

NSString* menu_text(const char* text) { return p3::nss(words(text)); }
NSString* profiles_menu_text() { return p3::nss(words(profiles_gtk::menu_label_for(profiles::active_id(), profile_name()))); }
bool can_make_app(HoreyeusBaseMacController* c) { return !app_add_address(c.impl).empty(); }

}  // namespace mp
}  // namespace horeyeus
