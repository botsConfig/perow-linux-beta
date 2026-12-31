#pragma once
// The page perow://highlights/ and the Markdown export (by roman a. s. arco). Pure text, no browser calls.
//
// The page posts highlight-note:{id,value}, highlight-color:{id,value}, highlight-delete:id, highlight-undo:id,
// highlight-show:id, highlight-export and highlight-delete-all. It changes its own rows; the browser loads it again
// only after an error and after "Delete all".

#include "highlights_api.hpp"
#include "tools_pages.hpp"  // tools_pages_detail::page, age_text, utc_text

#include <algorithm>
#include <ctime>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace horeyeus::highlights {

namespace page_detail {

inline std::string count_text(size_t n) { return std::to_string(n) + (n == 1 ? " highlight" : " highlights"); }

inline std::string ask_text(size_t n) {
    if (n == 1) return "Delete this highlight and its note? This cannot be undone.";
    return "Delete all " + std::to_string(n) + " highlights and their notes? This cannot be undone.";
}

// "example.org/path": without scheme, query and a lone "/".
inline std::string short_address(const std::string& url) {
    const size_t s = url.find("://");
    std::string out = s == std::string::npos ? url : url.substr(s + 3);
    out = out.substr(0, out.find_first_of("?#"));
    if (!out.empty() && out.back() == '/' && out.find('/') == out.size() - 1) out.pop_back();
    return out;
}

inline std::string first_chars(const std::string& s, size_t n) {
    size_t i = 0;
    for (size_t seen = 0; i < s.size(); ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80 && seen++ == n) break;
    return s.substr(0, i);
}

struct Page {
    std::string url, title;
    std::vector<const Mark*> marks;  // newest first
};

// Newest first: the pages by their newest highlight, and the highlights of each page.
inline std::vector<Page> grouped(const std::vector<Mark>& marks) {
    std::vector<const Mark*> all;
    for (auto it = marks.rbegin(); it != marks.rend(); ++it) all.push_back(&*it);
    std::stable_sort(all.begin(), all.end(), [](const Mark* a, const Mark* b) { return a->at > b->at; });
    std::vector<Page> pages;
    std::map<std::string, size_t> at;
    for (const Mark* m : all) {
        const auto found = at.emplace(m->url, pages.size());
        if (found.second) pages.push_back({m->url, std::string(), {}});
        Page& p = pages[found.first->second];
        if (p.title.empty()) p.title = m->title;
        p.marks.push_back(m);
    }
    return pages;
}

inline const char* style_css() {
    return ".section{overflow-wrap:anywhere}.hl-link{color:var(--fg)}.hl-from{margin:-8px 0 12px}"
           ".hl-text{margin:0 0 8px;font-size:16px;max-width:75ch}mark{color:#1B1B1F}"
           ".hl-note{font-family:var(--font);font-size:14px;min-height:64px;margin:8px 0 12px}::placeholder{color:var(--muted);opacity:1}"
           ".hl-bar{display:flex;flex-wrap:wrap;justify-content:space-between;gap:12px}"
           ".hl-dot{width:12px;height:12px;margin-right:8px;border:1px solid;border-radius:50%}"
           "mark.hl-yellow,.hl-dot.hl-yellow{background:#FFE066}mark.hl-green,.hl-dot.hl-green{background:#A8E6A1}"
           "mark.hl-blue,.hl-dot.hl-blue{background:#A9D3FF}mark.hl-pink,.hl-dot.hl-pink{background:#FFB8D2}";
}

// What the user wrote and what websites hold reaches the page only as escaped markup and through textContent.
inline const char* script() {
    return R"JS(
var hlLimit=100,hlGone=null,hlTimer=0,hlWait={};
function hlEl(id){return document.getElementById(id);}
function hlItems(){return Array.prototype.slice.call(document.querySelectorAll('.hl-item'));}
function hlLive(){return hlItems().filter(function(c){return !c.dataset.gone;});}
function hlCount(n){return n+(n===1?' highlight':' highlights');}
function hlHay(c){var s=c.closest('.section');return [c.querySelector('.hl-text').textContent,c.querySelector('.hl-note').value,
s.querySelector('.hl-link').textContent,s.dataset.url].join('\n').toLocaleLowerCase();}
function hlApply(){var list=hlEl('hl-list');if(!list)return;
var q=hlEl('hl-q').value.trim().toLocaleLowerCase(),total=hlLive().length,open=list.dataset.open,hit=0;
hlItems().forEach(function(c){var m=!c.dataset.gone&&(!q||hlHay(c).indexOf(q)>=0);if(m)hit++;
c.hidden=!(m&&(hit<=hlLimit||c.dataset.id===open));});
Array.prototype.forEach.call(document.querySelectorAll('.section'),function(s){
s.querySelector('.hl-pn').textContent=hlCount(s.querySelectorAll('.hl-item:not([data-gone])').length);
s.hidden=!s.querySelector('.hl-item:not([hidden])');});
hlEl('hl-n').textContent=(q?hit+' of ':'')+hlCount(total);
hlEl('hl-search').hidden=!total;hlEl('hl-end').hidden=!total;hlEl('hl-export').hidden=!total;hlEl('hl-empty').hidden=!!total;
hlEl('hl-none').hidden=!(total&&!hit);hlEl('hl-more').hidden=hit<=hlLimit;
hlEl('hl-ask-q').textContent=total===1?'Delete this highlight and its note? This cannot be undone.'
:'Delete all '+total+' highlights and their notes? This cannot be undone.';}
function hlSend(c){var t=c.querySelector('.hl-note'),id=c.dataset.id;clearTimeout(hlWait[id]);
if(c.dataset.gone||t.value===t.dataset.sent)return;t.dataset.sent=t.value;
post('highlight-note:'+JSON.stringify({id:id,value:t.value}));}
function hlToast(text,undo){clearTimeout(hlTimer);hlEl('hl-toast-t').textContent=text;hlEl('hl-undo').hidden=!undo;
hlEl('hl-toast').hidden=false;if(!undo)hlGone=null;hlTimer=setTimeout(hlToastOff,undo?8000:3000);}
function hlToastOff(){clearTimeout(hlTimer);var a=document.activeElement,here=!a||a===document.body||a.id==='hl-undo',g=hlGone;
hlGone=null;hlEl('hl-toast').hidden=true;if(!g||!here)return;
var n=g.next&&!g.next.hidden?g.next.querySelector('.hl-show'):hlEl('hl-q');if(n)n.focus();}
function hlDelete(c){hlSend(c);var shown=hlItems().filter(function(x){return !x.hidden;}),next=shown[shown.indexOf(c)+1]||null;
c.dataset.gone='1';post('highlight-delete:'+c.dataset.id);hlApply();hlToast('Highlight deleted',true);
hlGone={card:c,next:next};hlEl('hl-undo').focus();}
function hlUndo(){if(!hlGone)return;var c=hlGone.card;hlGone=null;delete c.dataset.gone;post('highlight-undo:'+c.dataset.id);
hlApply();hlToastOff();var b=c.querySelector('.hl-del');b.focus();}
function hlCopy(c){var t=c.querySelector('.hl-text').textContent;
function ok(){hlToast('Copied');}
function other(){var a=document.createElement('textarea'),r=false,f=document.activeElement;a.value=t;document.body.appendChild(a);a.select();
try{r=document.execCommand('copy');}catch(_){}document.body.removeChild(a);if(f)f.focus();
if(r)ok();else hlToast('Could not copy. Try again.');}
try{navigator.clipboard.writeText(t).then(ok,other);}catch(_){other();}}
function hlAsk(on){hlEl('hl-ask').classList.toggle('show',on);hlEl('hl-all').hidden=on;hlEl(on?'hl-no':'hl-all').focus();}
function hlDeleteAll(){hlItems().forEach(function(c){var t=c.querySelector('.hl-note');clearTimeout(hlWait[c.dataset.id]);
t.dataset.sent=t.value;});hlGone=null;hlAsk(false);post('highlight-delete-all');}
function hlSearch(){hlLimit=100;var l=hlEl('hl-list');l.dataset.open='';hlApply();}
document.addEventListener('DOMContentLoaded',function(){var list=hlEl('hl-list');if(!list)return;
hlItems().forEach(function(c){var t=c.querySelector('.hl-note');t.dataset.sent=t.value;});
hlEl('hl-q').addEventListener('input',hlSearch);
list.addEventListener('input',function(e){if(!e.target.classList.contains('hl-note'))return;var c=e.target.closest('.hl-item');
clearTimeout(hlWait[c.dataset.id]);hlWait[c.dataset.id]=setTimeout(function(){hlSend(c);},600);});
list.addEventListener('change',function(e){var t=e.target,c=t.closest('.hl-item');
if(t.classList.contains('hl-note'))hlSend(c);
else if(t.type==='radio'){c.querySelector('.hl-text mark').className='hl-'+t.value;
post('highlight-color:'+JSON.stringify({id:c.dataset.id,value:t.value}));}});
list.addEventListener('click',function(e){var b=e.target.closest('button');if(!b)return;var c=b.closest('.hl-item');
if(b.classList.contains('hl-show'))post('highlight-show:'+c.dataset.id);
else if(b.classList.contains('hl-copy'))hlCopy(c);
else if(b.classList.contains('hl-del'))hlDelete(c);});
hlEl('hl-undo').addEventListener('click',hlUndo);
hlEl('hl-export').addEventListener('click',function(){post('highlight-export');});
hlEl('hl-more').addEventListener('click',function(){hlLimit+=100;hlApply();});
hlEl('hl-clear').addEventListener('click',function(e){e.preventDefault();var q=hlEl('hl-q');q.value='';hlSearch();q.focus();});
hlEl('hl-all').addEventListener('click',function(){hlAsk(true);});
hlEl('hl-no').addEventListener('click',function(){hlAsk(false);});
hlEl('hl-yes').addEventListener('click',hlDeleteAll);
hlEl('hl-ask').addEventListener('keydown',function(e){if(e.key==='Escape'){e.preventDefault();hlAsk(false);}});
window.addEventListener('pagehide',function(){hlItems().forEach(hlSend);});
hlApply();
var o=list.dataset.open&&hlItems().filter(function(c){return c.dataset.id===list.dataset.open;})[0];
if(o){o.scrollIntoView({block:'center'});o.querySelector('.hl-note').focus({preventScroll:true});}});
)JS";
}

inline void write_item(std::ostringstream& out, const Mark& m, size_t index, long long now) {
    namespace d = tools_pages_detail;
    const std::string color = is_color(m.color) ? m.color : std::string("yellow");
    const std::string about = d::esc(first_chars(m.text, 40));
    out << "<article class=\"card hl-item\" data-id=\"" << d::esc(m.id) << "\"><p class=\"hl-text\" translate=\"no\"><mark class=\"hl-" << color << "\">"
        << d::esc(m.text) << "</mark></p><div class=\"hl-meta muted\">";
    const std::string age = d::age_text(now, static_cast<long long>(m.at));
    if (m.missing) out << "<span>" << age << "</span> <span class=\"badge\">Not found on the page any more</span>";  // two texts
    else out << age;
    // The line break right after the opening tag is dropped by the browser, so a note that begins with one keeps it.
    out << "</div><textarea class=\"input hl-note\" rows=\"2\" maxlength=\"" << kMaxNote
        << "\" placeholder=\"Add a note\" aria-label=\"Note\">\n" << d::esc(m.note) << "</textarea>"
        << "<div class=\"hl-bar\"><div class=\"segmented\" role=\"radiogroup\" aria-label=\"Colour\">";
    const std::pair<const char*, const char*> colors[] = {{"yellow", "Yellow"}, {"green", "Green"}, {"blue", "Blue"}, {"pink", "Pink"}};
    for (const auto& [id, name] : colors)
        out << "<label><input type=\"radio\" name=\"hl-c" << index << "\" value=\"" << id << "\"" << (color == id ? " checked" : "")
            << "><i class=\"hl-dot hl-" << id << "\" aria-hidden=\"true\"></i>" << name << "</label>";
    out << "</div><div class=\"row-ctl\"><button type=\"button\" class=\"btn btn-sm hl-show\" aria-label=\"Show on the page: " << about
        << "\">Show on the page</button><button type=\"button\" class=\"btn btn-sm hl-copy\" aria-label=\"Copy: " << about
        << "\">Copy</button><button type=\"button\" class=\"btn btn-sm btn-del hl-del\" aria-label=\"Delete: " << about
        << "\">Delete</button></div></div></article>";
}

// Text from websites and notes as Markdown text: no markup, no HTML, no heading or list from the start of a line.
inline std::string md_line(const std::string& s) {
    static const std::string anywhere = "\\`*_[]<>#|~&";
    std::string out;
    size_t first = s.find_first_not_of(" \t");
    if (first == std::string::npos) return "";
    size_t digits = first;
    while (digits < s.size() && s[digits] >= '0' && s[digits] <= '9') ++digits;
    for (size_t i = first; i < s.size(); ++i) {
        const char c = s[i];
        const bool list_start = (i == first && (c == '-' || c == '+' || c == '=')) || (i == digits && i > first && (c == '.' || c == ')'));
        if (anywhere.find(c) != std::string::npos || list_start) out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

}  // namespace page_detail

// readable = false: the file is there but could not be read, so the page does not say that there is nothing.
inline std::string page_html(const UserConfig& cfg, const std::vector<Mark>& marks, const std::string& open_id, bool readable) {
    namespace d = tools_pages_detail;
    namespace pd = page_detail;
    std::ostringstream body;
    std::string actions;
    const std::string keys = first_keys(saved_keymap(), "highlight");
    const std::string empty_text =
        "<p class=\"empty-title\">No highlights yet</p><p class=\"muted\">" +
        (keys.empty() ? std::string("Select text on a website and choose Highlight in the page menu.")
                      : keys_sentence("Select text on a website and press " + extra_html_escape(shortcut_text(keys)) +
                                          ", or choose Highlight in the page menu.", {keys})) +
        "</p></div>";
    body << "<style>" << pd::style_css() << "</style>";
    if (!readable) {
        body << "<div class=\"empty\" id=\"hl-unreadable\"><p class=\"empty-title\">Your highlights could not be read</p>"
                "<p class=\"muted\">The file is still on this computer. Nothing was deleted.</p></div>";
    } else if (marks.empty()) {
        body << "<div class=\"empty\" id=\"hl-empty\">" << empty_text;
    } else {
        actions = "<button type=\"button\" class=\"btn\" id=\"hl-export\">Export</button>";
        body << "<div class=\"searchrow\" id=\"hl-search\"><input id=\"hl-q\" type=\"search\" autocomplete=\"off\" "
                "placeholder=\"Search highlights and notes\" aria-label=\"Search highlights and notes\">"
                "<span class=\"badge\" id=\"hl-n\" role=\"status\" style=\"flex:none;white-space:nowrap\">"
             << pd::count_text(marks.size()) << "</span></div><div id=\"hl-list\" data-open=\"" << d::esc(open_id) << "\">";
        const long long now = static_cast<long long>(std::time(nullptr));
        size_t index = 0;
        for (const pd::Page& p : pd::grouped(marks)) {
            const bool web = !page_key(p.url).empty();
            body << "<section class=\"section\" data-url=\"" << d::esc(p.url) << "\"><h2><a class=\"hl-link\"";
            if (web) body << " href=\"" << d::esc(p.url) << "\"";
            body << " translate=\"no\">" << d::esc(p.title.empty() ? p.url : p.title) << "</a></h2><p class=\"muted hl-from\">"
                 << "<span translate=\"no\">" << d::esc(pd::short_address(p.url)) << "</span>, <span class=\"hl-pn\">"
                 << pd::count_text(p.marks.size()) << "</span></p>";
            for (const Mark* m : p.marks) pd::write_item(body, *m, index++, now);
            body << "</section>";
        }
        body << "</div><div class=\"empty\" id=\"hl-none\" hidden><p class=\"empty-title\">Nothing found</p>"
                "<a href=\"#\" id=\"hl-clear\">Clear search</a></div>"
             << "<div class=\"empty\" id=\"hl-empty\" hidden>" << empty_text
             << "<button type=\"button\" class=\"btn\" id=\"hl-more\" hidden>Show 100 more</button>"
             << "<div class=\"card\" id=\"hl-end\"><button type=\"button\" class=\"btn btn-del\" id=\"hl-all\">Delete all</button>"
                "<div class=\"confirm\" id=\"hl-ask\" role=\"group\" aria-labelledby=\"hl-ask-q\"><span id=\"hl-ask-q\">"
             << pd::ask_text(marks.size())
             << "</span><button type=\"button\" class=\"btn btn-del\" id=\"hl-yes\">Delete all</button>"
                "<button type=\"button\" class=\"btn\" id=\"hl-no\">Cancel</button></div></div>"
             << "<div class=\"toast\" role=\"status\" id=\"hl-toast\" hidden><span id=\"hl-toast-t\"></span>"
                "<button type=\"button\" class=\"btn btn-sm\" id=\"hl-undo\">Undo</button></div>"
             << slash_focus_script("hl-q");
    }
    return d::page("Highlights",
                   "Highlights stay on this computer. A website can see which of its own texts are highlighted. "
                   "Notes are saved as you type.",
                   actions, body.str(), pd::script(), "Highlights", &cfg);
}

// Newest first, one heading per web page, the passage as a quotation and the note under it.
inline std::string markdown(const std::vector<Mark>& marks) {
    namespace pd = page_detail;
    std::string out = "# Highlights\n";
    for (const pd::Page& p : pd::grouped(marks)) {
        std::string address;
        for (char c : p.url) {
            if (c == '<') address += "%3C";
            else if (c == '>') address += "%3E";
            else if (static_cast<unsigned char>(c) > 0x20) address.push_back(c);
        }
        out += "\n## " + pd::md_line(p.title.empty() ? p.url : p.title) + "\n\n<" + address + ">\n";
        for (const Mark* m : p.marks) {
            out += "\n> " + pd::md_line(m->text) + "\n";
            std::istringstream note(m->note);
            std::string line, lines;
            while (std::getline(note, line)) lines += pd::md_line(line) + "\n";
            if (!lines.empty()) out += "\n" + lines;
            const std::string when = tools_pages_detail::utc_text(static_cast<long long>(m->at));
            out += "\n*" + (is_color(m->color) ? m->color : std::string("yellow")) + (when.empty() ? "" : ", " + when) + "*\n";
        }
    }
    return out;
}

}  // namespace horeyeus::highlights
