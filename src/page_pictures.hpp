#pragma once
// "Pictures on this page": the panel script and the checks on what it sends back. Portable and pure (no GTK); the Linux port
// runs the script in a script world of its own (gtk_page_pictures.hpp). Everything that comes from the page is untrusted.
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include "page_style.hpp"
#include "passkeys.hpp"  // Json, json_parse, json_quote
#include "port_common.hpp"
#include "ui_i18n.hpp"

namespace horeyeus {

struct Picked {
    std::string url, name;
};

namespace page_pictures {

inline constexpr const char* kWorld = "perowPictures";  // the script world, and the name of its message handler
inline constexpr size_t kMaxSave = 100, kMaxCopy = 500;
inline constexpr size_t kMaxMessage = 32 * 1024 * 1024, kMaxWebUrl = 16 * 1024, kMaxDataUrl = 8 * 1024 * 1024, kMaxName = 120;

struct Request {
    std::string action;  // "save", "copy", or empty when the message is not one of ours
    std::vector<Picked> items;
    size_t left_out = 0;  // ticked pictures whose address cannot be used (blob: and such)
};

inline std::string lower_ascii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline bool is_web_address(const std::string& url) {
    const std::string head = lower_ascii(url.substr(0, 8));
    const size_t start = head.rfind("http://", 0) == 0 ? 7 : head == "https://" ? 8 : 0;
    if (!start || url.size() <= start || url.size() > kMaxWebUrl) return false;
    for (unsigned char c : url)
        if (c <= 0x20 || c == 0x7f) return false;
    return true;
}

// A picture the page made itself. The panel saves these too; other "data:" kinds are refused.
inline bool is_data_picture(const std::string& url) {
    return url.size() <= kMaxDataUrl && lower_ascii(url.substr(0, 11)) == "data:image/" && url.find(',') != std::string::npos;
}

inline std::string ending_for_mime(const std::string& mime) {
    const std::string m = lower_ascii(mime.substr(0, mime.find(';')));
    if (m == "image/png" || m == "image/apng") return ".png";
    if (m == "image/jpeg" || m == "image/pjpeg") return ".jpg";
    if (m == "image/gif") return ".gif";
    if (m == "image/webp") return ".webp";
    if (m == "image/avif") return ".avif";
    if (m == "image/svg+xml") return ".svg";
    if (m == "image/bmp" || m == "image/x-ms-bmp") return ".bmp";
    if (m == "image/x-icon" || m == "image/vnd.microsoft.icon") return ".ico";
    if (m == "image/tiff") return ".tiff";
    if (m == "image/jxl") return ".jxl";
    return "";
}

inline bool has_picture_ending(const std::string& name) {
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0) return false;
    const std::string e = lower_ascii(name.substr(dot));
    for (const char* k : {".png", ".apng", ".jpg", ".jpeg", ".jfif", ".gif", ".webp", ".avif", ".svg", ".bmp", ".ico", ".tif", ".tiff", ".jxl"})
        if (e == k) return true;
    return false;
}

// The name the file is written under, once the server has said what it sends. A name from an address never gets to choose
// another kind of file: without a picture ending one is added.
inline std::string final_name(const std::string& name, const std::string& mime) {
    if (has_picture_ending(name)) return name;
    const std::string e = ending_for_mime(mime);
    return name + (e.empty() ? std::string(".jpg") : e);
}

// Percent codes decoded, control characters, direction overrides and broken UTF-8 removed.
inline std::string clean_segment(const std::string& seg) {
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string raw;
    for (size_t i = 0; i < seg.size(); ++i) {
        if (seg[i] == '%' && i + 2 < seg.size() && hex(seg[i + 1]) >= 0 && hex(seg[i + 2]) >= 0) {
            raw.push_back(static_cast<char>(hex(seg[i + 1]) * 16 + hex(seg[i + 2])));
            i += 2;
        } else raw.push_back(seg[i]);
    }
    std::string out;
    for (size_t i = 0; i < raw.size();) {
        const unsigned char c = static_cast<unsigned char>(raw[i]);
        const size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        bool ok = n != 0 && i + n <= raw.size();
        unsigned cp = n == 1 ? c : n ? c & (0x7Fu >> n) : 0;
        for (size_t k = 1; ok && k < n; ++k) {
            const unsigned char d = static_cast<unsigned char>(raw[i + k]);
            ok = (d & 0xC0) == 0x80;
            cp = (cp << 6) | (d & 0x3F);
        }
        ok = ok && !(n == 2 && cp < 0x80) && !(n == 3 && cp < 0x800) && !(n == 4 && (cp < 0x10000 || cp > 0x10FFFF)) &&
             !(cp >= 0xD800 && cp <= 0xDFFF);
        if (!ok) { out.push_back('_'); ++i; continue; }
        const bool control = cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || (cp >= 0x200E && cp <= 0x200F) ||
                             (cp >= 0x2028 && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069) || cp == 0x061C;
        if (!control) out.append(raw, i, n);
        i += n;
    }
    return out;
}

// File name for one picture: the last part of its address, or "picture-<index>" when there is none.
// Never a path, never a control character. An existing file is not overwritten (the caller picks a free path).
inline std::string file_name_for(const std::string& url, size_t index) {
    const std::string fallback = "picture-" + std::to_string(index);
    if (lower_ascii(url.substr(0, 5)) == "data:") return fallback + ending_for_mime(url.substr(5, url.find(',') - 5));
    if (!is_web_address(url)) return fallback;
    const std::string bare = url.substr(0, url.find_first_of("?#"));
    const size_t path = bare.find('/', bare.find("://") + 3);
    if (path == std::string::npos) return fallback;
    std::string name = clean_segment(bare.substr(bare.rfind('/') + 1));
    name = name.substr(name.find_last_of("/\\") + 1);  // "%2F" decodes to a path sign: only what follows it counts
    if (name.find_first_not_of(". ") == std::string::npos) return fallback;
    name = port::sanitize_filename(name);
    if (name.size() > kMaxName) {
        const size_t dot = name.rfind('.');
        const std::string ext = has_picture_ending(name) ? name.substr(dot) : std::string();
        size_t keep = kMaxName - ext.size();
        while (keep > 0 && (static_cast<unsigned char>(name[keep]) & 0xC0) == 0x80) --keep;  // never inside a character
        name = name.substr(0, keep) + ext;
    }
    return name;
}

// {"a":"save"|"copy","items":[{"u":address,"i":place in the panel}, ...]}. Save takes web addresses and data pictures,
// copy takes web addresses only. The same address counts once; names are made here, never taken from the page.
inline Request parse_request(const std::string& json) {
    Request r;
    passkeys::Json j;
    if (json.size() > kMaxMessage || !passkeys::json_parse(json, j, 4) || !j.is_object()) return r;
    const std::string action = j.get_string("a");
    const passkeys::Json* items = j.find("items");
    if ((action != "save" && action != "copy") || !items || !items->is_array()) return r;
    r.action = action;
    const bool save = action == "save";
    const size_t limit = save ? kMaxSave : kMaxCopy;
    std::set<std::string> seen;
    for (const passkeys::Json& it : items->items) {
        if (r.items.size() >= limit) break;
        const std::string url = it.is_object() ? it.get_string("u") : std::string();
        if (!is_web_address(url) && !(save && is_data_picture(url))) { ++r.left_out; continue; }
        if (!seen.insert(url).second) continue;
        const double i = it.get_number("i", 0);
        const size_t index = i >= 1 && i <= 100000 ? static_cast<size_t>(i) : r.items.size() + 1;
        r.items.push_back({url, file_name_for(url, index)});
    }
    return r;
}

inline std::vector<Picked> parse_pick(const std::string& json) { return parse_request(json).items; }

// What the download list keeps as the address: a data picture can be megabytes long.
inline std::string list_address(const std::string& url) {
    if (url.size() <= 256 || lower_ascii(url.substr(0, 5)) != "data:") return url;
    return url.substr(0, std::min<size_t>(url.find(','), 64)) + ",\xE2\x80\xA6";
}

inline std::string saving_text(size_t saved, size_t left_out) {
    std::string t = saved == 0 ? "Nothing was saved."
                               : "Saving " + std::to_string(saved) + (saved == 1 ? " picture." : " pictures.");
    if (left_out) t += " " + std::to_string(left_out) + " cannot be saved.";
    return t;
}

inline std::string copied_text(size_t n) {
    if (n == 0) return "There is no web address to copy.";
    return std::to_string(n) + (n == 1 ? " address copied." : " addresses copied.");
}

inline std::string copy_lines(const std::vector<Picked>& items) {
    std::string out;
    for (const Picked& p : items) out += (out.empty() ? "" : "\n") + p.url;
    return out;
}

// The panel's style sheet: the built-in pages' own rules, with the variables on the host instead of the document.
inline std::string panel_css(const ThemePalette& pal) {
    std::string css = page_base_css(pal);
    for (size_t at = css.find(":root{"); at != std::string::npos; at = css.find(":root{", at)) css.replace(at, 6, ":host{");
    css += R"CSS(
.dlp{position:fixed;inset:0;display:grid;place-items:center;background:rgba(0,0,0,.6);color:var(--fg);font:14px/1.5 var(--font)}
.dlp-card{display:flex;flex-direction:column;width:min(880px,calc(100vw - 32px));max-height:calc(100vh - 32px);background:var(--panel);border-radius:12px;overflow:hidden}
h2{font-size:16px}
.pp-head,.pp-bar{padding:12px 16px}
.pp-grid{overflow-y:auto;overscroll-behavior:contain;display:grid;grid-template-columns:repeat(auto-fill,minmax(160px,1fr));gap:12px;padding:4px 16px}
.pp-pic{margin:0;padding:8px;min-width:0}
.pp-pic:has(:checked){box-shadow:inset 0 0 0 2px var(--accent)}
.pp-pic:has(:focus-visible),.pp-pic.pp-start{outline:2px solid var(--accent);outline-offset:2px}
.pp-img{height:120px;background:#80808A}
img{width:100%;height:120px;object-fit:contain}
.pp-none{background:var(--bg);color:var(--muted)}
.pp-cap{display:flex;gap:8px;margin-top:8px}
.pp-cap input{flex:none}
.pp-cap div{min-width:0}
.pp-cap span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.pp-bar{display:flex;flex-wrap:wrap;align-items:center;gap:8px}
.pp-n{flex:1}
)CSS";
    css += pal.is_light ? ".dlp{color-scheme:light}" : ".dlp{color-scheme:dark}";  // the host's "all:initial" drops it
    return css;
}

// The texts the panel draws; <1/> stands for a number.
inline const std::vector<std::string>& panel_texts() {
    static const std::vector<std::string> list{
        "Pictures on this page", "Looking for pictures...", "Select all", "Clear selection", "Copy addresses", "Save", "Close",
        "Pictures", "No pictures of at least 64 by 64 pixels on this page.", "Nothing selected",
        "<1/> selected. You can save 100 at a time.", "<1/> selected", "Picture <1/>", "The 500 largest pictures", "1 picture",
        "<1/> pictures, largest first", "No preview",
    };
    return list;
}

// {"English":"translation",...} for the panel script; {} in English. The page translation does not reach its script world.
inline std::string panel_words(const std::string& lang) {
    std::string out;
    for (const std::string& en : panel_texts()) {
        const std::string there = ui_i18n::plain(lang, en);
        if (there != en) out += (out.empty() ? "" : ",") + passkeys::json_quote(en) + ":" + passkeys::json_quote(there);
    }
    return "{" + out + "}";
}

// Builds the panel in the given language. Run in the pictures world only: the page cannot reach its variables, its closed shadow root or its
// message handler. Built with createElement; the style sheet is adopted, so a site that forbids <style> cannot block it.
inline std::string panel_script(const ThemePalette& pal, const std::string& lang = "en") {
    std::string js = "(function(CSS,WORDS){\n";
    js += R"JS('use strict';
var W=window,D=document;
function t(s,n){s=Object.prototype.hasOwnProperty.call(WORDS,s)?WORDS[s]:s;return n===undefined?s:s.replace('<1/>',n);}
if(W.__perowPictures){W.__perowPictures();return;}
if(!D.documentElement)return;
var prev=D.activeElement,closed=false,boxes=[],list=[],stop=0;
function el(tag,cls,text){var e=D.createElement(tag);if(cls)e.className=cls;if(text!==undefined)e.textContent=text;return e;}
var host=D.createElement('div');
host.style.setProperty('all','initial','important');
host.style.setProperty('display','block','important');
host.setAttribute('popover','manual');
var root=host.attachShadow({mode:'closed'});
var sheet=new CSSStyleSheet();sheet.replaceSync(CSS);root.adoptedStyleSheets=[sheet];
var wrap=el('div','dlp'),card=el('div','dlp-card'),head=el('div','pp-head'),title=el('h2','',t('Pictures on this page'));
var status=el('div','muted',t('Looking for pictures...')),grid=el('div','pp-grid'),empty=el('div','empty'),bar=el('div','pp-bar');
var all=el('button','btn btn-ghost',t('Select all')),count=el('span','muted pp-n'),copy=el('button','btn',t('Copy addresses'));
var save=el('button','btn btn-primary',t('Save')),shut=el('button','btn',t('Close'));
card.setAttribute('role','dialog');card.setAttribute('aria-modal','true');card.setAttribute('aria-labelledby','pp-t');card.tabIndex=-1;
title.id='pp-t';status.setAttribute('role','status');count.setAttribute('role','status');
grid.setAttribute('role','group');grid.setAttribute('aria-label',t('Pictures'));
[all,copy,save,shut].forEach(function(b){b.type='button';});
empty.appendChild(el('p','muted',t('No pictures of at least 64 by 64 pixels on this page.')));
grid.hidden=empty.hidden=all.hidden=count.hidden=copy.hidden=save.hidden=true;
head.append(title,status);bar.append(all,count,copy,save,shut);card.append(head,grid,empty,bar);wrap.appendChild(card);root.appendChild(wrap);

function ticked(){return boxes.filter(function(b){return b.checked;}).length;}
function update(){
  var n=ticked();
  count.textContent=n===0?t('Nothing selected'):n>100?t('<1/> selected. You can save 100 at a time.',n):t('<1/> selected',n);
  save.disabled=n===0||n>100;copy.disabled=n===0;
  all.textContent=n&&n===boxes.length?t('Clear selection'):t('Select all');
}
function close(){
  if(closed)return;closed=true;
  W.removeEventListener('keydown',key,true);W.removeEventListener('keyup',hush,true);W.removeEventListener('keypress',hush,true);
  host.remove();delete W.__perowPictures;
  if(prev&&prev.focus)prev.focus();
}
function send(what){
  var items=[],budget=24e6;
  boxes.forEach(function(b,n){
    if(!b.checked||(what==='save'&&items.length>=100))return;
    var u=list[n].url;
    if(u.slice(0,5)==='data:'){
      if(what==='copy'||u.length>8e6||u.length>budget)u='data:';else budget-=u.length;
    }
    items.push({u:u,i:n+1});
  });
  if(items.length)W.webkit.messageHandlers.perowPictures.postMessage(JSON.stringify({a:what,items:items}));
}
function move(to){
  if(!boxes.length)return;
  boxes[stop].tabIndex=-1;stop=Math.max(0,Math.min(boxes.length-1,to));boxes[stop].tabIndex=0;boxes[stop].focus();
}
function columns(){
  var n=0,top=boxes.length?boxes[0].closest('label').offsetTop:0;
  while(n<boxes.length&&boxes[n].closest('label').offsetTop===top)n++;
  return n||1;
}
function hush(e){if(e.isTrusted)e.stopPropagation();}
// The keys are taken at the window: the page's own shortcuts do not see them while the panel is open.
function key(e){
  if(!e.isTrusted)return;
  e.stopPropagation();
  var at=root.activeElement,n=boxes.indexOf(at),k=e.key;
  if(!host.isConnected){close();return;}
  if(k==='Escape'){e.preventDefault();close();return;}
  if(k==='Tab'||e.keyCode===9){  // WebKitGTK names Shift+Tab "Unidentified"
    e.preventDefault();
    var stops=[boxes[stop],all,copy,save,shut].filter(function(x){return x&&!x.hidden&&!x.disabled;});
    var i=stops.indexOf(n<0?at:boxes[stop]);
    i=i<0?(e.shiftKey?stops.length-1:0):(i+(e.shiftKey?stops.length-1:1))%stops.length;
    stops[i].focus({focusVisible:true});return;
  }
  if(!at){e.preventDefault();card.focus();return;}
  if(at===card&&(k===' '||k.startsWith('Arrow'))){e.preventDefault();return;}
  if(n<0||e.ctrlKey||e.altKey||e.metaKey)return;
  var step={ArrowLeft:-1,ArrowRight:1,ArrowUp:-columns(),ArrowDown:columns()}[k];
  if(step){e.preventDefault();if(n+step>=0&&n+step<boxes.length)move(n+step);}
  else if(k==='Home'){e.preventDefault();move(0);}
  else if(k==='End'){e.preventDefault();move(boxes.length-1);}
  else if(k==='Enter'){e.preventDefault();at.checked=!at.checked;update();}
}
W.addEventListener('keydown',key,true);W.addEventListener('keyup',hush,true);W.addEventListener('keypress',hush,true);
W.__perowPictures=function(){if(!host.isConnected){close();return;}(boxes[stop]||shut).focus();};
wrap.addEventListener('mousedown',function(e){if(e.target===wrap)e.preventDefault();});
all.addEventListener('click',function(e){
  if(!e.isTrusted)return;var on=ticked()!==boxes.length;boxes.forEach(function(b){b.checked=on;});update();});
copy.addEventListener('click',function(e){if(e.isTrusted)send('copy');});
save.addEventListener('click',function(e){if(e.isTrusted)send('save');});
shut.addEventListener('click',function(e){if(e.isTrusted)close();});
grid.addEventListener('change',function(e){if(e.isTrusted)update();});
grid.addEventListener('focusin',function(e){
  var n=boxes.indexOf(e.target);if(n>=0&&n!==stop){boxes[stop].tabIndex=-1;stop=n;boxes[stop].tabIndex=0;}});
D.documentElement.appendChild(host);
if(host.showPopover)host.showPopover();
shut.focus();

// ---- the pictures of the page: address of the largest version, and of the one the page shows ----
var found=new Map(),seen=0;
function abs(u){try{return new URL(u,D.baseURI).href;}catch(x){return '';}}
function add(url,shown,w,h){
  if(!url||!/^(https?|data|blob):/i.test(url)||found.size>=2000&&!found.has(url))return;
  var it=found.get(url);
  if(!it)found.set(url,it={url:url,shown:shown||url,w:0,h:0});
  if(w*h>it.w*it.h){it.w=w;it.h=h;}
}
function candidates(set){
  var out=[],m,re=/[\s,]*([^\s]*[^\s,])(,+|\s+[^,]*)?/g;
  while(set&&(m=re.exec(set))){
    var d=/([\d.]+)([wx])/.exec(m[2]||'');
    out.push({url:abs(m[1]),n:d?parseFloat(d[1]):1,u:d?d[2]:'x'});
  }
  return out;
}
function largest(img,shown){
  var sets=[candidates(img.getAttribute('srcset'))],p=img.parentElement;
  if(p&&p.tagName==='PICTURE')p.querySelectorAll(':scope>source').forEach(function(s){
    var c=candidates(s.getAttribute('srcset'));
    if(c.some(function(x){return x.url===shown;}))sets.unshift(c);
  });
  var c=sets.filter(function(s){return s.length;})[0];
  if(!c)return shown;
  var wide=c.filter(function(x){return x.u==='w';});
  return (wide.length?wide:c).reduce(function(a,b){return b.n>a.n?b:a;}).url;
}
function walk(tree){
  var nodes=tree.querySelectorAll('*');
  for(var n=0;n<nodes.length&&seen<30000;n++,seen++){
    var e=nodes[n];
    if(e===host)continue;
    if(e.shadowRoot)walk(e.shadowRoot);
    if(e.tagName==='IMG'){
      var shown=e.currentSrc||e.src,big=largest(e,shown);
      add(big,shown,big===shown?e.naturalWidth:0,big===shown?e.naturalHeight:0);
    }
    var bg=getComputedStyle(e).backgroundImage;
    if(bg&&bg!=='none'){
      var m,re=/url\("((?:\\.|[^"\\])*)"\)/g;
      while((m=re.exec(bg))){var u=abs(m[1].replace(/\\(.)/g,'$1'));add(u,u,0,0);}
    }
  }
}
function measure(done){
  var left=1,over=false;
  function end(){if(!over){over=true;done();}}
  function one(){if(--left===0)end();}
  found.forEach(function(it){
    var probe=new Image();left++;
    probe.onload=function(){if(!over){it.w=probe.naturalWidth;it.h=probe.naturalHeight;}one();};
    probe.onerror=function(){
      if(!over&&it.url!==it.shown){it.url=it.shown;probe.src=it.shown;return;}
      one();
    };
    probe.src=it.url;
  });
  setTimeout(end,3000);
  one();
}
function nameOf(url,n){
  var name='';
  if(/^https?:/i.test(url)){
    var seg=url.split(/[?#]/)[0].replace(/^[a-z]+:\/\/[^\/]*/i,'').split('/').pop();
    try{seg=decodeURIComponent(seg);}catch(x){}
    name=seg.split(/[\/\\]/).pop().replace(/[\u0000-\u001f\u007f-\u009f\u200e\u200f\u202a-\u202e\u2066-\u2069]/g,'');
  }
  return name.slice(0,120)||t('Picture <1/>',n);
}
function show(){
  if(closed)return;
  var once=new Set();
  list=Array.from(found.values()).filter(function(p){
    if(p.w<64||p.h<64||once.has(p.url))return false;once.add(p.url);return true;
  }).sort(function(a,b){return b.w*b.h-a.w*a.h;});
  var over=list.length>500;list=list.slice(0,500);
  if(!list.length){status.textContent='';empty.hidden=false;shut.focus();return;}
  status.textContent=over?t('The 500 largest pictures'):list.length===1?t('1 picture'):t('<1/> pictures, largest first',list.length);
  list.forEach(function(p,n){
    var item=el('label','card pp-pic'),frame=el('div','pp-img'),img=el('img'),cap=el('div','pp-cap'),box=el('input'),text=el('div');
    var name=nameOf(p.url,n+1),size=p.w+' x '+p.h;
    img.alt='';img.loading='lazy';
    img.addEventListener('error',function(){frame.className='pp-img pp-none';frame.textContent=t('No preview');});
    img.src=p.shown;frame.appendChild(img);
    box.type='checkbox';box.tabIndex=n?-1:0;box.setAttribute('aria-label',name+', '+size);
    text.append(el('span','row-title',name),el('span','row-desc',size));
    cap.append(box,text);item.append(frame,cap);grid.appendChild(item);boxes.push(box);
  });
  grid.hidden=all.hidden=count.hidden=copy.hidden=save.hidden=false;
  // Focus set by a script draws no ring (and ":has" misses a window that becomes active afterwards): the first picture
  // carries one until the focus moves on.
  var first=boxes[0].closest('label');first.classList.add('pp-start');
  root.addEventListener('focusin',function(e){if(e.target!==boxes[0])first.classList.remove('pp-start');});
  update();boxes[0].focus();
}
setTimeout(function(){
  if(closed)return;
  walk(D);
  measure(show);
},30);
)JS";
    js += "})(" + passkeys::json_quote(panel_css(pal)) + "," + panel_words(lang) + ");";
    return js;
}

}  // namespace page_pictures

using page_pictures::file_name_for;
using page_pictures::panel_script;
using page_pictures::parse_pick;

}  // namespace horeyeus
