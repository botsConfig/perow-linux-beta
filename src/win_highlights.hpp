// Highlights on web pages on Windows (by roman a. s. arco): the selected text is stored, painted again on every load, and
// listed on perow://highlights/. The store, the scripts and the checks of what a page answers are shared (highlights.hpp,
// gtk_highlights.hpp); the scripts run in a world of their own. Members of BrowserApp::Impl, included inside it.
#pragma once

static constexpr const char* kHlWorld = "perow-highlights";
static constexpr UINT kHlLateTextMs = 1500;

std::map<int, std::string> hl_show_later;  // "Show on the page": the highlight the tab's next load scrolls to

bool hl_private(const WinTab* t) const { return t->isolated || t->tor || config.tor_whole_browser; }
// The key of the website a tab shows, from the engine's own address; "" when nothing may be stored (built-in and error pages).
std::string hl_key(WinTab* t) {
    if (!pt_scriptable(t) || t->internal_doc || p3_on_error_page(t)) return {};
    return highlights::page_key(tab_web_uri(t));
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
void hl_paint(int tab, const std::string& key, std::string scroll_to, bool last) {
    WinTab* t = find_tab_id(tab);
    if (!t || hl_private(t) || hl_key(t) != key) return;
    const std::vector<highlights::Mark> marks = gtk_highlights::marks_of(UserConfig::data_root_dir(), key);
    bool listed = false;
    for (const auto& m : marks) listed = listed || m.id == scroll_to;
    if (!scroll_to.empty() && !listed) {
        set_toast(gtk_highlights::kTextGone);
        scroll_to.clear();
    }
    if (marks.empty()) return;
    std::shared_ptr<bool> ta = t->alive, ia = alive;
    pt_worlds.run(t->webview.Get(), kHlWorld, hl_style_js() + highlights::show_script(marks, scroll_to),
                  [this, tab, ta, ia, key, marks, scroll_to, last](bool has, std::string answer) mutable {
                      if (!*ia || !*ta) return;
                      WinTab* x = find_tab_id(tab);
                      if (!x || hl_key(x) != key) return;
                      std::set<std::string> missing;
                      const bool read = has && gtk_highlights::missing_ids(answer, missing);
                      if (!last) {
                          if (read && !missing.count(scroll_to)) scroll_to.clear();  // scrolled: not a second time
                          kit_later(kHlLateTextMs, [this, tab, ta, ia, key, scroll_to]() {
                              if (*ia && *ta) hl_paint(tab, key, scroll_to, true);
                          });
                          return;
                      }
                      if (!read) return;
                      if (!scroll_to.empty() && missing.count(scroll_to)) set_toast(gtk_highlights::kTextGone);
                      if (!x->reader) highlights::set_missing(UserConfig::data_root_dir(), marks, missing);
                  });
}

// A page finished loading.
void hl_loaded(WinTab* t, bool ok) {
    std::string show;
    const auto it = hl_show_later.find(t->id);
    if (it != hl_show_later.end()) {
        if (t->internal_doc) return;
        show = it->second;
        hl_show_later.erase(it);
    }
    if (!ok || hl_private(t)) return;
    const std::string key = hl_key(t);
    if (!key.empty()) hl_paint(t->id, key, show, false);
}

// The action and the menu entry "Highlight".
void hl_add() {
    if (!cur || !cur->webview) return;
    const std::string key = hl_key(cur);
    const std::string no = gtk_highlights::refusal(hl_private(cur), !key.empty());
    if (!no.empty()) { set_toast(no); return; }
    const int tab = cur->id;
    std::shared_ptr<bool> ta = cur->alive, ia = alive;
    pt_worlds.run(cur->webview.Get(), kHlWorld, highlights::selection_script(), [this, tab, ta, ia, key](bool has, std::string answer) {
        if (!*ia || !*ta) return;
        WinTab* t = find_tab_id(tab);
        if (!t || hl_key(t) != key) return;
        gtk_highlights::Selection s;
        const std::string refused = has ? gtk_highlights::check_answer(answer, s) : std::string(gtk_highlights::kSelectFirst);
        if (!refused.empty()) { set_toast(refused); return; }
        highlights::Mark mark;
        mark.id = gtk_highlights::new_id();
        mark.url = key;
        LPWSTR title = nullptr;
        if (SUCCEEDED(t->webview->get_DocumentTitle(&title)) && title)
            mark.title = gtk_highlights::first_characters(gtk_highlights::one_line(passkeys::sanitize_utf8(to_utf8(title))),
                                                          gtk_highlights::kMaxTitle);
        CoTaskMemFree(title);
        mark.text = s.text;
        mark.before = s.before;
        mark.after = s.after;
        mark.color = "yellow";
        mark.at = static_cast<int64_t>(std::time(nullptr));
        const std::string problem = highlights::add(UserConfig::data_root_dir(), mark);
        if (!problem.empty()) { set_toast(problem); return; }
        hl_paint(tab, key, "", false);
        const std::string id = mark.id;
        show_status_toast_action("Highlighted", "Add a note", [this, id]() { open_tab("perow://highlights/?id=" + url_encode(id), true); }, 7000);
    });
}

// "Highlight" in the menu at a selection.
template <class Add>
void hl_menu(WinTab* src, bool editable, Add add) {
    if (editable || hl_private(src) || hl_key(src).empty()) return;
    add(to_wide(ui_i18n::say("Highlight")), [this](WinTab* x) { select_tab(x); hl_add(); });
}

// ---- perow://highlights/ ----
std::string hl_page(const std::string& url) {
    const std::string dir = UserConfig::data_root_dir();
    std::string open;
    const size_t at = url.find("?id=");
    if (at != std::string::npos)
        for (size_t i = at + 4; i < url.size() && std::isalnum(static_cast<unsigned char>(url[i])); ++i) open.push_back(url[i]);
    return highlights::page_html(config, highlights::read(dir), open, highlights::readable(dir));
}

// A message of that page (the caller has checked the sender). After a failure the page is built again.
void hl_message(WinTab* tab, const std::string& msg) {
    const std::string dir = UserConfig::data_root_dir();
    std::string problem;
    bool again = false;
    auto arg = [&msg](const char* p) { return msg.substr(std::strlen(p)); };
    if (msg.rfind("highlight-note:", 0) == 0 || msg.rfind("highlight-color:", 0) == 0) {
        const bool note = msg.rfind("highlight-note:", 0) == 0;
        const std::string payload = arg(note ? "highlight-note:" : "highlight-color:");
        passkeys::Json j;
        if (payload.size() > 32 * 1024 || !passkeys::json_parse(payload, j, 4) || !j.find("id") || !j.find("value")) return;
        problem = highlights::change(dir, j.get_string("id"), note ? "note" : "color", j.get_string("value"));
    } else if (msg.rfind("highlight-delete:", 0) == 0) {
        if (!gtk_highlights::remove_one(dir, arg("highlight-delete:"))) problem = gtk_highlights::kNotSaved;
    } else if (msg.rfind("highlight-undo:", 0) == 0) {
        problem = gtk_highlights::undo(dir, arg("highlight-undo:"));
    } else if (msg.rfind("highlight-show:", 0) == 0) {
        const std::string mark = arg("highlight-show:");
        const std::string url = gtk_highlights::url_of(dir, mark);
        if (url.empty()) again = true;  // deleted in another window
        else if (WinTab* opened = open_tab(url, true)) {
            if (config.tor_whole_browser) set_toast(gtk_highlights::kPrivateTab);
            else hl_show_later[opened->id] = mark;
        }
    } else if (msg == "highlight-export") {
        const std::string name = gtk_highlights::export_file(dir);
        set_toast(name.empty() ? std::string(gtk_highlights::kNotSaved) : "Saved as " + name);
    } else if (msg == "highlight-delete-all") {
        if (highlights::remove(dir, "*")) {
            gtk_highlights::removed().reset();
            set_toast("All highlights deleted");
            again = true;
        } else {
            problem = gtk_highlights::kNotSaved;
        }
    }
    if (!problem.empty()) { set_toast(problem); again = true; }
    if (again) navigate_tab(tab, tab->url);
}

// "Forget this site".
void hl_forget(const std::string& site) {
    highlights::forget_host(UserConfig::data_root_dir(), site);
    gtk_highlights::removed().reset();  // Undo must not bring a forgotten one back
    for (auto& t : tabs) if (t->url.rfind("perow://highlights", 0) == 0) navigate_tab(t.get(), "perow://highlights/");
}
