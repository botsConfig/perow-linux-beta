#pragma once
// "Reload by itself": the choices, when a tab is due, the longer wait after failures, what counts as the same website,
// the texts and the answer of the page with its check value. No GTK; gtk_tab_reload.hpp drives it.

#include "site_prefs.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace horeyeus::tab_reload {

inline constexpr int kMaxInterval = 3600;
inline constexpr int kRetrySeconds = 10;    // blocked (typed text, sound, ...): asked again after this
inline constexpr int kCompareAfter = 2;     // a loaded page gets this long to fill itself in before it is compared
inline constexpr size_t kKeptForms = 8;     // addresses of form answers remembered per tab

// Every text is whole: no sentence is put together from a number and a unit.
struct Choice { int seconds; const char* menu; const char* find; const char* done; const char* tip; const char* tip_failed; };
inline constexpr Choice kChoices[] = {
    {30, "Every 30 seconds", "Reload this tab every 30 seconds", "This tab reloads every 30 seconds.",
     "Reloads every 30 seconds", "Reloads every 30 seconds. The last try failed."},
    {60, "Every minute", "Reload this tab every minute", "This tab reloads every minute.",
     "Reloads every minute", "Reloads every minute. The last try failed."},
    {300, "Every 5 minutes", "Reload this tab every 5 minutes", "This tab reloads every 5 minutes.",
     "Reloads every 5 minutes", "Reloads every 5 minutes. The last try failed."},
    {900, "Every 15 minutes", "Reload this tab every 15 minutes", "This tab reloads every 15 minutes.",
     "Reloads every 15 minutes", "Reloads every 15 minutes. The last try failed."},
    {3600, "Every hour", "Reload this tab every hour", "This tab reloads every hour.",
     "Reloads every hour", "Reloads every hour. The last try failed."},
};
inline constexpr const char* kOffLabel = "Off";
inline constexpr const char* kMenuLabel = "Reload by itself";
inline constexpr const char* kStopLabel = "Stop reloading by itself";
inline constexpr const char* kStopped = "This tab no longer reloads by itself.";
inline constexpr const char* kFormAnswer = "This page is the answer to a form and cannot reload by itself.";
inline constexpr const char* kChanged = "Changed since you last looked";

inline const Choice* choice(int seconds) {
    for (const Choice& c : kChoices)
        if (c.seconds == seconds) return &c;
    return nullptr;
}

// Offered for http and https pages: not for built-in pages, goudp tabs or local files.
inline bool offered(const std::string& url, bool goudp) { return !goudp && !SitePrefs::host_of(url).empty(); }

// The host without "www." and port decides what is "the same website".
inline bool same_website(const std::string& a, const std::string& b) {
    const std::string host = SitePrefs::host_of(a);
    return !host.empty() && host == SitePrefs::host_of(b);
}

// The chosen time, doubled for every failure in a row, at most an hour.
inline int interval(int seconds, int failures) {
    if (seconds <= 0) return 0;
    int64_t out = seconds;
    for (int i = 0; i < failures && out < kMaxInterval; ++i) out *= 2;
    return static_cast<int>(std::min<int64_t>(out, kMaxInterval));
}

// Why a tab that is due is not reloaded now.
struct Facts {
    bool loading = false, typed = false, playing = false, fullscreen = false, selected = false, find_bar = false,
         form_answer = false;
};
inline bool blocked(const Facts& f) {
    return f.loading || f.typed || f.playing || f.fullscreen || f.selected || f.find_bar || f.form_answer;
}

// A script expression: true while something plays that a reload would cut. A silent video that runs by itself (a picture
// in the background: it loops, or it started by itself and has no controls) does not count.
inline std::string playing_js() {
    return "Array.prototype.some.call(document.querySelectorAll('video,audio'),function(m){"
           "if(m.paused||m.ended)return false;"
           "if(!/^video$/i.test(m.tagName)||!(m.muted||m.volume===0))return true;"
           "return !(m.loop||(m.autoplay&&!m.controls));})";
}

// ==================== THE ANSWER OF THE PAGE ====================
// One number of 19 digits: what the page is busy with (1 free and the page scrolls, 5 free and a part of it scrolls,
// 2 typed text, 3 playing, 4 selected text), 8 digits of scroll position, 10 digits of check value of the visible text.
// It comes from a web page: anything else is no answer.
struct Answer {
    bool typed = false, playing = false, selected = false, inner = false;
    int y = 0;
    std::string text;  // check value; only compared
};
inline std::optional<Answer> parse_answer(const std::string& s) {
    if (s.size() != 19) return std::nullopt;
    for (char c : s)
        if (c < '0' || c > '9') return std::nullopt;
    if (s[0] < '1' || s[0] > '5') return std::nullopt;
    Answer a;
    a.typed = s[0] == '2';
    a.playing = s[0] == '3';
    a.selected = s[0] == '4';
    a.inner = s[0] == '5';
    for (size_t i = 1; i < 9; ++i) a.y = a.y * 10 + (s[i] - '0');
    a.text = s.substr(9);
    return a;
}

// ==================== WHAT THE FIND BAR LEFT SELECTED ====================
// The last match stays selected after the find bar closes. Its place and text are remembered as a mark; a selection
// with that mark is not the reader's and does not hold the reload.
inline constexpr size_t kMaxMark = 2000;

// From a web page: digits and separators only, or it is no mark.
inline bool valid_mark(const std::string& m) {
    return !m.empty() && m.size() <= kMaxMark && m.find_first_not_of("0123456789.:-") == std::string::npos;
}

// Defines mark(): where the selection starts and ends, its length and a check value; "" without one.
inline std::string selection_mark_js() {
    return "function mark(){var s=window.getSelection();if(!s||!s.rangeCount)return '';var t=String(s);if(!t)return '';"
           "var r=s.getRangeAt(0);function at(n,o){var p=[];while(n&&n.parentNode){var i=0,c=n;while((c=c.previousSibling))i++;"
           "p.push(i);n=n.parentNode;}return p.join('.')+':'+o;}"
           "var h=2166136261;for(var i=0;i<t.length&&i<100000;i++)h=Math.imul(h^t.charCodeAt(i),16777619)>>>0;"
           "var m=at(r.startContainer,r.startOffset)+'-'+at(r.endContainer,r.endOffset)+'-'+t.length+'-'+h;"
           "return m.length<=" + std::to_string(kMaxMark) + "?m:'';}";
}

// Run when the find bar closes: the mark of the selection, when the selected words are the ones searched for.
// `words` is a script string literal. Without match case the comparison also ignores accents, as the search does.
inline std::string found_js(const std::string& words, bool match_case) {
    return "(function(){try{" + selection_mark_js() +
           "function n(x){return x.replace(/[\u2018\u2019]/g,\"'\").replace(/[\u201c\u201d]/g,'\"').replace(/\\s+/g,' ');}"
           "var a=String(window.getSelection()||'');"
           "return a&&n(a).localeCompare(n(" + words + "),undefined,{sensitivity:'" + (match_case ? "variant" : "base") +
           "'})===0?mark():'';}catch(_){return '';}})()";
}

// Part of the script that asks the page: `sel` is true for a selection the reader made.
inline std::string selected_js(const std::string& found) {
    const std::string keep = "var sel=String(window.getSelection()||'').length>0;";
    if (!valid_mark(found)) return keep;
    return keep + selection_mark_js() + "if(sel&&mark()==='" + found + "')sel=false;";
}

// ==================== STATE OF ONE TAB ====================
// Memory only, one per view; never written to disk.
struct State {
    int seconds = 0;              // the choice; 0 = off
    int failures = 0;             // loads that failed in a row
    int64_t due = 0;              // steady-clock seconds
    std::string url;              // the address that is loaded again
    bool own = false;             // the load under way was started by the reload
    bool failed = false;          // the load under way failed
    bool stranded = false;        // a page of the same website did not load (Tor: a built-in page stands in)
    bool asking = false;          // the page is being asked
    uint64_t generation = 0;      // grows with every change; an older answer is dropped
    bool form_answer = false;     // the page shown is the answer to a sent form
    std::vector<std::string> form_next;  // addresses of sent forms that are under way
    std::vector<std::string> form_seen;  // addresses that were answers to a form (Back and Forward)
    bool compare = false;         // compare the page with `text` at `compare_at`
    int64_t compare_at = 0;
    std::string text;             // check value of the page before the reload
    int y = 0;                    // scroll position before the reload
    bool inner = false;
    bool changed = false;         // the dot
    std::string found;            // the selection the find bar left behind (selection_mark_js); it does not hold
};

inline bool due(const State& s, int64_t now) { return s.seconds > 0 && now >= s.due; }

// The reader selected something else: what the search left is forgotten.
inline void answer_seen(State& s, const Answer& a) {
    if (a.selected) s.found.clear();
}

inline void choose(State& s, int seconds, const std::string& url, int64_t now) {
    s.seconds = seconds > 0 ? seconds : 0;
    s.failures = 0;
    s.url = url;
    s.due = now + s.seconds;
    s.asking = s.compare = s.stranded = false;
    s.text.clear();
    s.y = 0;
    if (!s.seconds) s.changed = false;
    ++s.generation;
}

inline void keep_address(std::vector<std::string>& list, const std::string& url) {
    if (std::find(list.begin(), list.end(), url) != list.end()) return;
    if (list.size() >= kKeptForms) list.erase(list.begin());
    list.push_back(url);
}
inline bool has_address(const std::vector<std::string>& list, const std::string& url) {
    return std::find(list.begin(), list.end(), url) != list.end();
}

inline void drop_address(std::vector<std::string>& list, const std::string& url) {
    list.erase(std::remove(list.begin(), list.end(), url), list.end());
}

// A navigation is being decided (main page or frame). type: WebKitNavigationType; method: of the request ("" = GET).
// Only what was sent with POST must not be asked for again. A GET of that address later is an ordinary page.
inline void navigating(State& s, const std::string& url, int type, const std::string& method) {
    const bool post = method == "POST";
    const bool sent = post && (type == 1 || type == 4);  // form submitted, form resubmitted
    if (sent || (type == 2 && has_address(s.form_seen, url))) {
        keep_address(s.form_next, url);
    } else if (!post && type != 2) {  // also the page a sent form redirects to
        drop_address(s.form_next, url);
        drop_address(s.form_seen, url);
    }
}

// The events of the main page. error_page: the view loads the browser's own "did not load" page.
inline void load_started(State& s, const std::string& url, bool error_page) {
    if (!error_page && url != s.url) s.own = false;  // somebody else's load
    s.failed = false;
    s.asking = s.compare = false;
    s.found.clear();
    ++s.generation;
}

enum class Stop { No, Website, Form };
// The page committed: another website turns the reload off, and so does the answer to a form.
inline Stop load_committed(State& s, const std::string& url, bool error_page) {
    if (url.empty() || url == "about:blank") return Stop::No;  // an unloaded tab
    if (!error_page) {
        s.form_answer = has_address(s.form_next, url);
        if (s.form_answer) keep_address(s.form_seen, url);
        s.form_next.clear();
    }
    if (s.seconds <= 0) return Stop::No;
    if (s.stranded && url.rfind("perow://tor-blocked", 0) == 0) return Stop::No;
    Stop why = Stop::No;
    if (!same_website(s.url, url)) why = Stop::Website;
    else if (s.form_answer) why = Stop::Form;
    if (why != Stop::No) {
        choose(s, 0, url, 0);
        return why;
    }
    s.url = url;
    s.stranded = false;
    return Stop::No;
}

inline void load_failed(State& s, const std::string& url) {
    s.failed = true;
    s.stranded = same_website(s.url, url);
}

// Returns true when the page was reloaded by itself and loaded: its scroll position is to be put back.
inline bool load_finished(State& s, int64_t now, bool error_page) {
    bool restore = false;
    if (s.failed) {
        s.failures = std::min(s.failures + 1, 16);  // the error page follows: own stays for it
    } else {
        if (!error_page) {
            s.failures = 0;
            restore = s.own && s.seconds > 0 && s.y > 0;
            s.compare = s.own && s.seconds > 0 && !s.text.empty();
            s.compare_at = now + kCompareAfter;
        }
        s.own = false;
    }
    s.failed = false;
    if (s.seconds > 0) s.due = now + interval(s.seconds, s.failures);  // the clock starts again after every load
    return restore;
}

}  // namespace horeyeus::tab_reload
