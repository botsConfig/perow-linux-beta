#pragma once
// perow://devices/ "Your devices" (by roman a. s. arco): the page's HTML and script, drawn from sync_view::View, and the
// card "Tabs on other devices" that perow://tabs/ shows too. Pure: the browser fills the view and handles the messages.
// Names, titles and addresses come from another device: all of them are escaped and marked translate="no".
//
// Messages posted: sync-show  sync-join:{"code","address"}  sync-cancel  sync-now  sync-remove:<id>
// sync-name:{"id","name"}  sync-what:<bookmarks|tabs|settings|auto>=<0|1>  sync-answer:<bring|later|delete|keep>  sync-here

#include "page_art.hpp"
#include "platform.hpp"
#include "sync_model.hpp"
#include "sync_view.hpp"
#include "tools_pages.hpp"

#include <cstdint>
#include <ctime>
#include <sstream>
#include <string>
#include <vector>

namespace horeyeus::sync_page {

namespace detail {

inline std::string esc(const std::string& s) { return escape_html(s); }

inline std::string name_span(const std::string& name) { return "<span translate=\"no\">" + esc(name) + "</span>"; }

// A text that may quote a name: escaped, the quoted name kept out of the translation.
inline std::string with_name(const std::string& text, const std::string& name) {
    std::string out = esc(text);
    const std::string quoted = "\xE2\x80\x9C" + esc(name) + "\xE2\x80\x9D";
    const size_t at = name.empty() ? std::string::npos : out.find(quoted);
    if (at != std::string::npos) out.replace(at, quoted.size(), "\xE2\x80\x9C" + name_span(name) + "\xE2\x80\x9D");
    return out;
}

inline std::string counted(size_t n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

// Line icons with the shapes of "devices" and "warning" in gtk_icons.hpp.
inline std::string line_icon(const char* path) {
    return std::string("<svg class=\"ki\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"1.8\" "
                       "stroke-linecap=\"round\" stroke-linejoin=\"round\" aria-hidden=\"true\"><path d=\"") + path + "\"/></svg>";
}
inline std::string devices_icon() { return line_icon("M17 8V5H3V15H11 M1.5 19H11 M15 11H22V21H15Z M18 18H19"); }
inline std::string warning_icon() { return line_icon("M12 3.5L21.5 20H2.5Z M12 10V14 M12 17V17.1"); }

inline std::string error_line(const std::string& inner) {
    return "<p class=\"dv-err\" role=\"alert\">" + warning_icon() + "<span>" + inner + "</span></p>";
}

inline std::string button(const char* cls, const std::string& attrs, const char* text) {
    return std::string("<button type=\"button\" class=\"btn") + cls + "\" " + attrs + ">" + text + "</button>";
}

inline std::string platform_name(const std::string& p) {
    if (p == "linux") return "Linux";
    if (p == "windows") return "Windows";
    if (p == "macos") return "macOS";
    if (p == "android") return "Android";
    if (p == "ios") return "iOS";
    return p;
}

// Seconds the local time is ahead of UTC at that moment.
inline int local_offset_seconds(int64_t ms) {
    const std::time_t t = static_cast<std::time_t>(ms / 1000);
    std::tm here{}, utc{};
    platform::local_time_safe(t, here);
    if (!platform::utc_time_safe(t, utc)) return 0;
    int days = here.tm_yday - utc.tm_yday;
    if (days > 1) days = -1;        // the year turned between the two
    else if (days < -1) days = 1;
    return days * 86400 + (here.tm_hour - utc.tm_hour) * 3600 + (here.tm_min - utc.tm_min) * 60;
}

}  // namespace detail

// "just now", "5 minutes ago", "2 hours ago", "yesterday at 14:20", "2027-01-02"; "" for never.
inline std::string ago_text(int64_t now_ms, int64_t then_ms, int offset_seconds) {
    if (then_ms <= 0) return "";
    const int64_t s = (now_ms - then_ms) / 1000;
    if (s < 60) return "just now";
    if (s < 3600) return detail::counted(static_cast<size_t>(s / 60), "minute", "minutes") + " ago";
    const int64_t now_local = now_ms / 1000 + offset_seconds, then_local = then_ms / 1000 + offset_seconds;
    const int64_t days = now_local / 86400 - then_local / 86400;
    if (days <= 0) return detail::counted(static_cast<size_t>(s / 3600), "hour", "hours") + " ago";
    std::tm t{};
    char buf[32] = "";
    if (!platform::utc_time_safe(static_cast<std::time_t>(then_local), t)) return "";
    if (std::strftime(buf, sizeof buf, days == 1 ? "yesterday at %H:%M" : "%Y-%m-%d", &t) == 0) return "";
    return buf;
}

inline std::string synced_text(int64_t now_ms, int64_t then_ms, int offset_seconds) {
    const std::string ago = ago_text(now_ms, then_ms, offset_seconds);
    if (ago.empty()) return "Not synced yet";
    return (ago == "just now" ? "Synced " : "Last synced ") + ago;
}

// The card "Tabs on other devices"; "" without a device. It needs no script of its own page.
inline std::string others_html(const std::vector<sync_view::OtherTabs>& others, int64_t now_ms, size_t shown = 20) {
    using detail::esc;
    if (others.empty()) return "";
    const int offset = detail::local_offset_seconds(now_ms);
    std::ostringstream o;
    o << "<style>.dv-others h3{font-size:14px;font-weight:600;margin:16px 0 4px;overflow-wrap:anywhere}"
         ".dv-tab>a{flex:1;min-width:0;color:var(--fg);text-decoration:none}.dv-tab>a:hover .row-title{color:var(--accent-text)}"
         ".dv-tab a span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
         ".dv-dev:not(.dv-all)>.dv-rest{display:none}"
         // While the tabs page is searched, the rows behind "Show all" are searched too.
         "body:has(#tb-q:not(:placeholder-shown)) .dv-dev>.dv-rest{display:flex}"
         "body:has(#tb-q:not(:placeholder-shown)) .dv-showall{display:none}</style>"
         "<section class=\"card dv-others\"><h2>Tabs on other devices</h2>";
    for (const sync_view::OtherTabs& d : others) {
        o << "<div class=\"dv-dev\" data-dev=\"" << esc(d.id) << "\"><h3>" << detail::name_span(d.name);
        const std::string ago = ago_text(now_ms, d.time_ms, offset);
        if (!ago.empty()) o << " &middot; <span>" << ago << "</span>";
        o << "</h3>";
        size_t n = 0;
        for (const sync_view::OpenTab& t : d.tabs) {
            std::string scheme = t.url.substr(0, 8);
            for (char& c : scheme)
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            if (scheme.rfind("http://", 0) != 0 && scheme != "https://") continue;  // never anything that could run
            const std::string url = esc(t.url), title = esc(t.title.empty() ? t.url : t.title);
            o << "<div class=\"row dv-tab" << (n++ >= shown ? " dv-rest" : "") << "\" data-other data-url=\"" << url << "\">"
              << "<a target=\"_blank\" rel=\"noreferrer noopener\" href=\"" << url << "\"><span class=\"row-title\" translate=\"no\">"
              << title << "</span><span class=\"row-desc\" translate=\"no\">" << url << "</span></a></div>";
        }
        if (n == 0) o << "<p class=\"muted\">No open tabs there.</p>";
        if (n > shown)
            o << "<button type=\"button\" class=\"btn btn-sm dv-showall\" onclick=\"this.parentNode.classList.add('dv-all');"
                 "this.hidden=true\">Show all " << n << "</button>";
        o << "</div>";
    }
    o << "</section>";
    return o.str();
}

namespace detail {

// A device row, and with id "" and `self` this device.
inline std::string device_row(const sync_view::Device& d, bool self, int64_t now_ms, int offset) {
    const std::string id = esc(d.id), name = esc(d.name);
    const std::string platform = name_span(platform_name(d.platform));
    std::ostringstream o;
    o << "<div class=\"row dv-row\" data-id=\"" << id << "\"><div class=\"dv-what\">" << devices_icon()
      << "<div><span class=\"row-title\" translate=\"no\">" << name << "</span><span class=\"row-desc\">";
    if (self) {
        o << "<span>This device</span> &middot; " << platform;
    } else {
        o << platform << " &middot; ";
        if (d.error == "not-found" || d.error == "no-network") o << "<span>Not reachable.</span> ";
        o << "<span>" << synced_text(now_ms, d.synced_ms, offset) << "</span>";
    }
    o << "</span>";
    if (!self && !d.error.empty()) {
        const std::string text = sync_model::sync_error_text(d.error, d.name);
        if (!text.empty()) o << error_line(with_name(text, d.name));
        if (d.error == "refused") o << button(" btn-sm", "id=\"dv-again-" + id + "\" data-again", "Connect again");
    }
    o << "</div></div><div class=\"row-ctl\">"
      << button(" btn-sm", "id=\"dv-ren-" + id + "\" data-ren aria-label=\"Rename " + name + "\"", "Rename");
    if (!self) o << button(" btn-del btn-sm", "id=\"dv-del-" + id + "\" data-del aria-label=\"Remove " + name + "\"", "Remove");
    o << "</div><form class=\"dv-name\" autocomplete=\"off\" hidden><input class=\"input\" type=\"text\" maxlength=\"40\" id=\"dv-in-" << id
      << "\" aria-label=\"Name of the device\" value=\"" << name << "\">"
      << "<button type=\"submit\" class=\"btn btn-primary btn-sm\" id=\"dv-save-" << id << "\">Save</button>"
      << button(" btn-sm", "id=\"dv-nc-" + id + "\" data-nc", "Cancel") << "</form>";
    if (!self) {
        o << "<div class=\"confirm\" role=\"group\" aria-label=\"Remove " << name << "?\"><span>Remove \xE2\x80\x9C" << name_span(d.name)
          << "\xE2\x80\x9D? It gets nothing new from now on. What is already there stays there.</span>"
          << button(" btn-del btn-sm", "id=\"dv-yes-" + id + "\" data-yes", "Remove")
          << button(" btn-sm", "id=\"dv-no-" + id + "\" data-no", "Cancel") << "</div>";
    }
    o << "</div>";
    return o.str();
}

inline std::string ways(bool hidden) {
    return std::string("<div class=\"actions dv-ways\"") + (hidden ? " data-more hidden" : "") + ">" +
           button(" btn-primary", "id=\"dv-show\" data-show", "Show a code") + button("", "id=\"dv-typeb\" data-type", "Type a code") +
           "</div>";
}

// The shown code; a code that is too old with its button; or "".
inline std::string code_card(const sync_view::View& v) {
    std::ostringstream o;
    if (!v.code.empty()) {
        std::string signs;
        for (const char c : v.code)
            if (c != '-' && c != ' ') signs += c;
        const size_t half = signs.size() / 2;
        const std::string shown = signs.substr(0, half) + "-" + signs.substr(half);
        std::string spoken;
        for (size_t i = 0; i < signs.size(); ++i) {
            if (i) spoken += i == half ? ", hyphen, " : ", ";
            spoken += signs[i];
        }
        const int64_t left = v.code_until_ms > v.now_ms ? (v.code_until_ms - v.now_ms + 999) / 1000 : 0;
        o << "<section class=\"card dv-codecard\"><div class=\"dv-live\"><div class=\"dv-code\" role=\"img\" translate=\"no\" aria-label=\""
          << esc(spoken) << "\">" << esc(shown) << "</div>" << button(" btn-sm", "id=\"dv-copy\" data-copy=\"" + esc(shown) + "\"", "Copy code");
        for (const std::string& a : v.addresses) o << "<p class=\"muted\"><span>Address:</span> " << name_span(a) << "</p>";
        o << "<p>Type this code on your other device. Both must be in the same network.</p>"
          << "<p class=\"muted\" data-left=\"" << left << "\">Valid for " << left / 60 << ":" << (left % 60 < 10 ? "0" : "") << left % 60
          << "</p></div><div class=\"dv-old\" hidden><p>This code is too old.</p>"
          << button(" btn-primary", "id=\"dv-new\" data-show", "Show a new code") << "</div>"
          << button("", "id=\"dv-cancel\" data-cancel", "Cancel") << "</section>";
    } else if (v.show_error == "expired" || v.show_error == "code-burnt") {
        o << "<section class=\"card dv-codecard\">" << error_line(esc(sync_model::show_error_text(v.show_error)))
          << "<div class=\"actions\">" << button(" btn-primary", "id=\"dv-new\" data-show", "Show a new code")
          << button("", "id=\"dv-cancel\" data-cancel", "Cancel") << "</div></section>";
    }
    return o.str();
}

inline std::string switch_row(const char* key, const char* title, const char* desc, bool on) {
    return std::string("<div class=\"row\"><div><span class=\"row-title\">") + title + "</span><span class=\"row-desc\">" + desc +
           "</span></div><div class=\"row-ctl\"><label class=\"switch\"><span class=\"sr-only\">" + title +
           "</span><input type=\"checkbox\" role=\"switch\" autocomplete=\"off\" id=\"dv-sw-" + key + "\" data-what=\"" + key + "\"" +
           (on ? " checked" : "") + "><span class=\"track\"></span></label></div></div>";
}

inline const char* css() {
    return "<style>.wrap{max-width:720px}.dv-row{flex-wrap:wrap}.dv-what{display:flex;gap:12px;align-items:flex-start;flex:1 1 220px;min-width:0}"
           ".dv-what>div{min-width:0;overflow-wrap:anywhere}.dv-name{display:flex;flex-wrap:wrap;gap:8px;width:100%}.dv-name .input{flex:1 1 200px;width:auto}"
           ".dv-row .confirm{width:100%}.dv-row .confirm>span{overflow-wrap:anywhere}"
           ".dv-err{display:flex;gap:4px;align-items:flex-start;margin:4px 0;color:var(--danger);font-size:13px}.dv-err:empty{display:none}"
           ".dv-codecard{text-align:center}.dv-codecard .actions{justify-content:center}"
           ".dv-code{font:700 40px/1.3 ui-monospace,monospace;letter-spacing:.08em;margin-bottom:8px;user-select:all}"
           ".dv-ways{margin-top:12px}.empty .dv-ways{justify-content:center}.dv-typing .dv-ways{display:none}"
           "#dv-type label{display:block;margin:0 0 4px;font-size:14px;font-weight:500}#dv-code{width:24ch;max-width:100%;font-family:ui-monospace,monospace}"
           "#dv-type details{margin:12px 0}#dv-type summary{cursor:pointer}#dv-type details label{margin-top:8px}"
           "@media(max-width:640px){.dv-row .row-ctl{width:100%;justify-content:flex-start}}"
           "@media(max-width:480px){.dv-code{font-size:28px}}</style>";
}

inline const char* script() {
    return R"DVJS(
// The real bridge: the built-in pages' post() is later rerouted through a reload, which would take typed text away.
var dvPost=post,DV={code:false,join:false,seen:false,body:null,end:0,timer:0,left:-1,more:false,off:''};
function dvEl(i){return document.getElementById(i);}
function dvAll(s,r){return Array.prototype.slice.call((r||document).querySelectorAll(s));}
function dvFocus(i){var e=dvEl(i);if(e&&!e.disabled&&e.offsetParent)e.focus();}
function dvMore(on){DV.more=on;dvAll('#dv-body [data-more]').forEach(function(w){w.hidden=!on;});}
function dvAsk(row,on){row.querySelector('.confirm').classList.toggle('show',on);row.querySelector('.row-ctl').hidden=on;}
function dvRename(row,on){row.querySelector('.dv-name').hidden=!on;row.querySelector('.row-ctl').hidden=on;}
function dvSigns(){return dvEl('dv-code').value.replace(/[\s-]/g,'');}
function dvLooking(on){var g=dvEl('dv-go');g.textContent=on?'Looking for the device\u2026':'Connect';g.disabled=on||dvSigns().length!==10;}
function dvShut(){return !document.body.classList.contains('dv-typing');}
function dvType(on){dvEl('dv-type').hidden=!on;document.body.classList.toggle('dv-typing',on);
if(!on){dvEl('dv-code').value='';dvEl('dv-address').value='';dvEl('dv-joinerr').textContent='';dvEl('dv-more').open=false;DV.seen=false;dvLooking(false);}}
function dvClock(){var p=document.querySelector('#dv-body [data-left]');if(!p)return;
var s=Math.max(0,Math.ceil((DV.end-Date.now())/1000)),t=Math.floor(s/60)+':'+(s%60<10?'0':'')+s%60;
var text='Valid for '+t;if(p.textContent!==text)p.textContent=text;
if((s===60||s===10)&&DV.left!==s)dvEl('dv-say').textContent=text;DV.left=s;
if(!s){var c=p.closest('.dv-codecard');c.querySelector('.dv-live').hidden=true;c.querySelector('.dv-old').hidden=false;}}
function dvStart(){var p=document.querySelector('#dv-body [data-left]');
if(!p){clearInterval(DV.timer);DV.timer=0;return;}
DV.end=Date.now()+1000*(+p.getAttribute('data-left'));if(!DV.timer)DV.timer=setInterval(dvClock,500);dvClock();}
function dvRow(id){return dvAll('#dv-body .dv-row').filter(function(r){return r.dataset.id===id;})[0];}
function dvDraw(html){var b=dvEl('dv-body'),a=document.activeElement,f=a&&a.id&&b.contains(a)?a.id:'';
var open=dvAll('details[open]',b).map(function(d){return d.id;});
var all=dvAll('.dv-dev.dv-all',b).map(function(d){return d.dataset.dev;});
var names=dvAll('.dv-name:not([hidden])',b).map(function(n){var i=n.querySelector('input');return [n.closest('.dv-row').dataset.id,i.value,i.selectionStart,i.selectionEnd];});
var asks=dvAll('.confirm.show',b).map(function(c){return c.closest('.dv-row').dataset.id;});
var had=!!dvEl('dv-bring');
b.innerHTML=html;
open.forEach(function(i){var d=dvEl(i);if(d)d.open=true;});
dvAll('.dv-dev',b).forEach(function(d){if(all.indexOf(d.dataset.dev)<0)return;d.classList.add('dv-all');var s=d.querySelector('.dv-showall');if(s)s.hidden=true;});
names.forEach(function(n){var r=dvRow(n[0]);if(!r)return;dvRename(r,true);var i=r.querySelector('.dv-name input');i.value=n[1];i.setSelectionRange(n[2],n[3]);});
asks.forEach(function(id){var r=dvRow(id);if(r&&r.querySelector('.confirm'))dvAsk(r,true);});
dvMore(DV.more);if(f)dvFocus(f);if(!had&&dvEl('dv-bring'))dvFocus('dv-bring');}
function dvState(s){if(s.off){dvType(false);dvMore(false);}
DV.code=s.code;DV.join=s.join;
if(s.join){DV.seen=true;DV.off='';if(dvShut())dvType(true);dvLooking(true);dvEl('dv-joinerr').textContent='';}
else if(s.err){if(dvShut()&&s.err===DV.off)return;DV.seen=false;if(dvShut())dvType(true);dvLooking(false);
var e=dvEl('dv-joinerr');if(e.getAttribute('data-text')!==s.err||!e.textContent){e.textContent=s.err;e.setAttribute('data-text',s.err);}
if(s.more)dvEl('dv-more').open=true;}
else if(DV.seen){dvType(false);dvMore(false);}
dvEl('dv-joinwarn').hidden=!dvEl('dv-joinerr').textContent;}
window.dvShow=function(s){if(s.body!==DV.body){DV.body=s.body;dvDraw(s.body);dvStart();}if(s.code)dvMore(false);dvState(s);};
function dvCopy(t){var a=document.createElement('textarea');a.value=t;a.style.position='fixed';a.style.opacity='0';
document.body.appendChild(a);a.select();try{document.execCommand('copy');}catch(_){}a.remove();}
function dvInit(s){DV.body=dvEl('dv-body').innerHTML;dvStart();dvState(s);if(dvEl('dv-bring'))dvFocus('dv-bring');else if(!dvEl('dv-type').hidden)dvFocus('dv-code');
dvEl('dv-code').addEventListener('input',function(){if(!DV.join)dvLooking(false);});
dvEl('dv-typeform').addEventListener('submit',function(e){e.preventDefault();if(dvEl('dv-go').disabled)return;
dvEl('dv-joinerr').textContent='';dvEl('dv-joinwarn').hidden=true;DV.join=true;DV.off='';dvLooking(true);
dvPost('sync-join:'+JSON.stringify({code:dvSigns().toUpperCase(),address:dvEl('dv-address').value.trim()}));});
dvEl('dv-typecancel').addEventListener('click',function(){DV.off=dvEl('dv-joinerr').getAttribute('data-text')||'';
if(DV.join){DV.join=false;dvPost('sync-cancel');}dvType(false);dvFocus('dv-typeb');});
document.addEventListener('click',function(e){var b=e.target.closest('#dv-body button');if(!b)return;var r=b.closest('.dv-row'),d=b.dataset;
if(b.hasAttribute('data-show')){dvType(false);dvPost('sync-show');}
else if(b.hasAttribute('data-type')){if(DV.code){DV.code=false;dvPost('sync-cancel');}dvType(true);dvFocus('dv-code');}
else if(b.hasAttribute('data-cancel'))dvPost('sync-cancel');
else if(b.hasAttribute('data-copy'))dvCopy(d.copy);
else if(b.id==='dv-another'||b.hasAttribute('data-again')){dvMore(true);dvFocus('dv-show');}
else if(b.id==='dv-now'){b.disabled=true;b.textContent='Syncing\u2026';DV.body=null;dvPost('sync-now');}
else if(b.hasAttribute('data-answer'))dvPost('sync-answer:'+d.answer);
else if(b.hasAttribute('data-here'))dvPost('sync-here');
else if(!r)return;
else if(b.hasAttribute('data-ren')){dvRename(r,true);var i=r.querySelector('.dv-name input');i.focus();i.select();}
else if(b.hasAttribute('data-nc')){dvRename(r,false);r.querySelector('.dv-name input').value=r.querySelector('.row-title').textContent;r.querySelector('[data-ren]').focus();}
else if(b.hasAttribute('data-del')){dvAll('#dv-body .confirm.show').forEach(function(c){dvAsk(c.closest('.dv-row'),false);});dvAsk(r,true);r.querySelector('[data-no]').focus();}
else if(b.hasAttribute('data-no')){dvAsk(r,false);r.querySelector('[data-del]').focus();}
else if(b.hasAttribute('data-yes')){dvAsk(r,false);dvPost('sync-remove:'+r.dataset.id);}});
document.addEventListener('submit',function(e){var f=e.target.closest('.dv-name');if(!f)return;e.preventDefault();
var r=f.closest('.dv-row'),n=f.querySelector('input').value.trim();if(!n)return;dvRename(r,false);r.querySelector('[data-ren]').focus();
dvPost('sync-name:'+JSON.stringify({id:r.dataset.id,name:n}));});
document.addEventListener('change',function(e){var w=e.target.getAttribute('data-what');if(w)dvPost('sync-what:'+w+'='+(e.target.checked?'1':'0'));});
document.addEventListener('keydown',function(e){if(e.key!=='Escape')return;var r=e.target.closest&&e.target.closest('.dv-row');if(!r)return;
var c=r.querySelector('.confirm.show'),n=r.querySelector('.dv-name:not([hidden])');if(!c&&!n)return;e.preventDefault();
r.querySelector(c?'[data-no]':'[data-nc]').click();});
window.addEventListener('pagehide',function(){if(DV.code||DV.join)dvPost('sync-cancel');});}
)DVJS";
}

// What dvShow and dvInit take, without the body.
inline std::string state_js(const sync_view::View& v) {
    const bool on = v.off == sync_view::Off::No;
    const std::string err = on && !v.joining && !v.join_error.empty() ? sync_model::join_error_text(v.join_error) : std::string();
    return std::string("off:") + (on ? "false" : "true") + ",code:" + (on && !v.code.empty() ? "true" : "false") +
           ",join:" + (on && v.joining ? "true" : "false") + ",err:" + extra_json_string(err) +
           ",more:" + (on && v.join_error == "not-found" ? "true" : "false");
}

}  // namespace detail

// Everything that changes. `light`: the art of a light theme.
inline std::string body_html(const sync_view::View& v, bool light) {
    using detail::button;
    using detail::esc;
    std::ostringstream o;
    if (v.off != sync_view::Off::No) {
        const char* title = "Sync is not available";
        const char* text = "A part of PEROW is missing. Install PEROW again.";
        if (v.off == sync_view::Off::Tor) {
            title = "Sync is off while the whole browser uses Tor";
            text = "Other devices in your network would see this one.";
        } else if (v.off == sync_view::Off::AppWindow) {
            title = "Sync works in a normal window of PEROW.";
            text = "";
        } else if (v.off == sync_view::Off::Elsewhere) {
            title = "Your devices is open in another window";
            text = "Only one window at a time connects to other devices.";
        }
        o << "<section class=\"card\"><div class=\"empty\"><p class=\"empty-title\">" << title << "</p>";
        if (*text) o << "<p class=\"muted\">" << text << "</p>";
        if (v.off == sync_view::Off::Elsewhere) o << button(" btn-primary", "id=\"dv-here\" data-here", "Use it here");
        o << "</div></section>";
        return o.str();
    }

    if (v.many) {
        o << "<section class=\"card\"><h2>\xE2\x80\x9C" << detail::name_span(v.many_name) << "\xE2\x80\x9D deleted "
          << detail::counted(v.many_count, "bookmark", "bookmarks") << ". Delete them here too?</h2><div class=\"actions\">"
          << button(" btn-del", "id=\"dv-delete\" data-answer=\"delete\"", "Delete here too")
          << button(" btn-primary", "id=\"dv-keep\" data-answer=\"keep\"", "Keep them")
          << "</div><p class=\"muted\">Keep them puts them back on the other device too.</p></section>";
    }
    if (v.ask) {
        o << "<section class=\"card\"><h2>Bring both lists together?</h2><p>" << detail::counted(v.ask_here, "bookmark", "bookmarks")
          << " here, " << v.ask_there << " on \xE2\x80\x9C" << detail::name_span(v.ask_name) << "\xE2\x80\x9D. Nothing is deleted.</p>"
          << "<div class=\"actions\">" << button(" btn-primary", "id=\"dv-bring\" data-answer=\"bring\"", "Bring together")
          << button("", "id=\"dv-later\" data-answer=\"later\"", "Not now") << "</div></section>";
    }
    const std::string forget = v.forget_failed_name.empty() ? std::string()
        : detail::error_line("\xE2\x80\x9C" + detail::name_span(v.forget_failed_name) +
                             "\xE2\x80\x9D could not be removed. Check that the disk is not full, then try again.");
    const std::string code = detail::code_card(v);
    const std::string show_error = code.empty() && !v.show_error.empty()
        ? detail::error_line(esc(sync_model::show_error_text(v.show_error))) : std::string();

    if (v.devices.empty()) {
        o << forget << "<div class=\"empty\">" << art::img("mascot/connected", light, 180, 146)
          << "<p class=\"empty-title\">Use your bookmarks on two computers</p>"
             "<p class=\"muted\">Connect another PEROW once with a code. Then both have the same bookmarks, and you see the open "
             "tabs of the other one. Everything goes directly from device to device in your own network.</p>";
        if (code.empty()) o << detail::ways(false) << show_error;
        o << "</div>" << code;
        return o.str();
    }

    const int offset = detail::local_offset_seconds(v.now_ms);
    o << "<section class=\"card\"><h2>Devices</h2>" << forget;
    sync_view::Device self;
    self.name = v.self_name;
    self.platform = v.self_platform;
    o << detail::device_row(self, true, v.now_ms, offset);
    for (const sync_view::Device& d : v.devices) o << detail::device_row(d, false, v.now_ms, offset);
    o << "<div class=\"actions\">"
      << (v.syncing ? button(" btn-primary", "id=\"dv-now\" disabled", "Syncing\xE2\x80\xA6")
                    : button(" btn-primary", "id=\"dv-now\"", "Sync now"));
    if (code.empty()) o << button("", "id=\"dv-another\"", "Connect another device");
    o << "</div><div role=\"status\">";
    if (v.done && !v.syncing) {
        if (v.done_in == 0 && v.done_out == 0) o << "<p class=\"muted\">Everything was the same already.</p>";
        else o << "<p class=\"muted\">Done: " << detail::counted(v.done_in, "bookmark", "bookmarks") << " came in, " << v.done_out
               << " went out.</p>";
    }
    o << "</div>";
    if (code.empty()) o << detail::ways(true) << show_error;
    o << "</section>" << code;

    o << "<section class=\"card\"><h2>What is synced</h2>"
      << detail::switch_row("bookmarks", "Bookmarks", "Only web pages. Folders and tags too.", v.bookmarks)
      << detail::switch_row("tabs", "Open tabs", "Your other devices see titles and addresses of your tabs, never of isolated or Tor tabs.", v.tabs)
      << detail::switch_row("settings", "Settings", "Theme, start page, search engine, zoom and reader. Nothing about privacy.", v.settings)
      << detail::switch_row("auto", "Sync by itself", "10 seconds after a change and every 10 minutes, while both are on.", v.by_itself)
      << "</section><details class=\"card\" id=\"dv-stays\"><summary>What stays on this device</summary><ul>"
         "<li>Passwords, passkeys and one-time codes</li><li>Cookies and sign-ins</li><li>History and downloads</li>"
         "<li>Isolated, Tor and Driftline tabs</li><li>Privacy, Tor and proxy settings and site permissions</li>"
         "<li>Extensions, own scripts and AI settings</li></ul></details>"
      << others_html(v.others, v.now_ms);
    return o.str();
}

inline std::string page_html(const sync_view::View& v, const UserConfig* cfg = nullptr) {
    const UserConfig fallback;
    const bool light = (cfg ? *cfg : fallback).palette().is_light;
    const bool on = v.off == sync_view::Off::No;
    const bool typing = on && (v.joining || !v.join_error.empty());
    std::ostringstream body;
    body << detail::css()
         << "<section class=\"card\" id=\"dv-type\"" << (typing ? "" : " hidden") << "><form id=\"dv-typeform\" autocomplete=\"off\" novalidate>"
            "<label for=\"dv-code\">Code of the other device</label>"
            "<input class=\"input\" type=\"text\" id=\"dv-code\" maxlength=\"24\" spellcheck=\"false\" autocapitalize=\"characters\" "
            "placeholder=\"XXXXX-XXXXX\">"
            "<p class=\"dv-err\" id=\"dv-joinwarn\" hidden>" << detail::warning_icon() << "<span id=\"dv-joinerr\" role=\"alert\"></span></p>"
            "<details id=\"dv-more\"><summary>The other device is not found?</summary>"
            "<label for=\"dv-address\">Address of the other device</label>"
            "<input class=\"input\" type=\"text\" id=\"dv-address\" spellcheck=\"false\" placeholder=\"192.168.1.20:45000\">"
            "<p class=\"muted\">The other device shows its address under its code. A firewall may block the connection: allow PEROW "
            "there for your home network.</p></details>"
            "<div class=\"actions\"><button type=\"submit\" class=\"btn btn-primary\" id=\"dv-go\" disabled>Connect</button>"
         << detail::button("", "id=\"dv-typecancel\"", "Cancel") << "</div></form></section>"
         << "<div id=\"dv-body\">" << body_html(v, light) << "</div>"
         << "<div class=\"sr-only\" id=\"dv-say\" role=\"status\"></div>"
         << "<script>dvInit({" << detail::state_js(v) << "});</script>";
    return tools_pages_detail::page("Your devices", "", "", body.str(), detail::script(), "Your devices", cfg);
}

inline std::string update_script(const sync_view::View& v, bool light) {
    return "window.dvShow&&dvShow({body:" + extra_json_string(body_html(v, light)) + "," + detail::state_js(v) + "})";
}

}  // namespace horeyeus::sync_page
