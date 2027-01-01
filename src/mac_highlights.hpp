#pragma once
// Highlights on web pages on macOS (by roman a. s. arco): the selected text is stored, painted again on every load, and
// listed on perow://highlights/. The store, the scripts and the checks of what a page answers are shared (highlights.hpp,
// gtk_highlights.hpp); the scripts run in a world of their own. Included by mac_page_tools.hpp.

static constexpr int kHlLateTextMs = 1500;

// The key of the website a tab shows; "" when nothing may be stored (built-in and error pages).
static std::string hl_key(Impl* impl, WKWebView* wv) {
    const std::string url = web_address(impl, wv);
    return url.empty() ? std::string() : highlights::page_key(url);
}

// The highlight colours, once per document. A style element made from a world of the browser's own is not stopped by the
// page's content security policy.
static std::string hl_style_js() {
    return "(function(){if(document.querySelector('style[data-perow-highlights]'))return;var s=document.createElement('style');"
           "s.setAttribute('data-perow-highlights','');s.textContent=" + passkeys::json_quote(highlights::style_sheet()) +
           ";(document.head||document.documentElement).appendChild(s);})();\n";
}

// Colours the stored highlights of the page the tab shows. The first pass asks for a second one (pages that build their
// text late); only the second stores what was not found.
static void hl_paint(HoreyeusBaseMacController* c, WKWebView* wv, const std::string& key, std::string scroll_to, bool last) {
    Impl* impl = c.impl;
    if (!is_tab(impl, wv) || is_private(impl, wv) || hl_key(impl, wv) != key) return;
    const std::vector<highlights::Mark> marks = gtk_highlights::marks_of(UserConfig::data_root_dir(), key);
    bool listed = false;
    for (const auto& m : marks) listed = listed || m.id == scroll_to;
    if (!scroll_to.empty() && !listed) {
        toast(impl, gtk_highlights::kTextGone);
        scroll_to.clear();
    }
    if (marks.empty()) return;
    __weak HoreyeusBaseMacController* weak_c = c;
    __weak WKWebView* weak_wv = wv;
    auto alive = impl->alive;
    run(wv, kHighlightWorld, hl_style_js() + highlights::show_script(marks, scroll_to),
        [weak_c, weak_wv, alive, key, marks, scroll_to, last](bool has, std::string answer) {
            HoreyeusBaseMacController* me = weak_c;
            WKWebView* view = weak_wv;
            if (!me || !view || !alive->load() || !me.impl || hl_key(me.impl, view) != key) return;
            std::set<std::string> missing;
            const bool read = has && gtk_highlights::missing_ids(answer, missing);
            if (!last) {
                const std::string again = read && !missing.count(scroll_to) ? std::string() : scroll_to;  // scrolled: not twice
                later(me, kHlLateTextMs, [weak_wv, key, again](HoreyeusBaseMacController* x) {
                    WKWebView* still = weak_wv;
                    if (still) hl_paint(x, still, key, again, true);
                });
                return;
            }
            if (!read) return;
            if (!scroll_to.empty() && missing.count(scroll_to)) toast(me.impl, gtk_highlights::kTextGone);
            if (![me.impl->reader_views containsObject:view]) highlights::set_missing(UserConfig::data_root_dir(), marks, missing);
        });
}

// A page finished loading.
static void hl_loaded(HoreyeusBaseMacController* c, WKWebView* wv) {
    Impl* impl = c.impl;
    State& st = state_of(impl);
    const std::string key = hl_key(impl, wv);
    std::string show;
    if (NSString* id = [st.show_later objectForKey:wv]) {
        if (!p3::is_web(page_address(impl, wv))) return;  // not the page yet
        show = p3::stdstr(id);
        [st.show_later removeObjectForKey:wv];
    }
    if (!key.empty() && !is_private(impl, wv)) hl_paint(c, wv, key, show, false);
}

// The action and the menu entry "Highlight".
static void hl_add(HoreyeusBaseMacController* c) {
    Impl* impl = c.impl;
    WKWebView* wv = impl->active_view();
    if (!scriptable(impl, wv)) return;
    const std::string key = hl_key(impl, wv);
    const std::string no = gtk_highlights::refusal(is_private(impl, wv), !key.empty());
    if (!no.empty()) { toast(impl, no); return; }
    __weak HoreyeusBaseMacController* weak_c = c;
    __weak WKWebView* weak_wv = wv;
    auto alive = impl->alive;
    run(wv, kHighlightWorld, highlights::selection_script(), [weak_c, weak_wv, alive, key](bool has, std::string answer) {
        HoreyeusBaseMacController* me = weak_c;
        WKWebView* view = weak_wv;
        if (!me || !view || !alive->load() || !me.impl || hl_key(me.impl, view) != key) return;
        Impl* im = me.impl;
        gtk_highlights::Selection s;
        const std::string refused = has ? gtk_highlights::check_answer(answer, s) : std::string(gtk_highlights::kSelectFirst);
        if (!refused.empty()) { toast(im, refused); return; }
        highlights::Mark mark;
        mark.id = gtk_highlights::new_id();
        mark.url = key;
        mark.title = gtk_highlights::first_characters(gtk_highlights::one_line(passkeys::sanitize_utf8(p3::stdstr(view.title))),
                                                      gtk_highlights::kMaxTitle);
        mark.text = s.text;
        mark.before = s.before;
        mark.after = s.after;
        mark.color = "yellow";
        mark.at = static_cast<int64_t>(std::time(nullptr));
        const std::string problem = highlights::add(UserConfig::data_root_dir(), mark);
        if (!problem.empty()) { toast(im, problem); return; }
        hl_paint(me, view, key, "", false);
        const std::string id = mark.id;
        im->show_toast_action(ui_i18n::say("Highlighted"), ui_i18n::say("Add a note"), [weak_c, alive, id]() {
            HoreyeusBaseMacController* x = weak_c;
            if (x && alive->load()) p3::open_tab(x, "perow://highlights/?id=" + url_encode(id), true, false, false);
        }, 7000);
    });
}

// ---- perow://highlights/ ----
bool serve_page(HoreyeusBaseSchemeHandler* h, id<WKURLSchemeTask> task, const std::string& host) {
    Impl* impl = h.impl;
    if (!impl || host != "highlights") return false;
    const std::string url = p3::stdstr(task.request.URL.absoluteString);
    const std::string dir = UserConfig::data_root_dir();
    std::string open;
    const size_t at = url.find("?id=");
    if (at != std::string::npos)
        for (size_t i = at + 4; i < url.size() && std::isalnum(static_cast<unsigned char>(url[i])); ++i) open.push_back(url[i]);
    p3::send_html(impl, task, highlights::page_html(impl->config, highlights::read(dir), open, highlights::readable(dir)));
    return true;
}

// A message of that page. After a failure the page is built again. True: the message was one of these (also when refused).
bool handle_message(HoreyeusBaseMacController* c, WKScriptMessage* message, const std::string& msg, bool trusted,
                    const std::string& source) {
    if (!p3::starts(msg, "highlight-")) return false;
    Impl* impl = c.impl;
    WKWebView* from = message.webView;
    if (!trusted || !p3::starts(source, "perow://highlights") || !is_tab(impl, from)) return true;
    const std::string dir = UserConfig::data_root_dir();
    std::string problem;
    bool again = false;
    auto arg = [&msg](const char* p) { return msg.substr(std::strlen(p)); };
    if (p3::starts(msg, "highlight-note:") || p3::starts(msg, "highlight-color:")) {
        const bool note = p3::starts(msg, "highlight-note:");
        const std::string payload = arg(note ? "highlight-note:" : "highlight-color:");
        passkeys::Json j;
        if (payload.size() > 32 * 1024 || !passkeys::json_parse(payload, j, 4) || !j.find("id") || !j.find("value")) return true;
        problem = highlights::change(dir, j.get_string("id"), note ? "note" : "color", j.get_string("value"));
    } else if (p3::starts(msg, "highlight-delete:")) {
        if (!gtk_highlights::remove_one(dir, arg("highlight-delete:"))) problem = gtk_highlights::kNotSaved;
    } else if (p3::starts(msg, "highlight-undo:")) {
        problem = gtk_highlights::undo(dir, arg("highlight-undo:"));
    } else if (p3::starts(msg, "highlight-show:")) {
        const std::string mark = arg("highlight-show:");
        const std::string url = gtk_highlights::url_of(dir, mark);
        if (url.empty()) {
            again = true;  // deleted in another window
        } else if (WKWebView* opened = p3::open_tab(c, url, true, false, false)) {
            if (impl->config.tor_whole_browser) toast(impl, gtk_highlights::kPrivateTab);
            else [state_of(impl).show_later setObject:p3::nss(mark) forKey:opened];
        }
    } else if (msg == "highlight-export") {
        const std::string name = gtk_highlights::export_file(dir);
        toast(impl, name.empty() ? std::string(gtk_highlights::kNotSaved) : "Saved as " + name);
    } else if (msg == "highlight-delete-all") {
        if (highlights::remove(dir, "*")) {
            gtk_highlights::removed().reset();
            toast(impl, "All highlights deleted");
            again = true;
        } else {
            problem = gtk_highlights::kNotSaved;
        }
    }
    if (!problem.empty()) { toast(impl, problem); again = true; }
    if (again) [from reload];
    return true;
}

// "Forget this site".
void forget_site(HoreyeusBaseMacController* c, const std::string& site) {
    highlights::forget_host(UserConfig::data_root_dir(), site);
    gtk_highlights::removed().reset();  // Undo must not bring a forgotten one back
    p3::reload_pages(c.impl, "perow://highlights");
}
