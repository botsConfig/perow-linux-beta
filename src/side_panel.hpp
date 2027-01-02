#pragma once
// The side panel: the page beside the website with bookmarks, history and reading list, and the rules behind it:
// the messages of the page, which rows it shows and the answer it gets. The page holds no user data. Pure: no
// window, no files. by roman a. s. arco

#include "side_panel_api.hpp"
#include "bookmark_tags.hpp"          // next_code, put_code, lower_code
#include "builtin_extra_pages.hpp"    // history day numbers and dates
#include "builtin_pages.hpp"          // page_base_css, page_icon
#include "perow_access.hpp"           // which addresses are PEROW's own
#include "passkeys.hpp"               // Json, json_parse
#include "site_prefs.hpp"             // json_escape

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::side_panel {

// ==================== LIMITS ====================
inline constexpr std::size_t kMaxRows = 300;
inline constexpr std::size_t kMaxMessageBytes = 16 * 1024;
inline constexpr std::size_t kMaxQueryChars = 200;
inline constexpr std::size_t kMaxUrlBytes = 2048;
inline constexpr std::size_t kMaxTitleChars = 300;
inline constexpr std::size_t kMaxGroupChars = 100;
inline constexpr std::size_t kMaxTagsChars = 200;

// ==================== TEXT ====================
// The first `max` characters of a UTF-8 text; never cut inside a character. A broken byte counts as one.
inline std::string first_chars(const std::string& s, std::size_t max) {
    std::size_t i = 0;
    for (std::size_t n = 0; i < s.size() && n < max; ++n) {
        const std::size_t at = i;
        char32_t c = 0;
        if (!bookmark_tags::next_code(s, i, c)) i = at + 1;
    }
    return s.substr(0, i);
}

// Lower case in every script that has two.
inline std::string folded(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t at = i;
        char32_t c = 0;
        if (bookmark_tags::next_code(s, i, c)) {
            bookmark_tags::put_code(out, bookmark_tags::lower_code(c));
        } else {
            out += s[at];
            i = at + 1;
        }
    }
    return out;
}

// A page of PEROW's own that a bookmark may name, as the bookmarks page opens it. Not an action address (it is a command,
// not a page) and not the panel's own page (no tab is given it).
inline bool own_page(const std::string& url) {
    const std::string host = perow_access::host_of(url);
    return !host.empty() && host != "act" && host != "side";
}

// An address the panel opens, marks or removes: at most 2,048 bytes, with a scheme, and none that runs script. Of the
// browser's own addresses only its pages (own_page).
inline bool opens(const std::string& url) {
    if (url.empty() || url.size() > kMaxUrlBytes || url.front() == ' ') return false;
    for (const unsigned char c : url)
        if (c < 0x20 || c == 0x7F) return false;
    const std::size_t colon = url.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    std::string scheme = url.substr(0, colon);
    for (char& c : scheme) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.')) return false;
    }
    if (perow_access::is_internal(url)) return own_page(url);
    return scheme != "javascript" && scheme != "data" && scheme != "vbscript" && scheme != "perow" && scheme != "horeyeus";
}

// The tab in front, as the panel's page is told: 0 a normal tab, 1 an isolated tab, 2 a tab over Tor. The history of the
// last two is not recorded, which the page says above its history list.
inline int private_kind(bool isolated, bool tor) { return tor ? 2 : isolated ? 1 : 0; }

// ==================== MESSAGES ====================
inline bool section_name(const std::string& s) { return s == "bookmarks" || s == "history" || s == "reading"; }

// {"section":"history","query":"rust","number":7}; the query is cut at 200 characters.
inline List parse_list(const std::string& json) {
    List out;
    passkeys::Json j;
    if (json.size() > kMaxMessageBytes || !passkeys::json_parse(json, j, 4) || !j.is_object() || j.members.size() != 3) return out;
    const passkeys::Json* section = j.find("section");
    const passkeys::Json* query = j.find("query");
    const passkeys::Json* number = j.find("number");
    if (!section || !section->is_string() || !section_name(section->string)) return out;
    if (!query || !query->is_string()) return out;
    if (!number || !number->is_number() || !(number->number >= 0 && number->number <= 9e15) ||
        std::floor(number->number) != number->number)
        return out;
    out.ok = true;
    out.section = section->string;
    out.query = first_chars(query->string, kMaxQueryChars);
    out.number = static_cast<std::uint64_t>(number->number);
    return out;
}

// {"url":"..."}, with "tab" or "read" (true or false) where the message has one.
inline Act parse_act(const std::string& json) {
    Act out;
    passkeys::Json j;
    if (json.size() > kMaxMessageBytes || !passkeys::json_parse(json, j, 4) || !j.is_object()) return out;
    const passkeys::Json* url = j.find("url");
    if (!url || !url->is_string() || !opens(url->string)) return out;
    const passkeys::Json* flag = j.find("tab");
    if (!flag) flag = j.find("read");
    if (j.members.size() != (flag ? 2u : 1u) || (flag && !flag->is_bool())) return out;
    out.ok = true;
    out.url = url->string;
    out.flag = flag && flag->boolean;
    return out;
}

// ==================== ROWS ====================
// The heading of a visit: "Today", "Yesterday", else the date ("12 Nov 2026"). A time ahead of the clock: "Today".
inline std::string day_heading(std::int64_t ts, std::int64_t now) {
    if (ts <= 0) return "Earlier";
    const long long day = history_floor_div(ts + history_local_utc_offset_sec(ts), 86400);
    const long long today = history_floor_div(now + history_local_utc_offset_sec(now), 86400);
    if (day >= today) return "Today";
    if (day == today - 1) return "Yesterday";
    static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    long long y = 0;
    unsigned m = 1, d = 1;
    history_civil_from_days(day, y, m, d);
    return std::to_string(d) + " " + months[m - 1] + " " + std::to_string(y);
}

// The rows to show, out of all rows of the section (history oldest first, as the browser records it). Every word of
// the search must be in the title or address (bookmarks: or tags), in any case. Bookmarks: folder by folder in the
// order the folders first appear, then the pages without one. History: newest first under its day. Reading list:
// unread first. At most 300; `more` says that some were left out. A row that could not be opened is left out.
inline std::vector<Row> pick(const List& list, std::vector<Row> all, std::int64_t now, bool& more) {
    more = false;
    std::vector<std::string> words;
    {
        std::istringstream in(folded(list.query));
        for (std::string word; in >> word;) words.push_back(word);
    }
    const bool bookmarks = list.section == "bookmarks";
    const bool history = list.section == "history";
    std::vector<Row> out;
    for (Row& row : all) {
        if (!opens(row.url)) continue;
        if (!words.empty()) {
            std::string where = row.title + "\n" + row.url;
            if (bookmarks) where += "\n" + row.tags;
            where = folded(where);
            if (!std::all_of(words.begin(), words.end(), [&](const std::string& w) { return where.find(w) != std::string::npos; }))
                continue;
        }
        out.push_back(std::move(row));
    }
    if (bookmarks) {
        std::map<std::string, std::size_t> place;
        for (const Row& row : out)
            if (!row.group.empty()) place.emplace(row.group, place.size());
        const std::size_t loose = place.size();
        auto rank = [&](const Row& r) { return r.group.empty() ? loose : place.find(r.group)->second; };
        std::stable_sort(out.begin(), out.end(), [&](const Row& a, const Row& b) { return rank(a) < rank(b); });
    } else if (history) {
        std::reverse(out.begin(), out.end());  // equal times: the later visit first
        std::stable_sort(out.begin(), out.end(), [](const Row& a, const Row& b) { return a.time > b.time; });
    } else {
        std::stable_sort(out.begin(), out.end(), [](const Row& a, const Row& b) { return !a.read && b.read; });
    }
    if (out.size() > kMaxRows) {
        out.resize(kMaxRows);
        more = true;
    }
    for (Row& row : out) {
        if (history) row.group = day_heading(row.time, now);
        else if (!bookmarks) row.group.clear();
    }
    return out;
}

// "sideRows({...});" for the panel's view. Every text is written as a JavaScript string that cannot end early.
inline std::string answer_script(const List& list, const std::vector<Row>& rows, bool more) {
    using site_prefs_detail::json_escape;
    std::string out = "sideRows({\"section\":" + json_escape(list.section) + ",\"query\":" + json_escape(list.query) +
                      ",\"number\":" + std::to_string(list.number) + ",\"more\":" + (more ? "true" : "false") + ",\"rows\":[";
    bool first = true;
    for (const Row& r : rows) {
        if (!first) out += ',';
        first = false;
        out += "{\"kind\":" + json_escape(r.kind) + ",\"url\":" + json_escape(r.url) +
               ",\"title\":" + json_escape(first_chars(r.title, kMaxTitleChars)) +
               ",\"group\":" + json_escape(first_chars(r.group, kMaxGroupChars)) +
               ",\"tags\":" + json_escape(first_chars(r.tags, kMaxTagsChars)) + ",\"time\":" + std::to_string(r.time) +
               ",\"read\":" + (r.read ? "true" : "false") + ",\"minutes\":" + std::to_string(r.minutes) + "}";
    }
    return out + "]});";
}

// ==================== PAGE ====================
inline const char* page_css() {
    return R"SIDE(
body{background:var(--panel)}
.side-head{position:sticky;top:0;z-index:1;padding:8px;background:var(--panel);border-bottom:1px solid var(--border)}
.side-line{display:flex;align-items:center;gap:8px}
.side-line .input{flex:1;min-width:0;min-height:36px;font-size:14px}
.btn.side-x{flex:none;width:36px;height:36px;min-height:36px;padding:0}
.side-tabs{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:4px;margin-top:8px}
.side-tab{display:flex;flex-direction:column;align-items:center;justify-content:center;gap:2px;min-width:0;height:44px;padding:2px 4px;border:0;border-radius:8px;background:transparent;color:var(--muted);font:500 12px/1.2 var(--font);cursor:pointer}
.side-tab span{max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.side-tab[aria-selected=true]{background:var(--card);color:var(--fg);box-shadow:inset 0 -2px 0 var(--accent)}
.side-tab[aria-selected=true] svg{color:var(--accent-text)}
.side-body{padding:8px}
.side-private{display:flex;gap:8px;align-items:flex-start;margin:0;padding:8px 12px;color:var(--muted);font-size:13px}
.side-private:empty{padding:0}
.side-private svg{flex:none;width:16px;height:16px;margin-top:2px}
#save{width:100%;margin-bottom:8px}
.side-group{margin:0;padding:12px 8px 4px;color:var(--muted);font-size:12px;font-weight:600}
.side-folder{display:flex;align-items:center;gap:8px;width:100%;height:36px;padding:0 8px;border:0;border-radius:8px;background:transparent;color:var(--fg);font:600 13px var(--font);text-align:left;cursor:pointer}
.side-folder::before{content:"";flex:none;border:4px solid transparent;border-left:6px solid var(--muted);margin-right:-4px}
.side-folder[aria-expanded=true]::before{transform:rotate(90deg)}
.side-folder span:first-child{min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.side-count{color:var(--muted);font-weight:400}
.side-row{display:flex;align-items:center;border-radius:8px}
.side-row:hover{background:var(--card)}
.side-body [data-key]{scroll-margin-top:112px}
.side-loose{margin-top:4px;border-top:1px solid var(--border);border-top-left-radius:0;border-top-right-radius:0}
.side-open{display:flex;flex:1;flex-direction:column;justify-content:center;min-width:0;min-height:44px;padding:4px 8px;border:0;border-radius:8px;background:transparent;color:var(--fg);font:inherit;text-align:left;cursor:pointer}
.side-title{max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-size:13px;font-weight:500}
.side-sub{max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--muted);font-size:12px}
.side-sub>span+span::before{content:" \00b7  "}
.side-row.is-read .side-title{color:var(--muted)}
.btn.side-act{flex:none;width:32px;height:32px;min-height:32px;padding:0}
.side-empty{margin:0;padding:24px 12px;color:var(--muted);font-size:13px;text-align:center}
.side-limit{margin:0;padding:12px 8px;color:var(--muted);font-size:12px}
.side-head :focus-visible,.side-body :focus-visible{outline-offset:-2px}
)SIDE";
}

// The page's script. SIDE_PREFIX and SIDE_SECTION stand before it. Everything that comes from a website or from the
// user is set with textContent or as an attribute value, never as markup.
inline const char* page_script() {
    return R"SIDE(
var q=document.getElementById('q'),list=document.getElementById('list'),save=document.getElementById('save'),
    empty=document.getElementById('empty'),limit=document.getElementById('limit'),said=document.getElementById('status'),
    note=document.getElementById('private'),front=0,
    tabs=Array.prototype.slice.call(document.querySelectorAll('.side-tab'));
var section=SIDE_SECTION,number=0,timer=0,shown=null,folded=new Set(),current='',held=false,waiting=null;
var HINTS={bookmarks:'Search bookmarks',history:'Search history',reading:'Search reading list'};
var NONE={bookmarks:'No bookmarks yet. Press Ctrl+D on a page to keep it.',history:'No pages visited yet.',reading:'Nothing saved for later.'};
// A name set by this script is translated here: the page's translation does not watch attributes.
function tr(s){var i=window.HoreyeusI18n;return i?i.t(s):s;}
function post(m){try{window.webkit.messageHandlers.horeyeus.postMessage(SIDE_PREFIX+m);}catch(_){}}
function ask(){clearTimeout(timer);number++;post('side-list:'+JSON.stringify({section:section,query:q.value,number:number}));}
function make(tag,cls,text){var e=document.createElement(tag);if(cls)e.className=cls;if(text!==undefined)e.textContent=text;return e;}
function icon(name){return document.getElementById('i-'+name).content.firstChild.cloneNode(true);}
function user(cls,text){var e=make('span',cls,text);e.setAttribute('translate','no');return e;}
function host(url){try{var h=new URL(url).hostname.replace(/^www\./,'');return h||url;}catch(_){return url;}}
function clock(t){var d=new Date(t*1000);return ('0'+d.getHours()).slice(-2)+':'+('0'+d.getMinutes()).slice(-2);}
function go(url,tab){post('side-open:'+JSON.stringify({url:url,tab:tab}));}
function items(){return Array.prototype.slice.call(list.querySelectorAll('[data-key]'));}
// The list is one Tab stop: only the current item (and the buttons of its row) can be reached with Tab.
function mark(item){
  current=item?item.getAttribute('data-key'):'';
  items().forEach(function(e){
    var on=e===item;e.tabIndex=on?0:-1;
    if(e.classList.contains('side-open'))Array.prototype.forEach.call(e.parentNode.querySelectorAll('.side-act'),function(b){b.tabIndex=on?0:-1;});
  });
}
function itemOf(e){
  var row=e.closest('.side-row');
  return row?row.querySelector('.side-open'):e.closest('.side-folder');
}
function action(name,label,title,run){
  var b=make('button','btn btn-ghost side-act'),text=label+': '+title;
  b.type='button';b.tabIndex=-1;b.title=text;b.setAttribute('aria-label',text);b.setAttribute('data-act',label);
  b.appendChild(icon(name));b.addEventListener('click',run);return b;
}
function rowNode(r,seen){
  var row=make('div','side-row'+(r.read?' is-read':'')),b=make('button','side-open'),name=r.title||r.url,tip=name+'\n'+r.url;
  b.type='button';b.tabIndex=-1;
  var key=r.kind+' '+r.url;seen[key]=(seen[key]||0)+1;b.setAttribute('data-key',key+' '+seen[key]);
  var title=user('side-title',name),sub=make('span','side-sub');
  title.title=tip;
  if(r.kind==='history'&&r.time>0)sub.appendChild(user('',clock(r.time)));
  var where=user('',host(r.url));where.title=tip;sub.appendChild(where);
  if(r.kind==='bookmark'&&r.tags)sub.appendChild(user('',r.tags.split(',').join(', ')));
  if(r.kind==='reading'&&r.minutes>0)sub.appendChild(make('span','',r.minutes+' min read'));
  b.appendChild(title);b.appendChild(sub);
  b.addEventListener('click',function(e){go(r.url,e.ctrlKey||e.metaKey);});
  b.addEventListener('mousedown',function(e){if(e.button===1)e.preventDefault();});
  b.addEventListener('auxclick',function(e){if(e.button===1){e.preventDefault();go(r.url,true);}});
  row.appendChild(b);
  if(r.kind==='reading'){
    row.appendChild(action(r.read?'unread':'read',r.read?'Mark as unread':'Mark as read',name,function(){
      post('side-read:'+JSON.stringify({url:r.url,read:!r.read}));}));
    row.appendChild(action('x','Remove',name,function(){post('side-remove:'+JSON.stringify({url:r.url}));}));
  }
  return row;
}
function draw(){
  if(!shown)return;
  var rows=shown.rows,searching=shown.query.trim()!=='',frag=document.createDocumentFragment(),seen={},counts=new Map();
  var active=document.activeElement,had=list.contains(active),act=had?active.getAttribute('data-act'):null;
  var at=items().map(function(e){return e.getAttribute('data-key');}).indexOf(current);
  rows.forEach(function(r){if(r.group)counts.set(r.group,(counts.get(r.group)||0)+1);});
  var group=null,closed=false;
  rows.forEach(function(r){
    var loose=false;
    if(r.group!==group){
      loose=r.kind==='bookmark'&&!r.group&&!!group;
      group=r.group;closed=false;
      if(group&&r.kind==='bookmark'){
        var f=make('button','side-folder'),name=group;
        closed=!searching&&folded.has(name);
        f.type='button';f.tabIndex=-1;f.setAttribute('data-key','folder '+name);f.setAttribute('aria-expanded',String(!closed));
        f.appendChild(user('',name));f.appendChild(user('side-count',String(counts.get(name))));
        f.addEventListener('click',function(){
          if(searching)return;
          if(folded.has(name))folded.delete(name);else folded.add(name);
          draw();
        });
        frag.appendChild(f);
      }else if(group){
        frag.appendChild(make('h2','side-group',group));
      }
    }
    if(closed)return;
    var node=rowNode(r,seen);
    if(loose)node.classList.add('side-loose');
    frag.appendChild(node);
  });
  list.replaceChildren(frag);
  var now=items(),same=now.filter(function(e){return e.getAttribute('data-key')===current;})[0];
  var next=same||now[Math.max(0,Math.min(at,now.length-1))];
  mark(next||null);
  if(had){
    // A row that is gone leaves the focus on the one that took its place; after the last one it goes to the search.
    // Without scrolling: a redraw leaves the list where the user has it.
    var stay={preventScroll:true};
    if(!same&&at>=now.length)q.focus(stay);
    else if(next){
      var button=same&&act?next.parentNode.querySelector('[data-act="'+act+'"]'):null;
      (button||next).focus(stay);
    }else q.focus(stay);
  }
  empty.hidden=rows.length>0;
  empty.textContent=rows.length?'':(searching?'Nothing found for '+shown.query.trim()+'.':NONE[shown.section]);
  limit.hidden=!shown.more;
  said.textContent=rows.length+' entries';
}
// The browser's answer, also sent again when bookmarks, history or the reading list change.
function sideRows(d){
  if(!d||d.number<number||d.section!==section)return;
  if(held){waiting=d;return;}  // a redraw between press and release would take the pressed row away
  waiting=null;
  var fresh=!shown||shown.section!==d.section||shown.query!==d.query,y=window.scrollY;
  shown=d;
  if(fresh){current='';}
  draw();
  window.scrollTo(0,fresh?0:y);
}
// After the release, and after the click that comes with it.
function release(){
  if(!held)return;
  held=false;
  if(waiting)setTimeout(function(){var d=waiting;waiting=null;if(d)sideRows(d);},0);
}
document.addEventListener('mousedown',function(){held=true;},true);
document.addEventListener('mouseup',release,true);
document.addEventListener('contextmenu',release,true);  // a menu takes the release with it
document.addEventListener('mousemove',function(e){if(!e.buttons)release();},true);
window.addEventListener('blur',release);
// Beside a private tab the history list is still that of the normal tabs, which the line says.
function showPrivate(){
  var kind=section==='history'?front:0;
  if((note.getAttribute('data-kind')||'0')===String(kind))return;
  note.setAttribute('data-kind',kind);
  note.replaceChildren();
  if(kind)note.append(icon(kind===2?'globe':'shield'),make('span','','History of your normal tabs. This private tab is not recorded.'));
}
function sidePrivate(kind){front=kind;showPrivate();}
// Whether the page in front is a website, which "Save this page" needs.
function sideCanSave(on){save.disabled=!on;}
function choose(name){
  section=name;
  tabs.forEach(function(t){var on=t.getAttribute('data-s')===name;t.setAttribute('aria-selected',String(on));t.tabIndex=on?0:-1;
    if(on)document.getElementById('body').setAttribute('aria-labelledby',t.id);});
  var hint=tr(HINTS[name]);q.placeholder=hint;q.setAttribute('aria-label',hint);
  save.hidden=name!=='reading';
  showPrivate();
}
tabs.forEach(function(t,i){
  t.addEventListener('click',function(){if(t.getAttribute('data-s')!==section){choose(t.getAttribute('data-s'));ask();}});
  t.addEventListener('keydown',function(e){
    var step=e.key==='ArrowRight'?1:e.key==='ArrowLeft'?-1:0;
    if(!step)return;
    e.preventDefault();var n=tabs[(i+step+tabs.length)%tabs.length];n.focus();n.click();
  });
});
q.addEventListener('input',function(){clearTimeout(timer);timer=setTimeout(ask,120);});
q.addEventListener('keydown',function(e){
  var first=items()[0];
  if(e.key==='ArrowDown'&&first){e.preventDefault();mark(first);first.focus();}
});
list.addEventListener('focusin',function(e){var i=itemOf(e.target);if(i)mark(i);});
list.addEventListener('keydown',function(e){
  var all=items(),i=all.indexOf(itemOf(e.target)),n=null;
  if(i<0)return;
  if(e.key==='ArrowDown')n=all[Math.min(i+1,all.length-1)];
  else if(e.key==='ArrowUp')n=i?all[i-1]:q;
  else if(e.key==='Home')n=all[0];
  else if(e.key==='End')n=all[all.length-1];
  if(n){e.preventDefault();n.focus();n.scrollIntoView({block:'nearest'});
    if(n!==q&&n===all[0])window.scrollTo(0,0);}
});
// Escape clears the search. With an empty search the key is left to the browser, which gives the page the focus.
document.addEventListener('keydown',function(e){
  if(e.key==='Escape'&&q.value){e.preventDefault();q.value='';q.focus();ask();}
});
window.addEventListener('focus',function(){if(document.activeElement===document.body)q.focus();});
save.addEventListener('click',function(){post('side-save-page');});
document.getElementById('close').addEventListener('click',function(){post('side-close');});
choose(section);
q.focus();
ask();
)SIDE";
}

inline std::string page_html(const UserConfig& cfg, bool apple) {
    const std::string section = section_name(cfg.side_panel_section) ? cfg.side_panel_section : "bookmarks";
    const std::string prefix = cfg.bridge_token.empty() ? std::string() : "@internal:" + cfg.bridge_token + ":";
    auto tab = [&](const char* name, const char* icon, const char* word) {
        const bool on = section == name;
        return std::string("<button type=\"button\" class=\"side-tab\" role=\"tab\" id=\"tab-") + name + "\" data-s=\"" + name +
               "\" aria-controls=\"body\" aria-selected=\"" + (on ? "true" : "false") + "\" tabindex=\"" + (on ? "0" : "-1") +
               "\" title=\"" + word + "\">" + page_icon(icon) + "<span>" + word + "</span></button>";
    };
    auto glyph = [](const char* id, const char* icon) {
        return std::string("<template id=\"i-") + id + "\">" + page_icon(icon) + "</template>";
    };
    std::ostringstream o;
    o << "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
         "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Side panel // PEROW</title><style>"
      << page_base_css(cfg.palette()) << page_outline_off_css() << page_css() << "</style></head><body>"
      << "<div class=\"side-head\"><div class=\"side-line\">"
         "<input id=\"q\" class=\"input\" type=\"search\" maxlength=\"" << kMaxQueryChars
      << "\" autocomplete=\"off\" spellcheck=\"false\" placeholder=\"Search bookmarks\" aria-label=\"Search bookmarks\">"
         "<button type=\"button\" class=\"btn btn-ghost side-x\" id=\"close\" title=\"Close the side panel\" aria-label=\"Close the side panel\">"
      << page_icon("x") << "</button></div><div class=\"side-tabs\" role=\"tablist\" aria-label=\"Side panel\">"
      << tab("bookmarks", "bookmark", "Bookmarks") << tab("history", "clock", "History") << tab("reading", "book-open", "Reading list")
      << "</div></div><div class=\"side-body\" id=\"body\" role=\"tabpanel\">"
         "<p class=\"side-private\" id=\"private\" role=\"status\"></p>"
         "<button type=\"button\" class=\"btn\" id=\"save\" hidden>Save this page</button>"
         "<div id=\"list\"></div>"
         "<p class=\"side-empty\" id=\"empty\" data-keys=\"Ctrl+D\" hidden></p>"
         "<p class=\"side-limit\" id=\"limit\" hidden>Only the first " << kMaxRows << " are shown. Type to narrow it down.</p>"
         "</div><p class=\"sr-only\" role=\"status\" id=\"status\"></p>"
      << glyph("read", "check") << glyph("unread", "rotate-cw") << glyph("x", "x") << glyph("shield", "shield")
      << glyph("globe", "globe")
      << "<script>var SIDE_PREFIX=" << ExtensionsManager::js_string_literal(prefix) << ",SIDE_SECTION='" << section << "';"
      << page_script()
      << (apple ? "NONE.bookmarks=" + ExtensionsManager::js_string_literal(mac_sentence(
                      cfg.ui_language, "No bookmarks yet. Press Ctrl+D on a page to keep it.", "Ctrl+D", true)) + ";"
                : std::string())
      << "</script></body></html>";
    return o.str();
}
inline std::string page_html(const UserConfig& cfg) { return page_html(cfg, kShortcutsUseMacKeys); }

}  // namespace horeyeus::side_panel
