#pragma once
// Closing a tab with something unsent in it: which reason wins, the texts of the box and the script that looks for typed
// text (by roman a. s. arco). No GTK here; gtk_close_question.hpp asks the pages and draws the box.
//
//  * Entries in a PDF that are not saved come before everything else: the page is not asked then.
//  * The page's own question ("beforeunload") comes first, in its own box, so there are never two boxes about one tab.
//  * A page that does not answer is closed after kAnswerMs.
//  * Of the typed text only "yes" or "no" leaves the page. Of the page only its cleaned title is shown.

#include "page_question.hpp"
#include "pdf_tools.hpp"

#include <cstddef>
#include <string>

namespace horeyeus::close_question {

// ==================== REASONS ====================
enum class Reason { None, Typed, Page, Pdf };

struct ReasonRow {
    Reason reason;
    const char* words;  // behind the title in the list of several tabs, for ui_i18n::say(); "" = the box's title says it
};
// The first reason that holds wins.
inline const ReasonRow kReasons[] = {
    {Reason::Pdf, pdf_tools::list_words()},
    {Reason::Page, "asks before leaving"},
    {Reason::Typed, ""},
};

inline Reason winner(bool page_asks, bool typed, bool pdf = false) {
    for (const ReasonRow& row : kReasons)
        if ((row.reason == Reason::Page && page_asks) || (row.reason == Reason::Typed && typed) ||
            (row.reason == Reason::Pdf && pdf))
            return row.reason;
    return Reason::None;
}
inline const char* reason_words(Reason reason) {
    for (const ReasonRow& row : kReasons)
        if (row.reason == reason) return row.words;
    return "";
}

// ==================== ONE TAB'S ANSWERS ====================
constexpr long long kAnswerMs = 1500;   // a page that has not answered by then is closed
constexpr long long kDimAfterMs = 300;  // before that nothing shows that PEROW is asking
constexpr std::size_t kMinTyped = 20;   // characters that count as a longer text

struct Answers {
    bool script_done = false;  // the script answered
    bool typed = false;        // ... and found typed text
    bool close_done = false;   // the view's "close" signal came
    bool page_asks = false;    // the page's own box is open
};

enum class Verdict { Wait, CloseNow, AskTyped, PageAsks };

// What to do with a tab `elapsed_ms` after it was told to close. `ask_typed` is the setting; off, typed text never counts.
inline Verdict verdict(const Answers& a, long long elapsed_ms, bool ask_typed) {
    if (a.page_asks) return Verdict::PageAsks;
    const bool typed = ask_typed && a.script_done && a.typed;
    const bool looked = !ask_typed || a.script_done;
    if ((a.close_done && looked) || elapsed_ms >= kAnswerMs) return typed ? Verdict::AskTyped : Verdict::CloseNow;
    return Verdict::Wait;
}

// ==================== TEXTS ====================
// All in English, for ui_i18n::say(). Names from pages are only ever in the middle of a sentence or alone in a list.
constexpr std::size_t kMaxName = 40;  // characters of a page's title in the box

namespace detail {
inline std::string short_name(const std::string& text) {
    const std::string all = page_question::clean(text, false, false, text.size());
    const std::size_t first = all.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    return page_question::clean(all.substr(first, all.find_last_not_of(' ') - first + 1), false, true, kMaxName);
}
}  // namespace detail

// The page's title, else the site's name; empty when it has neither. Plain text: escape it for markup.
inline std::string name_of(const std::string& title, const std::string& uri) {
    const std::string name = detail::short_name(title);
    return name.empty() ? detail::short_name(page_question::host_of(uri)) : name;
}
inline const char* no_name() { return "this page"; }

// ---- one tab
inline const char* one_title() { return "Close this tab?"; }
// `name` is name_of().
inline std::string one_text(const std::string& name) {
    if (name.empty()) return "The text you typed on this page is not sent or saved.";
    return "The text you typed on \"" + name + "\" is not sent or saved.";
}
inline const char* one_close_button() { return "Close anyway"; }
inline const char* one_keep_button() { return "Keep the tab"; }  // main, last, has the focus

// ---- several tabs, and the window
// `with_reason` of `closing` tabs have something to lose.
inline std::string several_title(std::size_t with_reason, std::size_t closing) {
    return std::to_string(with_reason) + " of " + std::to_string(closing) +
           (with_reason == 1 ? " tabs has text that is not saved" : " tabs have text that is not saved");
}
inline std::string go_to(const std::string& name) { return "Go to " + (name.empty() ? std::string(no_name()) : name); }
inline const char* cancel_button() { return "Cancel"; }  // has the focus
inline const char* close_others_button() { return "Close the others"; }
inline const char* close_all_button() { return "Close all"; }

// ==================== THE SCRIPT ====================
// True when a field of the page holds typed text: at least kMinTyped code points differ from what the page put there
// (common start and end cut off). Looks into same-origin frames and open shadow roots. Never returns the text.
inline std::string typed_text_js() {
    return "(function(){try{"
           "var a=navigator.userActivation;if(a&&!a.hasBeenActive)return false;"
           "var MIN=" + std::to_string(kMinTyped) + ";"
           "function searching(x){for(var e=x;e;){if(e.nodeType===1){var r=(e.getAttribute('role')||'').toLowerCase();"
           "if(r==='search'||r==='searchbox'||e.localName==='search')return true;"
           "if(e.localName==='form'&&/\\/search\\b/i.test(e.getAttribute('action')||''))return true;}"
           "e=e.parentNode||e.host;}return false;}"
           "function field(x){if(x.localName==='textarea')return true;if(x.localName!=='input')return false;"
           "var t=(x.type||'text').toLowerCase();return t==='text'||t==='email'||t==='url'||t==='tel'||t==='number';}"
           "function typed(x){var v=Array.from(String(x.value).replace(/\\r\\n?/g,'\\n')),"
           "d=Array.from(String(x.defaultValue).replace(/\\r\\n?/g,'\\n')),n=Math.min(v.length,d.length),p=0,s=0;"
           "while(p<n&&v[p]===d[p])p++;while(s<n-p&&v[v.length-1-s]===d[d.length-1-s])s++;return v.length-p-s>=MIN;}"
           "function walk(root){var all=root.querySelectorAll('*');for(var i=0;i<all.length;i++){var x=all[i];"
           "if(field(x)&&!x.disabled&&!x.readOnly&&!(x.matches&&x.matches(':disabled'))&&!searching(x)&&typed(x))return true;"
           "if(x.shadowRoot&&walk(x.shadowRoot))return true;"
           "if(x.localName==='iframe'||x.localName==='frame'){try{var d=x.contentDocument;if(d&&walk(d))return true;}catch(_){}}}"
           "return false;}"
           "return walk(document);}catch(_){return false;}})()";
}

}  // namespace horeyeus::close_question
