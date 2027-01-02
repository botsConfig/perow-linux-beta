#pragma once
// The start page with your day (by roman a. s. arco): the date, the to-do list, new articles and what to read next.
// Only a port that sets home_day::source() shows them; without it the start page is unchanged. Nothing is loaded
// for these cards: they show what is stored on this computer. Titles and addresses come from strangers: they reach
// the page only escaped and marked translate="no", links only with http or https.

#include "builtin_extra_pages.hpp"  // extra_html_escape, feeds page (site names), tools_pages (age_text)
#include "feeds_store.hpp"
#include "gtk_icons.hpp"
#include "home_day_api.hpp"
#include "passkeys.hpp"  // Json, json_parse, json_quote
#include "todo_store.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace horeyeus {

// From builtin_pages.hpp, which includes this header before its own definitions.
inline std::string home_hide_card_row(const std::string& id);
inline std::string page_icon(const std::string& name);

namespace home_day {

inline std::function<Day()>& source() {
    static std::function<Day()> s;
    return s;
}

// ==================== NEW ARTICLES ====================
namespace detail {

// Changes whenever one of the feed files is written, added or removed.
inline std::string feed_files_state(const std::string& data_root) {
    namespace fs = std::filesystem;
    std::vector<std::string> files;
    std::error_code ec;
    for (fs::directory_iterator it(fs::path(data_root) / "feeds", ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        const auto size = it->file_size(e);
        const auto time = it->last_write_time(e);
        files.push_back(it->path().filename().string() + ' ' + std::to_string(e ? 0 : size) + ' ' +
                        std::to_string(e ? 0LL : static_cast<long long>(time.time_since_epoch().count())));
    }
    std::sort(files.begin(), files.end());
    std::string out;
    for (const auto& f : files) out += f + '\n';
    return out;
}

}  // namespace detail

// The newest unread articles of all feeds that have a web link. A feed file lies newest first, so only its first
// lines are read, and the result is kept until a file changes.
inline std::vector<Article> newest(const std::string& data_root, std::size_t max) {
    namespace d = feeds::store_detail;
    if (data_root.empty() || max == 0) return {};
    static std::string kept_for;
    static std::vector<Article> kept;
    const std::string state = data_root + '\n' + std::to_string(max) + '\n' + detail::feed_files_state(data_root);
    if (state == kept_for) return kept;

    std::vector<std::pair<std::int64_t, Article>> best;  // (date to order by, article), newest first
    for (const feeds::Feed& feed : feeds::feeds(data_root)) {
        const std::filesystem::path file = d::entries_file(data_root, feed.url);
        std::error_code ec;
        if (file.empty() || std::filesystem::file_size(file, ec) > feeds::kMaxFileBytes || ec) continue;
        std::ifstream in(file, std::ios::binary);
        std::size_t taken = 0, seen_lines = 0;
        for (std::string line; taken < max && seen_lines < feeds::kMaxEntries && std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::vector<std::string> f = d::fields(line);  // id, time, seen, read, link, title, text
            std::int64_t time = 0, seen = 0;
            if (f.size() != 7 || f[0].empty() || !d::number(f[1], time) || !d::number(f[2], seen)) continue;
            ++seen_lines;
            const std::int64_t when = time > 0 ? time : seen;
            if (best.size() == max && when <= best.back().first) break;  // all that follows is older
            if (f[3] != "0" || !feeds::web_address(f[4])) continue;
            Article a;
            a.feed = feed.url;
            a.id = d::one_line(f[0], feeds::kMaxId);
            a.link = f[4];
            a.title = d::one_line(f[5], feeds::kMaxTitle);
            if (a.title.empty()) a.title = a.link;
            a.site = feeds::page_detail::site_name(a.link);
            a.time = time;
            const auto at = std::find_if(best.begin(), best.end(), [&](const auto& b) { return b.first < when; });
            best.insert(at, {when, std::move(a)});
            if (best.size() > max) best.pop_back();
            ++taken;
        }
    }
    kept.clear();
    for (auto& b : best) kept.push_back(std::move(b.second));
    kept_for = state;
    return kept;
}

// ==================== MESSAGES ====================
namespace detail {

inline std::string list_json(const std::vector<todo::Entry>& list) {
    std::string out = "[";
    for (const auto& e : list)
        out += std::string(out.size() > 1 ? "," : "") + "{\"id\":" + passkeys::json_quote(e.id) + ",\"done\":" + (e.done ? "true" : "false") +
               ",\"text\":" + passkeys::json_quote(e.text) + "}";
    return out + "]";
}

inline std::string answer_script(const char* op, const todo::Result& r) {
    return "todoSet({\"op\":\"" + std::string(op) + "\",\"ok\":" + (r.changed ? "true" : "false") + ",\"error\":" + passkeys::json_quote(r.error) +
           ",\"list\":" + list_json(r.list) + "})";
}

inline passkeys::Json object_of(const std::string& text) {
    passkeys::Json j;
    if (text.size() > 8192 || !passkeys::json_parse(text, j, 4) || !j.is_object()) return passkeys::Json();
    return j;
}

}  // namespace detail

inline Answer handle(const std::string& data_root, const std::string& message, std::int64_t now) {
    Answer a;
    a.known = true;
    std::string value;
    auto is = [&](const std::string& name) {
        if (name.back() != ':') return message == name;
        if (message.rfind(name, 0) != 0) return false;
        value = message.substr(name.size());
        return true;
    };
    auto current = [&]() {
        todo::Result r;
        r.list = todo::load(data_root);
        return r;
    };
    if (is("todo-list")) {
        a.script = detail::answer_script("list", current());
    } else if (is("todo-add:")) {
        a.script = detail::answer_script("add", todo::add(data_root, value, now));
    } else if (is("todo-done:")) {
        const passkeys::Json j = detail::object_of(value);
        const passkeys::Json* done = j.find("done");
        a.script = detail::answer_script("done", done && done->is_bool() ? todo::set_done(data_root, j.get_string("id"), done->boolean) : current());
    } else if (is("todo-remove:")) {
        a.script = detail::answer_script("remove", todo::remove(data_root, value));
    } else if (is("todo-restore:")) {
        const passkeys::Json j = detail::object_of(value);
        a.script = detail::answer_script("restore", todo::restore(data_root, j.get_string("text"), j.get_bool("done"), now));
    } else if (is("todo-clear-done")) {
        a.script = detail::answer_script("clear", todo::clear_done(data_root));
    } else if (is("home-article-read:")) {
        const passkeys::Json j = detail::object_of(value);
        const std::string url = j.get_string("url"), id = j.get_string("id");
        // An empty url or id would mark every article read.
        if (feeds::web_address(url) && !id.empty() && id.size() <= 2048) feeds::mark_read(data_root, url, id);
    } else {
        a.known = false;
    }
    return a;
}

// ==================== CARDS ====================
inline std::string date_html(const UserConfig& cfg) {
    if (!source() || !cfg.home_show_greeting) return std::string();
    const std::string& l = cfg.ui_language;
    const char* tag = l == "de" ? "de-DE" : l == "fr" ? "fr-FR" : l == "ru" ? "ru-RU" : l == "es" ? "es-ES" : l == "zh" ? "zh-CN" : "en-GB";
    return "<p class=\"hint\" id=\"home-date\" translate=\"no\" data-lang=\"" + std::string(tag) + "\"></p>";
}

namespace detail {

// One article or saved page: the title, below it the website and one more fact.
inline std::string link_row(const std::string& url, const std::string& title, const std::string& site, const std::string& fact,
                            const std::string& data) {
    std::string o = "<a class=\"row home-link\" href=\"" + extra_html_escape(url) + "\" rel=\"noreferrer\"" + data +
                    "><div class=\"grow\"><span class=\"row-title\" translate=\"no\">" + extra_html_escape(title) +
                    "</span><span class=\"row-desc\"><span translate=\"no\">" + extra_html_escape(site) + "</span>";
    if (!fact.empty()) o += "<span>, </span><span>" + extra_html_escape(fact) + "</span>";
    return o + "</span></div></a>";
}

}  // namespace detail

inline std::string cards_html(const UserConfig& cfg, std::int64_t now) {
    return source() ? cards_html(cfg, now, source()()) : std::string();
}

// The same for a day the caller has already asked for.
inline std::string cards_html(const UserConfig& cfg, std::int64_t now, const Day& day) {
    const char* open = cfg.beta.get(beta::kHome) == "stage" ? "" : " open";  // as the cards beside them
    std::ostringstream o;
    if (!cfg.is_home_card_hidden("todo")) {
        const std::string state = "{\"op\":\"start\",\"list\":" + detail::list_json(todo::load(day.data_root)) + "}";
        o << "<details class=\"card\" id=\"home-todo\" open data-state=\"" << extra_html_escape(state) << "\"><summary>To do</summary>"
          << "<input type=\"text\" class=\"input\" id=\"todo-new\" maxlength=\"200\" autocomplete=\"off\" placeholder=\"Add something to do\" aria-label=\"Add something to do\">"
          << "<p class=\"site-err\" id=\"todo-err\" role=\"alert\"></p><div class=\"todo-open\" id=\"todo-open\"></div>"
          << "<details class=\"todo-done\" id=\"todo-done\" hidden><summary></summary><div id=\"todo-done-list\"></div>"
          << "<button type=\"button\" class=\"btn btn-ghost btn-sm\" id=\"todo-clear\">Clear done</button></details>"
          << "<template id=\"todo-x\">" << page_icon("x") << "</template>" << home_hide_card_row("todo") << "</details>"
          << "<div id=\"todo-undo\" class=\"toast\" role=\"status\" hidden><span>Removed</span> <b id=\"todo-undo-msg\" translate=\"no\"></b> "
             "<a href=\"#\" id=\"todo-undo-btn\">Undo</a></div>";
    }
    if (day.is_private) return o.str();
    if (day.follows && !cfg.is_home_card_hidden("articles")) {
        o << "<details class=\"card\" id=\"home-articles\"" << open << "><summary>New articles</summary>";
        for (std::size_t i = 0; i < day.articles.size() && i < 5; ++i) {
            const Article& a = day.articles[i];
            if (!feeds::web_address(a.link)) continue;
            o << detail::link_row(a.link, a.title, a.site, tools_pages_detail::age_text(now, a.time),
                                  " data-feed=\"" + extra_html_escape(a.feed) + "\" data-id=\"" + extra_html_escape(a.id) + "\"");
        }
        o << "<p class=\"muted\" id=\"home-articles-none\"" << (day.articles.empty() ? "" : " hidden") << ">Nothing new.</p><div class=\"row\"><span class=\"row-desc\">";
        if (day.loaded > 0 && now - day.loaded > feeds::kDaySeconds) {
            const long long days = (now - day.loaded) / feeds::kDaySeconds;
            o << "Last loaded " << days << (days == 1 ? " day ago." : " days ago.");
        }
        o << "</span><a class=\"btn btn-sm\" href=\"perow://feeds/\">All articles</a></div>" << home_hide_card_row("articles") << "</details>";
    }
    if (cfg.home_show_reading) {
        o << "<details class=\"card\" id=\"home-reading\"" << open << "><summary>Read next</summary>";
        std::size_t shown = 0;
        for (const Read& r : day.read) {
            if (shown == 3) break;
            if (!feeds::web_address(r.url)) continue;
            o << detail::link_row(r.url, r.title.empty() ? r.url : r.title, feeds::page_detail::site_name(r.url),
                                  r.minutes > 0 ? std::to_string(r.minutes) + " min read" : std::string(), std::string());
            ++shown;
        }
        if (!shown) o << "<p class=\"muted\">Nothing saved for later.</p>";
        o << "<div class=\"row\"><span class=\"row-desc\"></span><a class=\"btn btn-sm\" href=\"perow://reading/\">Reading list</a></div>"
          << home_hide_card_row("reading") << "</details>";
    }
    return o.str();
}

// ==================== STYLE AND SCRIPT ====================
inline const char* style() {
    return R"CSS(
#home-date{margin-top:4px;font-size:16px;font-variant-numeric:tabular-nums}
@media(min-width:900px){.layout-shelf .hero:has(h1):has(.searchpill){grid-auto-flow:row dense}
.layout-shelf .hero:has(h1) #home-date{grid-column:1}
.layout-shelf .hero:has(h1) .searchpill{grid-column:2;grid-row:span 2}}
.todo-open{max-height:320px;overflow-y:auto}
.todo-row{display:flex;align-items:center;gap:12px;min-height:44px;border-bottom:1px solid var(--border)}
.todo-row:last-child{border-bottom:0}
body:not(.hl) .todo-row{border-bottom:0}
body:not(.hl) #home-date{order:-1;margin:0 0 4px;font-size:14px}
.todo-row input{flex:none;width:16px;height:16px;margin:0;accent-color:var(--accent)}
.todo-text{flex:1;min-width:0;font-size:14px;text-align:left;overflow-wrap:anywhere}
.todo-text label{display:block;padding:8px 0;cursor:pointer}
.todo-x{flex:none;width:32px;height:32px;min-height:32px;padding:0;color:var(--muted)}
.todo-done>summary{cursor:pointer;padding:8px 0;font-size:13px;font-weight:500;color:var(--muted)}
.todo-done .todo-text,.todo-done .todo-text a{color:var(--muted);text-decoration:line-through}
#todo-clear{margin-top:8px}
#todo-err{margin:4px 0 0}
#todo-undo-msg{max-width:240px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
#home-articles .row-title,#home-reading .row-title{display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:2;overflow:hidden;overflow-wrap:anywhere}
#home-articles .row-desc,#home-reading .row-desc{overflow-wrap:anywhere}
)CSS";
}

inline const char* script() {
    return R"JS(
(function(){
const el=id=>document.getElementById(id);
// Looks again at the next minute, at the latest after 15 s (the computer may have slept); not at all while hidden.
let parts=null,clockTimer=0;
function clock(){const d=el('home-date');clearTimeout(clockTimer);if(!d||document.hidden)return;const now=new Date();
 parts=parts||[{weekday:'long'},{day:'numeric',month:'long'},{hour:'2-digit',minute:'2-digit',hourCycle:'h23'}].map(o=>new Intl.DateTimeFormat(d.dataset.lang,o));
 const s=parts.map(f=>f.format(now)).join(', ');if(d.textContent!==s)d.textContent=s;
 clockTimer=setTimeout(clock,Math.min(15000,60020-now.getTime()%60000));}
let list=[],pend={},undo=null,undoTimer=0;
const field=()=>el('todo-new');
const rowOf=id=>Array.from(document.querySelectorAll('.todo-row')).find(r=>r.dataset.id===id);
function focusRow(id,ctl){const r=id&&rowOf(id),c=r&&r.querySelector(ctl);if(!c)return false;const d=r.closest('details.todo-done');if(d)d.open=true;c.focus();return true;}
function row(e){const r=document.createElement('div'),c=document.createElement('input'),t=document.createElement('span'),x=document.createElement('button');
 r.className='todo-row';r.dataset.id=e.id;c.type='checkbox';c.id='todo-c-'+e.id;c.className='todo-tick';c.checked=!!e.done;t.className='todo-text';t.setAttribute('translate','no');
 if(/^https?:\/\/[^\s]+$/i.test(e.text)){const a=document.createElement('a');a.href=e.text;a.rel='noreferrer';a.textContent=e.text;t.appendChild(a);c.setAttribute('aria-label',e.text);}
 else{const l=document.createElement('label');l.htmlFor=c.id;l.textContent=e.text;t.appendChild(l);}
 x.type='button';x.className='btn btn-ghost btn-sm todo-x';x.title='Remove';x.setAttribute('aria-label','Remove: '+e.text);
 const icon=el('todo-x');if(icon)x.appendChild(icon.content.cloneNode(true));r.append(c,t,x);return r;}
function draw(){const open=list.filter(e=>!e.done),done=list.filter(e=>e.done);
 el('todo-open').replaceChildren(...open.map(row));el('todo-done-list').replaceChildren(...done.map(row));
 const d=el('todo-done');d.hidden=!done.length;d.querySelector('summary').textContent='Done ('+done.length+')';}
function hideUndo(){clearTimeout(undoTimer);const b=el('todo-undo');if(b)b.hidden=true;undo=null;}
function showUndo(p){const tile=el('tile-undo');if(tile)tile.hidden=true;undo=p;el('todo-undo-msg').textContent=p.text;el('todo-undo').hidden=false;
 clearTimeout(undoTimer);undoTimer=setTimeout(hideUndo,5000);}
window.todoSet=function(s){if(!el('home-todo'))return;const op=s.op||'',p=s.ok?pend[op]:null;delete pend[op];
 const before=JSON.stringify(list);list=Array.isArray(s.list)?s.list:[];
 el('todo-err').textContent=s.error==='full'?'The list is full. Clear the done ones first.':s.error==='save'?'The list could not be saved.':'';
 const a=document.activeElement,r=a&&a.closest?a.closest('.todo-row'):null,keep=r?r.dataset.id:'';
 const ctl=a&&a.classList&&a.classList.contains('todo-x')?'.todo-x':a&&a.tagName==='A'?'a':'.todo-tick';
 const same=op!=='start'&&!s.error&&before===JSON.stringify(list);
 if(!same)draw();
 if(p&&op==='add'){const f=field();if(f.value===p.text)f.value='';f.focus();}
 else if(p&&(op==='done'||op==='remove')){if(!focusRow(p.next,p.ctl))field().focus();if(op==='remove')showUndo(p);}
 else if(p&&op==='restore'){const back=list.find(e=>e.text===p.text&&p.known.indexOf(e.id)<0);if(back)focusRow(back.id,'.todo-tick');}
 else if(keep&&!same)focusRow(keep,ctl);};
const next=r=>r.nextElementSibling?r.nextElementSibling.dataset.id:'';
document.addEventListener('keydown',e=>{const f=e.target;if(e.key!=='Enter'||e.isComposing||!f||f.id!=='todo-new')return;e.preventDefault();
 const text=f.value;if(!text.trim()||(pend.add&&pend.add.text===text))return;const mine=pend.add={text:text};post('todo-add:'+text);
 setTimeout(()=>{if(pend.add===mine)delete pend.add;},2000);});
document.addEventListener('change',e=>{const c=e.target;if(!c||!c.classList||!c.classList.contains('todo-tick'))return;const r=c.closest('.todo-row');
 pend.done={next:next(r),ctl:'.todo-tick'};post('todo-done:'+JSON.stringify({id:r.dataset.id,done:c.checked}));});
document.addEventListener('click',e=>{const t=e.target&&e.target.closest?e.target:null;if(!t)return;
 const x=t.closest('.todo-x');if(x){const r=x.closest('.todo-row'),item=list.find(i=>i.id===r.dataset.id);if(!item)return;
  pend.remove={next:next(r),ctl:'.todo-x',text:item.text,done:item.done};post('todo-remove:'+item.id);return;}
 if(t.closest('#todo-clear')){post('todo-clear-done');return;}
 if(t.closest('#todo-undo-btn')){e.preventDefault();if(!undo)return;pend.restore={text:undo.text,known:list.map(i=>i.id)};
  post('todo-restore:'+JSON.stringify({text:undo.text,done:!!undo.done}));hideUndo();}});
// "Hide this card" on Read next switches its setting off; the shared handler would treat it as a card without one.
document.addEventListener('click',e=>{const b=e.target&&e.target.closest?e.target.closest('[data-hide-card="reading"]'):null;if(!b)return;
 e.preventDefault();e.stopImmediatePropagation();post('cfg_home_show:reading:0');const c=b.closest('details.card');if(c)c.remove();},true);
function opened(e){const a=e.target&&e.target.closest?e.target.closest('#home-articles a[data-id]'):null;if(!a||(e.type==='auxclick'&&e.button!==1))return;
 post('home-article-read:'+JSON.stringify({url:a.dataset.feed,id:a.dataset.id}));
 // Removed after the click: a link that has left the page is not followed.
 setTimeout(()=>{a.remove();if(!document.querySelector('#home-articles a[data-id]')){const n=el('home-articles-none');if(n)n.hidden=false;}},0);}
document.addEventListener('click',opened);document.addEventListener('auxclick',opened);
// Another window may have changed the list.
function ask(){if(el('home-todo'))post('todo-list');}
document.addEventListener('visibilitychange',()=>{if(!document.hidden){ask();clock();}});
window.addEventListener('focus',ask);window.addEventListener('pageshow',e=>{if(e.persisted)ask();});
document.addEventListener('DOMContentLoaded',()=>{clock();
 const tile=el('tile-undo');if(tile)new MutationObserver(()=>{if(!tile.hidden)hideUndo();}).observe(tile,{attributes:true,attributeFilter:['hidden']});
 const box=el('home-todo');if(box){try{window.todoSet(JSON.parse(box.dataset.state));}catch(_){}}});
})();
)JS";
}

}  // namespace home_day
}  // namespace horeyeus
