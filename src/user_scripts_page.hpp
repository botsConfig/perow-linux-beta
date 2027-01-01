#pragma once
// perow://scripts, "User scripts" (by roman a. s. arco). Names, websites and code are untrusted text: escaped, and
// marked translate="no" where they stand alone. The page posts script-add:{"text":...}, script-on:<id>,
// script-off:<id> and script-remove:<id>; the browser does it and loads the page again.
// Included by builtin_extra_pages.hpp; tools_pages.hpp, which every user of that header includes, has the page frame.

#include "config.hpp"
#include "keybinds.hpp"
#include "text_util.hpp"
#include "ui_i18n.hpp"
#include "user_scripts.hpp"

#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

namespace horeyeus {

namespace tools_pages_detail {
// Defined in tools_pages.hpp, which includes builtin_extra_pages.hpp before its own definitions.
inline std::string page(const std::string& title, const std::string& subtitle, const std::string& actions_html,
                        const std::string& body_html, const std::string& script, const std::string& footer_label,
                        const UserConfig* cfg, bool user_title, bool user_subtitle);
}  // namespace tools_pages_detail

namespace user_scripts {

inline bool is_request(const std::string& url) {
#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
    std::string low = url.substr(0, 16);
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return low.rfind("perow://scripts", 0) == 0 && (low.size() == 15 || low[15] == '/' || low[15] == '?' || low[15] == '#');
#else
    (void)url;
    return false;
#endif
}

// ==================== ROWS ====================
inline std::string joined(const std::vector<std::string>& list, std::size_t count) {
    std::string out;
    for (std::size_t i = 0; i < list.size() && i < count; ++i) out += (i ? ", " : "") + list[i];
    return out;
}

// "Runs on a.org, b.org"; from six websites on only two are named and the rest counted.
inline std::string runs_on_text(const std::vector<std::string>& hosts) {
    if (hosts.size() < 6) return "Runs on " + joined(hosts, hosts.size());
    return "Runs on " + joined(hosts, 2) + " and " + std::to_string(hosts.size() - 2) + " more";
}

inline std::string needs_text(const std::vector<std::string>& needs) {
    if (needs.empty()) return std::string();
    if (needs.size() == 1) return "Needs " + needs[0] + ", which PEROW does not have.";
    if (needs.size() == 2) return "Needs " + needs[0] + " and 1 more thing PEROW does not have.";
    return "Needs " + needs[0] + " and " + std::to_string(needs.size() - 1) + " more things PEROW does not have.";
}

// palette_keys: the keys of Quick find as they are shown, "" when it has none. fresh: added from its own page just now.
// "Show code" is a line of its own below the rest, so that opening it moves nothing above it.
inline std::string row_html(const Info& info, const std::string& palette_keys, bool fresh = false) {
    const Script& s = info.script;
    const std::string id = escape_html(s.id), name = escape_html(s.name);
    const bool nowhere = !s.by_hand && info.hosts.empty() && !info.all_sites;
    const bool off = nowhere || (!s.by_hand && info.bad_exclude);  // it cannot be switched on
    const bool unnamed = !s.by_hand && s.name == kUnnamed;
    std::string o = "<div class=\"row\" data-id=\"" + id + "\"" + (s.by_hand ? " data-hand" : "") + (fresh ? " data-new" : "") +
                    "><div class=\"sc-main\">";
    o += std::string("<span class=\"row-title\"><span") + (unnamed ? "" : " translate=\"no\"") + ">" + name + "</span>";
    if (!info.version.empty()) o += " <span class=\"muted\" translate=\"no\">" + escape_html(info.version) + "</span>";
    o += "</span>";
    if (s.by_hand) {
        o += "<span class=\"badge\">Runs when you start it</span><span class=\"row-desc\">" +
             escape_html(palette_keys.empty() ? std::string("Open a website, open Quick find and type the script's name.")
                                              : "Open a website, press " + palette_keys + " and type the script's name.") +
             "</span>";
    } else if (nowhere) {
        o += "<span class=\"row-desc\" id=\"why-" + id + "\">" + kNoSites + "</span>";
    } else if (info.all_sites) {
        o += "<span class=\"pill danger\">Runs on all websites</span>";
    } else {
        o += "<span class=\"row-desc\">" + escape_html(runs_on_text(info.hosts)) + "</span>";
    }
    if (!s.by_hand && !nowhere && info.bad_exclude) o += "<span class=\"row-desc\" id=\"why-" + id + "\">" + kBadExclude + "</span>";
    if (!info.needs.empty()) o += "<span class=\"row-desc\">" + escape_html(needs_text(info.needs)) + "</span>";
    o += "</div><div class=\"row-ctl\">";
    if (!s.by_hand)
        o += "<label class=\"switch\"><span class=\"sr-only\">Turn on " + name + "</span><input type=\"checkbox\" role=\"switch\" autocomplete=\"off\"" +
             (s.on ? " checked" : "") + (off ? " disabled aria-describedby=\"why-" + id + "\"" : std::string()) +
             "><span class=\"track\"></span></label>";
    o += "<button type=\"button\" class=\"btn btn-del btn-sm sc-del\" aria-label=\"Remove " + name + "\">Remove</button>"
         "<div class=\"confirm\" role=\"group\" aria-labelledby=\"ask-" + id + "\"><span id=\"ask-" + id + "\">Remove " + name +
         "? Its code is deleted from PEROW.</span><button type=\"button\" class=\"btn btn-sm btn-del\" data-yes>Remove</button>"
         "<button type=\"button\" class=\"btn btn-sm\" data-no>Cancel</button></div></div>";
    o += "<details class=\"ck-tech sc-code\"><summary>Show code</summary>";
    if (!info.description.empty()) o += "<p translate=\"no\">" + escape_html(info.description) + "</p>";
    if (!info.hosts.empty()) o += "<p translate=\"no\">" + escape_html(joined(info.hosts, info.hosts.size())) + "</p>";
    // The parser drops one line break after <pre>, so one is written for it.
    o += "<pre translate=\"no\">\n" + escape_html(s.by_hand ? s.code : info.text) + "</pre></details></div>";
    return o;
}

// ==================== PAGE ====================
inline const char* page_css() {
    return "#sc-new label{display:block;margin:0 0 var(--s2)}#sc-new textarea{display:block}#sc-name-box{margin-top:var(--s3)}"
           "#sc-add{margin-top:var(--s3)}#sc-err{margin:var(--s2) 0 0;color:var(--danger);font-weight:500}#sc-err:empty,#sc-said:empty,#sc-status:empty{margin:0}"
           "#sc-status,#sc-said{margin:var(--s2) 0 0}"
           "#sc-list .row{flex-wrap:wrap;row-gap:var(--s1)}#sc-list .row-ctl{margin-left:auto;max-width:100%}"
           "#sc-list .sc-code{flex:0 0 100%;min-width:0;overflow-wrap:anywhere}"
           "#sc-list .sc-main{overflow-wrap:anywhere}#sc-list .confirm span{overflow-wrap:anywhere;min-width:0}"
           "#sc-list .badge,#sc-list .pill{margin:var(--s1) 0}"
           "#sc-list pre{max-height:320px;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere;margin:var(--s2) 0 0;"
           "padding:var(--s3);border:1px solid var(--border);border-radius:var(--r-ctl);background:var(--bg);color:var(--fg);"
           "font:12px ui-monospace,'DejaVu Sans Mono',monospace}";
}

// Runs in <head>; BRIDGE_PREFIX and post() come from the page frame.
inline const char* page_js() {
    return R"SCJS(
var KEY='hy_scripts',busy=false,hand=false;
var SAY={header:'This is not a user script. It has no header.',big:'This script is larger than 500 KB.',
 full:'You have 100 scripts. Remove one to add another.',name:'Enter a name.',save:'This could not be saved.'};
function el(i){return document.getElementById(i);}
function rows(){return Array.prototype.slice.call(document.querySelectorAll('#sc-list [data-id]'));}
function row(id){return rows().filter(function(r){return r.dataset.id===id;})[0]||null;}
function ids(){return rows().map(function(r){return r.dataset.id;});}
function keep(s){s.t=Date.now();s.y=window.scrollY;try{sessionStorage.setItem(KEY,JSON.stringify(s));}catch(_){}}
// parse_bookmarklet's rule: "javascript:..." with, if it has one, its name in a first line "// @name ...". Else null.
function split(t){var rest=t.replace(/^\ufeff/,'').trim(),name='',nl,body;
 if(rest.indexOf('//')===0){nl=rest.indexOf('\n');if(nl<0)return null;body=rest.slice(2,nl).trim();
  if(body!=='@name'&&body.indexOf('@name ')!==0)return null;
  name=body.slice(5).trim();rest=rest.slice(nl+1).trim();}
 return /^javascript:/i.test(rest)?{name:name,code:rest}:null;}
function isMark(t){return split(t)!==null;}
// The same rule as the browser's: only comments before the header, and it has an end.
function hasHeader(t){var inside=false,comment=false,a=t.replace(/^\ufeff/,'').split('\n'),i,l,e;
 for(i=0;i<a.length;i++){l=a[i].trim();
  if(inside){if(l.indexOf('//')===0&&l.slice(2).trim()==='==/UserScript==')return true;continue;}
  if(comment){e=l.indexOf('*/');if(e<0)continue;comment=false;l=l.slice(e+2).trim();}
  while(l.indexOf('/*')===0){e=l.indexOf('*/',2);comment=e<0;l=comment?'':l.slice(e+2).trim();}
  if(!l||l==="'use strict';"||l==='"use strict";')continue;
  if(l.indexOf('//')!==0)return false;
  inside=l.slice(2).trim()==='==UserScript==';}
 return false;}
// A name field nobody typed in says what the first line says.
function form(){var t=el('sc-text').value,mark=isMark(t);el('sc-name-box').hidden=!mark;
 if(mark&&!hand)el('sc-name').value=split(t).name.slice(0,100);
 el('sc-add').disabled=busy||!t.trim();}  // a missing name leaves "Add" live: the press says what is missing
function fail(text){el('sc-err').textContent=text;}
function idle(){busy=false;el('sc-add').textContent='Add';form();}
function add(){
 var t=el('sc-text').value,mark=isMark(t),name=el('sc-name').value.replace(/\s+/g,' ').trim();
 var code=mark?split(t).code:'',send=mark?'// @name '+name+'\n'+code:t;
 var bad=mark?(!name?SAY.name:!code.slice(11).trim()?SAY.header:''):(!hasHeader(t)?SAY.header:'');
 if(new TextEncoder().encode(send).length>512000)bad=SAY.big;else if(!bad&&rows().length>=100)bad=SAY.full;
 fail(bad);el('sc-status').textContent='';if(bad){el(bad===SAY.name?'sc-name':'sc-text').focus();return;}
 busy=true;el('sc-add').disabled=true;el('sc-add').textContent='Adding\u2026';
 keep({act:'add',ids:ids(),text:t,name:el('sc-name').value,mark:mark,hand:hand});
 post('script-add:'+JSON.stringify({text:send}));
 setTimeout(function(){idle();fail(SAY.save);},4000);}
function shut(r,focus){r.querySelector('.confirm').classList.remove('show');var b=r.querySelector('.sc-del');b.hidden=false;if(focus)b.focus();}
function ask(b){rows().forEach(function(r){shut(r,false);});var r=b.closest('[data-id]');b.hidden=true;
 r.querySelector('.confirm').classList.add('show');r.querySelector('[data-no]').focus();}
document.addEventListener('input',function(e){if(e.target.id==='sc-name')hand=true;
 if(e.target.id==='sc-text'||e.target.id==='sc-name'){fail('');form();}});
document.addEventListener('click',function(e){var b=e.target.closest('button');if(!b)return;
 if(b.id==='sc-add'){add();return;}
 var r=b.closest('[data-id]');if(!r)return;
 if(b.classList.contains('sc-del'))ask(b);else if(b.hasAttribute('data-no'))shut(r,true);
 else if(b.hasAttribute('data-yes')){b.disabled=true;keep({act:'remove',id:r.dataset.id,pos:ids().indexOf(r.dataset.id)});
  post('script-remove:'+r.dataset.id);}});
document.addEventListener('keydown',function(e){if(e.key!=='Escape')return;var c=document.querySelector('#sc-list .confirm.show');
 if(!c)return;e.preventDefault();shut(c.closest('[data-id]'),true);});
document.addEventListener('change',function(e){var r=e.target.closest('#sc-list [data-id]');if(!r)return;
 var act=e.target.checked?'on':'off';el('sc-said').textContent='';keep({act:act,id:r.dataset.id});
 if(act==='on')post('script-on:'+r.dataset.id);else post('script-off:'+r.dataset.id);});
// The browser loads the page again after each change: say what happened and put the focus back.
function back(){var s=null;try{s=JSON.parse(sessionStorage.getItem(KEY));sessionStorage.removeItem(KEY);}catch(_){}
 if(!s||Date.now()-s.t>15000)return;
 var r=s.id?row(s.id):null,f=null,line='',where='sc-said';
 if(s.act==='add'){where='sc-status';
  var fresh=rows().filter(function(x){return s.ids.indexOf(x.dataset.id)<0;})[0];
  if(!fresh){el('sc-text').value=s.text;el('sc-name').value=s.name;hand=!!s.hand;form();fail(SAY.save);el('sc-text').focus();return;}
  f=fresh.querySelector('input:not([disabled])')||fresh.querySelector('.sc-del');
  line=fresh.hasAttribute('data-hand')?'Added. Start it from Quick find.':'Added. It is off until you turn it on.';
 }else if(s.act==='remove'){
  var a=rows();if(r){line=SAY.save;f=r.querySelector('.sc-del');}
  else f=a.length?a[Math.min(s.pos,a.length-1)].querySelector('.sc-del'):el('sc-text');
 }else if(r){f=r.querySelector('input');line=f.checked===(s.act==='on')?'This counts the next time a website is loaded.':SAY.save;}
 else line=SAY.save;
 window.scrollTo(0,s.y);if(f)f.focus();
 setTimeout(function(){el(where).textContent=line;},100);}
// "Add" on the script's own page: the browser marked its row. It is off, so the focus belongs on its switch.
function arrived(){var r=document.querySelector('#sc-list [data-new]');if(!r)return false;
 var f=r.querySelector('input:not([disabled])')||r.querySelector('.sc-del');f.focus();
 setTimeout(function(){el('sc-status').textContent='Added. It is off until you turn it on.';},100);return true;}
document.addEventListener('DOMContentLoaded',function(){form();if(!arrived())back();});
)SCJS";
}

inline std::string page_html(const UserConfig& cfg, const std::string& data_root, const std::string& palette_keys,
                             const std::string& fresh = std::string()) {
    const std::vector<Info> scripts = list(data_root);
    std::string body = std::string("<style>") + page_css() + "</style>"
        "<section class=\"card\" id=\"sc-new\"><label class=\"row-title\" for=\"sc-text\">Paste a script or bookmarklet</label>"
        "<textarea id=\"sc-text\" rows=\"6\" spellcheck=\"false\" autocomplete=\"off\" aria-describedby=\"sc-err\"></textarea>"
        "<div id=\"sc-name-box\" hidden><label class=\"row-title\" for=\"sc-name\">Name</label>"
        "<input class=\"input\" type=\"text\" id=\"sc-name\" maxlength=\"100\" autocomplete=\"off\"></div>"
        "<p id=\"sc-err\" role=\"alert\"></p>"
        "<button type=\"button\" class=\"btn btn-primary\" id=\"sc-add\" disabled>Add</button>"
        "<p id=\"sc-status\" role=\"status\"></p></section>"
        "<section class=\"card\" id=\"sc-list\"><h2>Your scripts</h2>";
    if (scripts.empty())
        body += "<div class=\"empty\"><p class=\"empty-title\">No scripts yet</p>"
                "<p class=\"muted\">Paste one above, or open a page whose address ends in .user.js.</p></div>";
    for (const Info& info : scripts) body += row_html(info, palette_keys, info.script.id == fresh);
    body += "<p id=\"sc-said\" role=\"status\"></p></section>";
    return tools_pages_detail::page("User scripts", "Small programs from other people that change websites. Add only what you trust.",
                                    "", body, page_js(), "User scripts", &cfg, false, false);
}

inline std::string page_html(const UserConfig& cfg) {
    const std::string root = UserConfig::data_root_dir();
    keybinds::Keymap keys;
    keys.load(root);
    const auto combos = keys.combos("palette");
    std::string fresh;
    fresh.swap(just_added());  // said once
    return page_html(cfg, root, combos.empty() ? std::string() : ui_i18n::say_keys(keybinds::display(combos.front())), fresh);
}

}  // namespace user_scripts
}  // namespace horeyeus
