// Tests of fix fix2_15 (new tab focus, the find bar's selection, a highlight refused late, the memory saver, the
// suggestion list and Tab). Included by tests/test_suite.cpp after the CHECK macro. F14Held, F14Queue, f14_dir, f05_block and
// f05_unblock come from test_shared.hpp.
#include "../src/highlights_api.hpp"
#include "../src/save_later.hpp"
#include "../src/suggest_scope.hpp"
#include "../src/tab_reload.hpp"
#include "test_shared.hpp"
#if defined(__linux__)
#include "../src/gtk_save_later.hpp"
#endif

static std::string f15_source(const char* name) {
    std::ifstream in(fs::path(__FILE__).parent_path().parent_path() / "src" / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static size_t f15_count(const std::string& text, const std::string& part) {
    size_t n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) ++n;
    return n;
}

// The body of a function of browser_ui.cpp: from its first line to the closing brace at the left edge.
static std::string f15_body(const std::string& source, const char* head) {
    const size_t at = source.find(head);
    if (at == std::string::npos) return "";
    const size_t end = source.find("\n}\n", at);
    return end == std::string::npos ? "" : source.substr(at, end - at);
}

static int f15_find_selection() {
    namespace tr = horeyeus::tab_reload;
    const std::string mark = "0.1.3:4-0.1.3:12-8-305419896";
    CHECK(tr::valid_mark(mark), "fix2_15: a mark of digits and separators");
    CHECK(!tr::valid_mark("") && !tr::valid_mark("1';alert(1);'") && !tr::valid_mark(std::string(tr::kMaxMark + 1, '1')),
          "fix2_15: a page cannot put anything else into the script");
    CHECK(tr::selected_js(mark).find("mark()==='" + mark + "')sel=false") != std::string::npos,
          "fix2_15: the selection the search left does not count as selected");
    CHECK(tr::selected_js("").find("sel=false") == std::string::npos && tr::selected_js("x'").find("x'") == std::string::npos &&
              tr::selected_js("").find("getSelection()") != std::string::npos,
          "fix2_15: without a mark every selection counts");
    const std::string loose = tr::found_js("\"pancake\"", false), exact = tr::found_js("\"pancake\"", true);
    CHECK(loose.find("\"pancake\"") != std::string::npos && loose.find("sensitivity:'base'") != std::string::npos &&
              exact.find("sensitivity:'variant'") != std::string::npos,
          "fix2_15: the mark is taken only of the words searched for, with the bar's match case");

    tr::State s;
    s.found = mark;
    tr::choose(s, 60, "https://site.example/", 100);
    CHECK(s.found == mark, "fix2_15: turning the reload on after a search keeps the mark");
    tr::Answer a;
    tr::answer_seen(s, a);
    CHECK(s.found == mark, "fix2_15: a page with nothing of the reader's selected keeps the mark");
    a.selected = true;
    tr::answer_seen(s, a);
    CHECK(s.found.empty(), "fix2_15: once the reader selected something else the mark is forgotten");
    s.found = mark;
    tr::load_started(s, "https://site.example/", false);
    CHECK(s.found.empty(), "fix2_15: another page has no mark");

    const std::string ui = f15_source("browser_ui.cpp"), gtk = f15_source("gtk_tab_reload.hpp");
    CHECK(f15_body(ui, "void BrowserApp::close_find_bar()").find("gtk_tab_reload::find_closed(") != std::string::npos,
          "fix2_15: closing the find bar takes the mark");
    CHECK(gtk.find("ask_js(s.found)") != std::string::npos && gtk.find("tab_reload::selected_js(found)") != std::string::npos,
          "fix2_15: the page is asked with the mark");
    return 0;
}

static int f15_tab_offer() {
    namespace sc = horeyeus::suggest_scope;
    using R = sc::RowType;
    const std::vector<R> offers = {R::OfferHistory, R::OfferBookmarks, R::OfferTabs, R::Normal};
    CHECK(sc::tab_offer("@", -1, offers) == 0, "fix2_15: Tab after @ takes the first offer");
    CHECK(sc::tab_offer(" @h", -1, {R::OfferHistory, R::Normal}) == 0, "fix2_15: also after @h and a leading space");
    CHECK(sc::tab_offer("@", 2, offers) == 2, "fix2_15: the highlighted offer goes first");
    CHECK(sc::tab_offer("@", 3, offers) == -1, "fix2_15: a highlighted page stays with Tab");
    CHECK(sc::tab_offer("word", -1, offers) == -1 && sc::tab_offer("", -1, offers) == -1, "fix2_15: other texts keep Tab");
    CHECK(sc::tab_offer("@x", -1, {R::Normal, R::Nothing}) == -1 && sc::tab_offer("@", 9, offers) == -1,
          "fix2_15: without an offer Tab stays");
    const std::string keys = f15_body(f15_source("browser_ui.cpp"), "gboolean BrowserApp::on_url_key_press(");
    CHECK(keys.find("suggest_scope::tab_offer(") != std::string::npos && keys.find("!(state & GDK_SHIFT_MASK)") != std::string::npos,
          "fix2_15: the address bar asks it, never for Shift+Tab");
    return 0;
}

static int f15_window() {
    const std::string ui = f15_source("browser_ui.cpp");
    const std::string fresh = f15_body(ui, "void BrowserApp::open_new_tab()");
    CHECK(fresh.find("gtk_widget_grab_focus(url_entry_)") != std::string::npos && fresh.find("g_idle_add") == std::string::npos &&
              fresh.find("g_timeout_add") == std::string::npos,
          "fix2_15: a new empty tab focuses the address bar in the same turn");
    CHECK(f15_count(ui, "open_new_tab();") == 7, "fix2_15: Ctrl+T, +, menu, tab strip, page message, :t and an empty workspace use it");
    CHECK(f15_count(ui, "config_.new_tab_url(), true)") == 2,
          "fix2_15: only open_new_tab() and Alt+Enter open the new tab page themselves");
    CHECK(f15_body(ui, "void BrowserApp::load_uri_in_tab(").find("url_new_tab_follow(") != std::string::npos &&
              f15_body(ui, "void BrowserApp::on_load_changed(").find("url_new_tab_follow(") != std::string::npos,
          "fix2_15: a load does not overwrite what was typed into the new tab's bar");
    const std::string show = f15_body(ui, "void BrowserApp::url_suggest_show(");
    const size_t end_closing = show.find("if (url_suggest_closing_) { gtk_widget_hide(url_suggest_pop_)");
    CHECK(end_closing != std::string::npos && end_closing < show.find("gtk_popover_popup("),
          "fix2_15: a list that is still closing is ended before it is shown again");
    CHECK(ui.find("if (tab_extra(view).reload.seconds > 0) return false;  // turned on while") != std::string::npos,
          "fix2_15: the memory saver asks again whether the tab reloads by itself");
    CHECK(f15_body(ui, "gboolean BrowserApp::on_url_key_press(").find("keyval != GDK_KEY_Escape") != std::string::npos,
          "fix2_15: Escape without a list goes back to the page");
    return 0;
}

static std::string f15_fill(const std::string& data, size_t count) {
    namespace hl = horeyeus::highlights;
    std::vector<hl::detail::Line> lines;
    for (size_t i = 0; i < count; ++i) {
        hl::Mark m;
        m.id = "id" + std::to_string(i);
        m.url = "https://site.example/page";
        m.text = "words " + std::to_string(i);
        m.color = "yellow";
        m.at = 1;
        lines.push_back({m, std::string()});
    }
    return hl::detail::save(data, lines) ? std::string() : std::string("not written");
}

static int f15_highlights_later() {
    namespace later = horeyeus::save_later;
    namespace hl = horeyeus::highlights;
    const fs::path dir = f14_dir("fix2-15-highlights"), file = dir / "highlights.tsv";
    const std::string data = dir.string();
    hl::Mark mark;
    mark.url = "https://site.example/page";
    mark.text = "one more";
    std::vector<std::string> said;
    later::queue().said = [&said](const std::string& text) { said.push_back(text); };
    struct Quiet { ~Quiet() { horeyeus::save_later::queue().said = nullptr; } } quiet;

    CHECK(f15_fill(data, hl::kMaxPerPage).empty(), "fix2_15: a full page");
    CHECK(!hl::add(data, mark).empty() && said.empty(), "fix2_15: a direct refusal is the caller's to show");
    CHECK(f15_fill(data, hl::kMaxPerPage - 1).empty(), "fix2_15: a page with one place left");
    {
        F14Queue queue;
        F14Held other(dir);
        CHECK(hl::add(data, mark).empty() && !later::empty() && said.empty(), "fix2_15: the highlight waits");
        CHECK(f15_fill(data, hl::kMaxPerPage).empty(), "fix2_15: the other window takes the place");
        other.release();
        CHECK(later::run(), "fix2_15: the waiting highlight is tried");
        CHECK(said.size() == 1 && said[0] == "This page has 200 highlights, the most one page can have.",
              "fix2_15: a highlight refused later is told");
    }
    for (const char* what : {"note", "color", "missing"}) {
        said.clear();
        CHECK(f15_fill(data, 1).empty(), "fix2_15: one highlight");
        F14Queue queue;
        F14Held other(dir);
        CHECK(hl::change(data, "id0", what, std::string(what) == "color" ? "green" : "1").empty(), "fix2_15: the change waits");
        CHECK(f15_fill(data, 0).empty(), "fix2_15: the other window deletes it");
        other.release();
        CHECK(later::run(), "fix2_15: the waiting change is tried");
        if (std::string(what) == "missing") CHECK(said.empty(), "fix2_15: a mark of its own is not worth a message");
        else CHECK(said.size() == 1 && said[0] == "This highlight is not there any more.", "fix2_15: a late note or colour is told");
    }
    {
        said.clear();
        CHECK(f15_fill(data, 0).empty(), "fix2_15: an empty file");
        F14Queue queue;
        F14Held other(dir);
        CHECK(hl::add(data, mark).empty(), "fix2_15: a highlight waits");
        f05_block(file);
        other.release();
        later::run();
        f05_unblock(file);
        CHECK(said.empty(), "fix2_15: a write that fails has its own message");
    }
    return 0;
}

#if defined(__linux__)
static int f15_toast() {
    namespace later = horeyeus::save_later;
    const auto before = horeyeus::app_alive_flag();
    horeyeus::app_alive_flag() = std::make_shared<std::atomic<bool>>(true);
    std::vector<std::string> shown;
    horeyeus::gtk_save_later::tell_with([&shown](const std::string& text) { shown.push_back(text); });
    const bool wired = static_cast<bool>(later::queue().said);
    if (wired) later::queue().said("This highlight is not there any more.");
    const bool at_once = !shown.empty();
    for (int i = 0; i < 100 && g_main_context_iteration(nullptr, 0); ++i) {}
    later::queue().said = nullptr;
    later::queue().failed = nullptr;
    horeyeus::app_alive_flag() = before;
    CHECK(wired && !at_once, "fix2_15: the sentence is posted to the main loop, not shown from inside the write");
    CHECK(shown.size() == 1 && shown[0] == "This highlight is not there any more.", "fix2_15: the window shows it");
    return 0;
}
#endif

static int run_fix2_15_tests() {
    if (f15_find_selection() != 0) return 1;
    if (f15_tab_offer() != 0) return 1;
    if (f15_window() != 0) return 1;
    if (f15_highlights_later() != 0) return 1;
#if defined(__linux__)
    if (f15_toast() != 0) return 1;
#endif
    return 0;
}
