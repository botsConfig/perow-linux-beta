#pragma once
// Removing many visits from the history page: the "history-remove-many:" and "history-remove-site:" messages, and
// the markup, style and script of the selection bar and of the line above one website's visits. by roman a. s. arco

#include "history_select_api.hpp"
#include "passkeys.hpp"  // Json, json_parse

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace horeyeus::history_select {

// ==================== MESSAGES ====================
inline constexpr size_t kMaxUrls = 500;  // addresses per message
inline constexpr size_t kMaxMessageBytes = 4 * 1024 * 1024;
inline constexpr size_t kMaxHostBytes = 253;

// {"urls":["https://...", ...]} with 1 to 500 addresses and nothing else. An address has no length limit of its own:
// whatever the history holds can be removed from it.
inline std::optional<std::vector<std::string>> parse_urls(const std::string& json) {
    passkeys::Json j;
    if (json.size() > kMaxMessageBytes || !passkeys::json_parse(json, j, 4) || !j.is_object() || j.members.size() != 1)
        return std::nullopt;
    const passkeys::Json* v = j.find("urls");
    if (!v || !v->is_array() || v->items.empty() || v->items.size() > kMaxUrls) return std::nullopt;
    std::vector<std::string> urls;
    urls.reserve(v->items.size());
    for (const auto& item : v->items) {
        if (!item.is_string() || item.string.empty()) return std::nullopt;
        urls.push_back(item.string);
    }
    return urls;
}

// {"host":"example.org"} and nothing else: a host name, returned in lower case. An address, a path or a port is none.
inline std::optional<std::string> parse_host(const std::string& json) {
    passkeys::Json j;
    if (json.size() > 4096 || !passkeys::json_parse(json, j, 2) || !j.is_object() || j.members.size() != 1) return std::nullopt;
    const passkeys::Json* v = j.find("host");
    if (!v || !v->is_string() || v->string.empty() || v->string.size() > kMaxHostBytes) return std::nullopt;
    std::string host = v->string;
    bool named = false;
    for (char& c : host) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        const bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (!alnum && c != '.' && c != '-') return std::nullopt;
        named = named || alnum;
    }
    if (!named) return std::nullopt;
    return host;
}

// ==================== PAGE MARKUP ====================
// The controls are drawn only where the messages are handled. Every title passed in is already HTML-escaped.
#if (defined(__linux__) && !defined(__APPLE__)) || defined(_WIN32)
inline constexpr bool kDrawn = true;
#else
inline constexpr bool kDrawn = false;
#endif

inline std::string head_button_html(bool has_rows) {
    if (!kDrawn) return std::string();
    return std::string("<button type=\"button\" class=\"btn\" id=\"hist-pick\" aria-pressed=\"false\"") + (has_rows ? "" : " disabled") +
           ">Select</button>";
}

// How many visits a row stands for, where it is more than one.
inline std::string row_visits_attr(int visits) {
    if (!kDrawn || visits < 2) return std::string();
    return " data-v=\"" + std::to_string(visits) + "\"";
}

inline std::string row_tick_html(const std::string& title) {
    if (!kDrawn) return std::string();
    return "<label class=\"pick-c\"><input type=\"checkbox\" data-pick autocomplete=\"off\" aria-label=\"Select " + title + "\"></label>";
}

// The site line and the bar stand above the rows, inside the list card.
inline std::string bar_html() {
    if (!kDrawn) return std::string();
    return "<div class=\"hist-site\" id=\"hist-site\" hidden></div>"
           "<div class=\"sel-bar\" id=\"hist-bar\" role=\"group\" aria-label=\"Selected pages\" hidden>"
           "<label class=\"sel-all\"><input type=\"checkbox\" id=\"hist-all\" autocomplete=\"off\"> Select all</label>"
           "<span class=\"muted\" id=\"hist-sel\" role=\"status\" aria-live=\"polite\">0 selected</span>"
           "<button type=\"button\" class=\"btn btn-sm btn-del\" id=\"hist-del\" disabled>Delete</button>"
           "<button type=\"button\" class=\"btn btn-sm btn-ghost\" id=\"hist-done\">Done</button></div>";
}

inline std::string toast_html() {
    if (!kDrawn) return std::string();
    return "<div class=\"toast\" id=\"hist-toast\" role=\"status\" aria-live=\"polite\" hidden></div>";
}

inline std::string style_html() {
    if (!kDrawn) return std::string();
    return R"CSS(<style>
.sel-bar{position:sticky;top:0;z-index:5;display:flex;flex-wrap:wrap;align-items:center;gap:8px;min-height:48px;margin-bottom:8px;padding:8px 0;background:var(--panel);border-bottom:1px solid var(--border)}
.sel-all{display:flex;align-items:center;gap:8px;min-height:32px;margin-right:8px;cursor:pointer}
.pick-c{display:none;place-items:center;flex:none;width:32px;height:32px;margin:0 -8px;cursor:pointer}
[data-picking] .pick-c{display:grid}[data-picking] .hist-row>.btn{display:none}[data-picking] .hist-row{cursor:pointer}
#hist-pick[aria-pressed=true]{border-color:var(--accent)}
.hist-site{display:flex;flex-wrap:wrap;align-items:center;gap:8px;margin-bottom:12px}.hist-host{font-weight:600;margin-right:8px;overflow-wrap:anywhere}
.sel-bar[data-asking]>:not(.sel-q),.hist-site[data-asking]>:not(.sel-q){display:none!important}.sel-q{display:contents}
</style>)CSS";
}

// Goes after the page's own script and uses its post(), histParse(), filterHist() and clearHistSearch(). histSiteHost
// follows PrivacyManager::extract_site_host, so that the number in a question is the number of visits that go.
inline std::string script_html() {
    if (!kDrawn) return std::string();
    std::string s = R"SEL(<script>(function(){
var MAX=500,LIMIT=900000;
function byId(id){return document.getElementById(id);}
var main=document.querySelector('main.wrap'),pick=byId('hist-pick'),bar=byId('hist-bar'),all=byId('hist-all'),status=byId('hist-sel'),
 del=byId('hist-del'),site=byId('hist-site'),search=byId('hist-q'),tips=document.querySelector('.hist-tips'),toast=byId('hist-toast');
var last=null,asked=null,timer=0;
function rows(){return Array.prototype.slice.call(document.querySelectorAll('[data-hist]'));}
function visible(){return rows().filter(function(r){return r.style.display!=='none';});}
function tick(r){return r.querySelector('[data-pick]');}
function picked(){return rows().filter(function(r){return tick(r).checked;});}
function picking(){return main.hasAttribute('data-picking');}
/* hs-begin: the host the browser removes by (extract_site_host, then without "www.") */
function histSiteHost(url){var s=String(url).replace(/^\s+|\s+$/g,''),p=s.indexOf('://');
 if(p>=0){var sc=s.slice(0,p).toLowerCase();if(sc!=='http'&&sc!=='https')return '';s=s.slice(p+3);}
 else if(/^(about|data|javascript|perow|horeyeus):/.test(s))return '';
 var c=s.search(/[\/?#]/);if(c>=0)s=s.slice(0,c);
 var at=s.lastIndexOf('@');if(at>=0)s=s.slice(at+1);
 var port=s.lastIndexOf(':');if(port>=0)s=s.slice(0,port);
 s=s.replace(/^[.\s]+/,'').replace(/\s+$/,'').replace(/\.+$/,'').toLowerCase();
 if(!s||s.length>253||s.indexOf('..')>=0||!/^[a-z0-9.\-]+$/.test(s))return '';
 return s.length>4&&s.indexOf('www.')===0?s.slice(4):s;}
function histUnder(h,site){return h===site||h.slice(-site.length-1)==='.'+site;}
/* hs-end */
function make(tag,cls,text){var e=document.createElement(tag);e.className=cls;if(text!==undefined)e.textContent=text;return e;}
function button(cls,text,fn){var b=make('button','btn btn-sm '+cls,text);b.type='button';b.addEventListener('click',fn);return b;}
function closeAsk(focus){if(!asked)return;var a=asked;asked=null;a.q.remove();a.box.removeAttribute('data-asking');if(focus)a.back.focus();}
function ask(box,parts,yes,back){closeAsk();var q=make('div','sel-q'),text=make('span','muted');text.setAttribute('role','alert');
 parts.forEach(function(p){text.appendChild(typeof p==='string'?document.createTextNode(p):p);});
 var no=button('btn-ghost','Cancel',function(){closeAsk(true);});
 q.appendChild(text);q.appendChild(button('btn-del','Delete',function(){closeAsk();yes();}));q.appendChild(no);
 box.appendChild(q);box.setAttribute('data-asking','');asked={box:box,q:q,back:back};no.focus();}
function canSend(){try{return !!(BRIDGE_PREFIX&&window.webkit.messageHandlers.horeyeus);}catch(_){return false;}}
function failed(){toast.textContent='The history could not be changed.';toast.hidden=false;clearTimeout(timer);
 timer=setTimeout(function(){toast.hidden=true;},5000);}
/* Takes the rows away and returns the one the focus goes to: the next that stays, else the previous. */
function drop(gone){var list=rows(),at=0;while(at<list.length&&!gone(list[at]))at++;
 function stays(r){return !gone(r)&&r.style.display!=='none';}
 var next=list.slice(at+1).filter(stays)[0]||list.slice(0,at).reverse().filter(stays)[0];
 list.filter(gone).forEach(function(r){r.parentNode.removeChild(r);});
 last=null;filterHist();return next;}
)SEL";
    s += R"SEL(function deleteUrls(urls){
 var parts=[[]],size=0;
 urls.forEach(function(u){var n=JSON.stringify(u).length+1;if(size+n>LIMIT&&parts[parts.length-1].length){parts.push([]);size=0;}parts[parts.length-1].push(u);size+=n;});
 if(!canSend()||urls.some(function(u){return JSON.stringify(u).length>LIMIT;})){failed();return;}
 parts.forEach(function(p){post('history-remove-many:'+JSON.stringify({urls:p}));});
 var next=drop(function(r){return urls.indexOf(r.dataset.url)>=0;});
 if(next&&picking())tick(next).focus();else if(!pick.disabled)pick.focus();else search.focus();
}
function deleteSite(host){
 if(!canSend()){failed();return;}
 post('history-remove-site:'+JSON.stringify({host:host}));
 drop(function(r){return histUnder(histSiteHost(r.dataset.url),host);});
 clearHistSearch();
}
/* The one website the search shows, how many visits of it go, and whether subdomains are among them; else null. */
function oneSite(){
 var q=histParse(search.value);if(!q.site||q.text||q.title||q.before||q.after||!visible().length)return null;
 var host=histSiteHost(q.site)||q.site,n=0,sub=false,exact=false;
 rows().forEach(function(r){var h=histSiteHost(r.dataset.url);if(!h||!histUnder(h,host))return;
  if(h===host)exact=true;else sub=true;n+=parseInt(r.dataset.v||'1',10)||1;});
 if(!n||(host.indexOf('.')<0&&(sub||!exact)))return null;
 return {host:host,n:n,sub:sub};
}
function named(cls,text){var e=make('span',cls,text);e.setAttribute('translate','no');return e;}
function showSite(){
 var s=picking()?null:oneSite();
 site.textContent='';site.hidden=!s;tips.hidden=!!s;
 if(!s)return;
 var b=button('btn-del',s.n===1?'Delete the visit':'Delete all '+s.n+' visits',function(){
  ask(site,['Delete '+s.n+(s.n===1?' visit to ':' visits to '),named('',s.host),(s.sub?' and its subdomains':'')+'? Cookies and sign-ins stay.'],
   function(){deleteSite(s.host);},b);});
 site.appendChild(named('hist-host',s.host));site.appendChild(b);site.appendChild(button('btn-ghost','Show everything',function(){clearHistSearch();}));
}
function refresh(){
 var n=picked().length,v=visible(),open=v.some(function(r){return !tick(r).checked;});
 status.textContent=n>=MAX&&open?'500 selected. That is the most at once.':n+' selected';
 del.disabled=!n;
 all.checked=v.length>0&&(n>=MAX||!open);
 all.indeterminate=!all.checked&&n>0;
}
/* Ticks the rows in order, as long as there is room. */
function tickAll(list){var n=picked().length;list.forEach(function(r){if(!tick(r).checked&&n<MAX){tick(r).checked=true;n++;}});}
function ticked(row,shift){
 if(tick(row).checked&&picked().length>MAX)tick(row).checked=false;
 if(shift&&last){var v=visible(),a=v.indexOf(last),b=v.indexOf(row);if(a>=0&&b>=0)tickAll(v.slice(Math.min(a,b),Math.max(a,b)+1));}
 last=row;closeAsk();refresh();
}
function setPicking(on){
 closeAsk();
 if(on&&!rows().length)return;
 if(!on){rows().forEach(function(r){tick(r).checked=false;});last=null;}
 main.toggleAttribute('data-picking',on);bar.hidden=!on;pick.setAttribute('aria-pressed',on?'true':'false');
 document.querySelectorAll('.hist-s a[data-host]').forEach(function(a){if(on)a.setAttribute('tabindex','-1');else a.removeAttribute('tabindex');});
 refresh();showSite();
}
function endPicking(){setPicking(false);pick.focus();}
)SEL";
    s += R"SEL(var filter=window.filterHist;
window.filterHist=function(){
 filter();closeAsk();
 var any=rows().length>0;pick.disabled=!any;
 if(picking()){
  if(!any){setPicking(false);return;}
  rows().forEach(function(r){if(r.style.display==='none')tick(r).checked=false;});
  refresh();
 }
 showSite();
};
pick.addEventListener('click',function(){setPicking(!picking());if(picking())all.focus();});
byId('hist-done').addEventListener('click',endPicking);
all.addEventListener('change',function(){closeAsk();if(all.checked)tickAll(visible());else rows().forEach(function(r){tick(r).checked=false;});refresh();});
del.addEventListener('click',function(){
 var sel=picked();if(!sel.length)return;
 var urls=[];sel.forEach(function(r){if(urls.indexOf(r.dataset.url)<0)urls.push(r.dataset.url);});
 if(sel.length===1){deleteUrls(urls);return;}
 ask(bar,['Delete '+urls.length+(urls.length===1?' page':' pages')+' from the history? This cannot be undone.'],function(){deleteUrls(urls);},del);
});
document.addEventListener('mousedown',function(e){if(picking()&&e.shiftKey&&e.target.closest('[data-hist]'))e.preventDefault();});
document.addEventListener('click',function(e){
 if(!picking())return;
 var row=e.target.closest('[data-hist]');if(!row)return;
 var box=tick(row);
 if(e.target===box){ticked(row,e.shiftKey);return;}
 if(e.target.closest('.pick-c'))return;
 var a=e.target.closest('a');if(a&&(e.ctrlKey||e.metaKey)&&!a.hasAttribute('data-host'))return;
 e.preventDefault();if(a)e.stopPropagation();
 box.checked=e.shiftKey||!box.checked;ticked(row,e.shiftKey);
},true);
document.addEventListener('keydown',function(e){
 if(e.key!=='Escape'||e.defaultPrevented||e.target.id==='hist-q')return;
 if(asked){e.preventDefault();closeAsk(true);}else if(picking()){e.preventDefault();endPicking();}
});
})();</script>)SEL";
    return s;
}

}  // namespace horeyeus::history_select
