#pragma once
// Tags on perow://bookmarks: the buttons on a row, the tag line with its filter, the offers below the form's field and
// the "Tags" button of the selection bar. Tags are the user's words: escaped everywhere and never translated.
// by roman a. s. arco

#include "text_util.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::bookmark_tags_page {

inline constexpr size_t kLineTags = 30;     // tags in the line before "Show all"
inline constexpr size_t kMaxRowTags = 10;   // tags of one bookmark
inline constexpr size_t kMaxTagBytes = 120;  // 30 characters of 4 bytes

// ==================== TAGS ====================
// The stored list "a,b" as tags. Empty, repeated and overlong ones are dropped, and everything after the tenth.
inline std::vector<std::string> split(const std::string& tags) {
    std::vector<std::string> out;
    for (size_t from = 0; from < tags.size() && out.size() < kMaxRowTags;) {
        size_t end = tags.find(',', from);
        if (end == std::string::npos) end = tags.size();
        const std::string tag = tags.substr(from, end - from);
        if (!tag.empty() && tag.size() <= kMaxTagBytes && std::find(out.begin(), out.end(), tag) == out.end()) out.push_back(tag);
        from = end + 1;
    }
    return out;
}

inline std::string joined(const std::string& tags) {
    std::string out;
    for (const auto& tag : split(tags)) out += (out.empty() ? "" : ",") + tag;
    return out;
}

// Every tag with the number of bookmarks that have it, most used first, then by name. One list per bookmark.
inline std::vector<std::pair<std::string, size_t>> count(const std::vector<std::string>& lists) {
    std::map<std::string, size_t> seen;
    for (const auto& list : lists)
        for (const auto& tag : split(list)) ++seen[tag];
    std::vector<std::pair<std::string, size_t>> out(seen.begin(), seen.end());
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    return out;
}

// ==================== PAGE MARKUP ====================
// The buttons of one row; "" without tags.
inline std::string row_html(const std::string& tags) {
    std::string out;
    for (const auto& tag : split(tags)) {
        const std::string name = escape_html(tag);
        out += std::string(out.empty() ? "<div class=\"bm-tags\">" : " ") +
               "<button type=\"button\" class=\"btn btn-ghost btn-sm\" data-bm-tag=\"" + name + "\" aria-label=\"Show bookmarks with the tag " + name +
               "\"><span translate=\"no\">#" + name + "</span></button>";
    }
    return out.empty() ? out : out + "</div>";
}

// The line above the list; "" when no bookmark has a tag.
inline std::string line_html(const std::vector<std::string>& lists) {
    const auto tags = count(lists);
    if (tags.empty()) return "";
    std::string out = "<div class=\"bm-tagline\" id=\"bm-tagline\" role=\"group\" aria-label=\"Tags\">"
                      "<button type=\"button\" class=\"btn btn-ghost btn-sm\" data-bm-all hidden>Show all bookmarks</button>";
    for (size_t i = 0; i < tags.size(); ++i) {
        const std::string name = escape_html(tags[i].first), n = std::to_string(tags[i].second);
        out += "<button type=\"button\" class=\"btn btn-sm\" data-bm-line=\"" + name + "\" aria-pressed=\"false\" aria-label=\"" + name + ", " + n +
               (tags[i].second == 1 ? " bookmark\"" : " bookmarks\"") + (i < kLineTags ? "" : " data-extra hidden") +
               "><span translate=\"no\">#" + name + "</span> <span class=\"muted\">" + n + "</span></button>";
    }
    if (tags.size() > kLineTags)
        out += "<button type=\"button\" class=\"btn btn-ghost btn-sm\" data-bm-more aria-expanded=\"false\" data-n=\"" + std::to_string(tags.size()) +
               "\">Show all " + std::to_string(tags.size()) + " tags</button>";
    return out + "</div>";
}

inline std::string style_html() {
    return R"CSS(<style>
.bm-tags,.bm-offers{display:flex;flex-wrap:wrap;gap:4px;margin-top:4px}.bm-offers:empty{display:none}
.bm-tagline{display:flex;flex-wrap:wrap;align-items:center;gap:8px;margin-bottom:16px}
.bm-tags .btn,.bm-tagline .btn,.bm-offers .btn{min-width:0;max-width:100%;padding-top:4px;padding-bottom:4px;white-space:normal;overflow-wrap:anywhere}
.bm-tagline .btn.on .muted{color:inherit}
.sel-q .bm-tagq{flex:1 1 160px;width:auto;min-width:0;max-width:320px;min-height:36px;font-size:14px}
.sel-q>.bm-err{flex-basis:100%;padding-left:16px}
#bm-tag-empty .empty-title{overflow-wrap:anywhere}
</style>)CSS";
}

// Goes after the bulk script and before #library-empty, with its own "nothing found" box. Wraps updateLibrary(); uses the
// page's post() and the form's bmParseTags().
inline std::string script_html() {
    std::string s = R"BMT(<div class="empty" id="bm-tag-empty" hidden><p class="empty-title" id="bm-tag-none"></p><button type="button" class="btn" data-bm-reset>Show all bookmarks</button></div><script>(function(){
const BM_TAG_MSG='bookmarks-bulk',MAX_URLS=500,MAX_TAGS=10,OFFERS=8;
const byId=id=>document.getElementById(id);
const main=document.querySelector('main.page'),line=byId('bm-tagline'),bar=byId('bm-bar'),search=byId('library-search'),box=byId('bm-tag-empty'),none=byId('bm-tag-none');
const rows=()=>Array.from(document.querySelectorAll('#saved-pages [data-saved-page]'));
const tagsOf=r=>(r.dataset.tags||'').split(',').filter(Boolean);
const isTicked=r=>{const c=r.querySelector('[data-pick]');return !!c&&c.checked;};
function make(tag,cls,text){const e=document.createElement(tag);e.className=cls;if(text!==undefined)e.textContent=text;return e;}
function button(cls,text){const b=make('button','btn btn-sm'+(cls?' '+cls:''),text);b.type='button';return b;}
let active='',more=false,said='';

// The tag that is pressed and a search for "#tag" both ask for the exact tag, on top of what the search already hid.
function filter(){
 const q=search.value.trim().toLocaleLowerCase(),one=/^#[^\s,#]+$/.test(q)?q.slice(1):'';
 box.hidden=true;
 if(!active&&!one)return;
 let shown=0,total=0;
 document.querySelectorAll('[data-group]').forEach(g=>{const rs=Array.from(g.querySelectorAll(':scope > [data-saved-page]'));let any=false;
  rs.forEach(row=>{const t=tagsOf(row);total++;
   if((active&&!t.includes(active))||(one&&!t.includes(one)))row.hidden=true;
   if(!row.hidden){shown++;any=true;}});
  const folder=g.closest('details.folder');if(folder){folder.hidden=!any&&rs.length>0;if(any)folder.open=true;}});
 byId('library-status').textContent=shown+' of '+total+(total===1?' bookmark':' bookmarks');
 byId('library-empty').hidden=true;
 if(shown)return;
 const text=active&&q?'No bookmark with the tag #'+active+' matches your search.':'No bookmark has the tag #'+(active||one)+'.';
 if(text!==said){said=text;none.textContent=text;}
 box.hidden=false;
}
// The tick boxes of "Select all" and of the folders, for the rows the tag left.
function marks(){
 if(!bar||!main.hasAttribute('data-picking'))return;
 const set=(c,list,some)=>{c.checked=list.length>0&&list.every(isTicked);c.indeterminate=!c.checked&&some;};
 set(byId('bm-all'),rows().filter(r=>!r.hidden),rows().some(isTicked));
 document.querySelectorAll('[data-pick-folder]').forEach(c=>{const rs=Array.from(c.closest('details.folder').querySelectorAll('[data-saved-page]'));set(c,rs.filter(r=>!r.hidden),rs.some(isTicked));});
}
const searched=window.updateLibrary;window.updateLibrary=function(){searched();filter();marks();};

)BMT";
    s += R"BMT(const lineButton=t=>line&&Array.from(line.querySelectorAll('[data-bm-line]')).find(b=>b.dataset.bmLine===t);
function paint(){
 if(!line)return;
 line.querySelector('[data-bm-all]').hidden=!active;
 line.querySelectorAll('[data-bm-line]').forEach(b=>{const on=b.dataset.bmLine===active;b.classList.toggle('on',on);b.setAttribute('aria-pressed',on?'true':'false');
  b.hidden=!on&&!more&&b.hasAttribute('data-extra');});
}
function show(t){active=t;paint();updateLibrary();}
function reset(){const was=lineButton(active);search.value='';show('');(was&&!was.hidden?was:search).focus();}
window.bmClearTag=function(){show('');};
// While "Select" is on a press into a row ticks it, so its tags rest.
const rest=()=>{const on=main.hasAttribute('data-picking');document.querySelectorAll('[data-bm-tag]').forEach(b=>b.disabled=on);};
new MutationObserver(rest).observe(main,{attributes:true,attributeFilter:['data-picking']});rest();

// ---- offers below the form's field ----
function known(){const n=new Map();rows().forEach(r=>tagsOf(r).forEach(t=>n.set(t,(n.get(t)||0)+1)));
 return Array.from(n).sort((a,b)=>b[1]-a[1]||(a[0]<b[0]?-1:a[0]>b[0]?1:0)).map(x=>x[0]);}
// The word the cursor is in or behind.
function word(f){const v=f.value,c=f.selectionEnd===null?v.length:f.selectionEnd;let a=c,b=c;
 while(a>0&&!/[\s,]/.test(v[a-1]))a--;
 while(b<v.length&&!/[\s,]/.test(v[b]))b++;
 return{a:a,b:b,typed:v.slice(a,c).replace(/^#+/,'').toLowerCase()};}
function offers(f){
 const out=byId('bm-tags-o');if(!out)return;
 const start=word(f).typed,have=bmParseTags(f.value).tags;
 out.textContent='';
 known().filter(t=>t.startsWith(start)&&!have.includes(t)).slice(0,OFFERS).forEach(t=>{
  const b=button('btn-ghost'),name=make('span','','#'+t);name.setAttribute('translate','no');b.appendChild(name);b.setAttribute('data-bm-offer',t);out.appendChild(b);});
}
function fill(f,t){
 const w=word(f),left=f.value.slice(0,w.a),right=f.value.slice(w.b).replace(/^[\s,]+/,''),at=left.length+t.length+1;
 f.value=left+t+' '+right;f.focus();f.setSelectionRange(at,at);
 f.dispatchEvent(new Event('input',{bubbles:true}));
}
['input','keyup','click','focusin'].forEach(type=>document.addEventListener(type,e=>{const f=e.target;if(f.id!=='bm-tags')return;
 // Reached by keyboard the whole field is selected, and the next letter would replace every tag.
 if(type==='focusin')setTimeout(()=>{if(f.value&&f.selectionStart===0&&f.selectionEnd===f.value.length){f.setSelectionRange(f.value.length,f.value.length);offers(f);}},0);
 offers(f);}));

)BMT";
    s += R"BMT(// ---- the selection bar ----
let asked=null,tags=null;
const chosen=()=>rows().filter(isTicked);
const chosenUrls=()=>chosen().map(r=>r.dataset.url);
function close(focus){if(!asked)return;const a=asked;asked=null;clearTimeout(a.timer);a.q.remove();bar.removeAttribute('data-asking');if(focus)tags.focus();}
function ask(){
 const urls=chosenUrls();if(!urls.length||urls.length>MAX_URLS)return;
 close(false);
 const q=make('div','sel-q'),label=make('label','muted',urls.length===1?'Tags for 1 bookmark':'Tags for '+urls.length+' bookmarks');
 const field=make('input','input bm-tagq'),add=button('btn-primary','Add'),remove=button('','Remove'),cancel=button('btn-ghost','Cancel'),error=make('span','bm-err');
 field.type='text';field.id='bm-tagq';field.autocomplete='off';field.spellcheck=false;field.maxLength=1000;label.htmlFor=field.id;error.setAttribute('role','alert');
 const a={q:q,urls:urls.join('\n'),timer:0,busy:false};
 const sync=()=>{add.disabled=remove.disabled=a.busy||!field.value.trim();};
 const fail=text=>{error.textContent=text;field.setAttribute('aria-invalid','true');field.focus();};
 const run=mode=>{
  if(a.busy||!field.value.trim())return;
  const p=bmParseTags(field.value);
  if(p.error)return fail(p.error);
  if(!p.tags.length)return fail('Use letters, digits, - and _, up to 30 characters.');
  if(mode==='add'&&chosen().some(r=>new Set(tagsOf(r).concat(p.tags)).size>MAX_TAGS))return fail('A bookmark can have up to 10 tags.');
  const m=BM_TAG_MSG+':'+JSON.stringify({op:'tag',urls:chosenUrls(),tags:p.tags.join(','),mode:mode});
  if(m.length>999999)return fail('Select fewer at a time');
  a.busy=true;sync();post(m);
  // The page is loaded again by the browser. Where it is not, the buttons must not stay locked.
  a.timer=setTimeout(()=>{a.busy=false;sync();},4000);
 };
 field.addEventListener('input',()=>{error.textContent='';field.removeAttribute('aria-invalid');sync();});
 field.addEventListener('keydown',e=>{if(e.key==='Enter'&&!e.isComposing){e.preventDefault();run('add');}});
 add.addEventListener('click',()=>run('add'));remove.addEventListener('click',()=>run('remove'));cancel.addEventListener('click',()=>close(true));
 [label,field,add,remove,cancel,error].forEach(n=>q.appendChild(n));
 asked=a;bar.appendChild(q);bar.setAttribute('data-asking','');sync();field.focus();
}
if(bar){
 const del=byId('bm-delete');
 tags=button('','Tags');tags.id='bm-tags-btn';tags.disabled=del.disabled;tags.addEventListener('click',ask);bar.insertBefore(tags,del);
 new MutationObserver(()=>{tags.disabled=del.disabled;}).observe(del,{attributes:true,attributeFilter:['disabled']});
 // Another choice of bookmarks takes the question away, as it does the bar's own.
 new MutationObserver(()=>{if(asked&&chosenUrls().join('\n')!==asked.urls)close(false);}).observe(byId('bm-sel'),{childList:true,characterData:true,subtree:true});
}

// ---- presses and keys ----
document.addEventListener('click',e=>{
 const b=e.target.closest('button');
 if(e.target.closest('[data-fold]'))close(false);
 if(!b)return;
 if(b.hasAttribute('data-bm-tag')){show(b.dataset.bmTag);const to=lineButton(active);if(to)to.focus();}
 else if(b.hasAttribute('data-bm-line'))show(active===b.dataset.bmLine?'':b.dataset.bmLine);
 else if(b.hasAttribute('data-bm-all')||b.hasAttribute('data-bm-reset'))reset();
 else if(b.hasAttribute('data-bm-more')){more=!more;b.setAttribute('aria-expanded',more?'true':'false');b.textContent=more?'Show fewer tags':'Show all '+b.dataset.n+' tags';paint();}
 else if(b.hasAttribute('data-bm-offer'))fill(byId('bm-tags'),b.dataset.bmOffer);
});
// Before the form and the bar see the key: Escape here closes only the offers' focus or this question.
document.addEventListener('keydown',e=>{
 if(e.isComposing)return;
 const offer=e.target.closest&&e.target.closest('[data-bm-offer]');
 if(offer){
  if(e.key==='Escape'){e.preventDefault();e.stopPropagation();byId('bm-tags').focus();}
  else if(e.key==='ArrowLeft'||e.key==='ArrowRight'){e.preventDefault();const to=e.key==='ArrowLeft'?offer.previousElementSibling:offer.nextElementSibling;if(to)to.focus();}
 }else if(e.target.id==='bm-tags'&&e.key==='ArrowDown'){const first=document.querySelector('[data-bm-offer]');if(first){e.preventDefault();first.focus();}}
 else if(asked&&e.key==='Escape'&&e.target!==search){e.preventDefault();close(true);}
},true);
})();</script>)BMT";
    return s;
}

} // namespace horeyeus::bookmark_tags_page
