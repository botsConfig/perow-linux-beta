#pragma once
// PEROW find bar (by roman a. s. arco): the list of all matches. The search runs in the page in a script world of its own
// and answers with JSON, which is untrusted here. Pure logic, no GTK; the widgets are in gtk_find_list.hpp.

#include "extensions_manager.hpp"  // js_string_literal
#include "passkeys.hpp"            // json_parse, sanitize_utf8

#include <cstddef>
#include <string>
#include <vector>

namespace horeyeus::find_list {

constexpr size_t kMaxRows = 500;
constexpr size_t kMaxPartChars = 200;              // characters of each part of a row
constexpr size_t kMaxPatternChars = 200;
constexpr size_t kMaxReplyBytes = 4 * 1024 * 1024;  // 500 rows of four full parts stay well below this

struct Options {
    bool match_case = false, whole_words = false, ignore_accents = true, pattern = false;
};
// True when these options find other matches than the find bar does, which ignores accents unless "Match case" is on.
// Then the list's own matches count. Accepted difference: WebKit folds a few letters that are no accents its own way
// (ß, ø, ł, й), so there the two counts can differ.
inline bool own_matches(const Options& o) { return o.whole_words || o.pattern || o.ignore_accents == o.match_case; }
struct Row {
    std::string before, match, after, heading;
    int index = 0;
};
struct Result {
    std::vector<Row> rows;
    int total = 0;
    bool stopped = false, frames = false;
    std::string error;
};

constexpr const char* kTooSlow = "This pattern could take too long. Make it simpler.";
constexpr const char* kBadPattern = "This pattern is not complete. Check brackets and the sign \\.";
constexpr const char* kUnsearchable = "This page cannot be searched.";

// The script that searches the page. It keeps the ranges of the matches in its own world for go_script().
inline std::string search_script(const std::string& text, const Options& o) {
    static const char* const kBody = R"JS((function(Q,O){
"use strict";
var t0=performance.now(),MAX=500,out={rows:[],total:0,stopped:false,frames:false,error:""},hits=[];
globalThis.pwFindList=hits;
var marks=/[\u0300-\u036f\u1ab0-\u1aff\u1dc0-\u1dff\u20d0-\u20ff\u0591-\u05bd\u064b-\u065f]/g;
var word=/[\p{L}\p{N}\p{M}_]/u,cjk=/[\p{Script=Han}\p{Script=Hiragana}\p{Script=Katakana}\u30fc\uff70]/u;
function quotes(c){return c.replace(/\u00a0/g,' ').replace(/[\u2018\u2019]/g,"'").replace(/[\u201c\u201d]/g,'"');}
function plain(c){
  if(c==='\u00ad')return '';
  if(c.charCodeAt(0)>=128){
    c=quotes(c);
    if(O.acc){var s=c.normalize('NFD').replace(marks,'');if(s.length<c.normalize('NFD').length)c=s;}
  }
  return O.cs||O.re?c:c.toLowerCase();
}
var re=null,needle="";
if(O.re){
  var src=quotes(O.acc?Q.normalize('NFD').replace(marks,'').normalize('NFC'):Q),flags=O.cs?'g':'gi';
  try{re=new RegExp(src,flags+'u');}
  catch(e1){try{re=new RegExp(src,flags);}catch(e2){out.error=String(e2.message);return JSON.stringify(out);}}
}else{for(var q of Q)needle+=plain(q);if(!needle)return JSON.stringify(out);}
var disp="",dn=[],doff=[],gap=true,heading="",stop=false,steps=0;
function late(){if(!stop&&performance.now()-t0>300){stop=true;out.stopped=true;}return stop;}
function put(c,n,k){disp+=c;dn.push(n);doff.push(k);}
function add(n,ws){
  var d=n.data,keep=/^(pre|pre-wrap|break-spaces)$/.test(ws),lines=ws==='pre-line';
  for(var k=0;k<d.length;k++){
    var c=d[k];
    if(!keep&&(c===' '||c==='\t'||c==='\r'||c==='\f'||(c==='\n'&&!lines))){if(!gap){put(' ',n,k);gap=true;}}
    else{put(c,n,k);gap=c==='\n';}
  }
}
function isWordAt(k){return k>=0&&k<disp.length&&(function(c){return word.test(c)&&!cjk.test(c);})(String.fromCodePoint(disp.codePointAt(k)));}
function border(k){
  var p=k-1;
  if(p>0&&(disp.charCodeAt(p)&0xfc00)===0xdc00)p--;
  return !(isWordAt(p)&&isWordAt(k));
}
function cut(a,b,end){var s=Array.from(disp.slice(a,b));return (end?s.slice(-end):s).join('');}
function hit(a,b,fs,fe){
  var i=fs[a],j=fe[b-1];
  while(j<disp.length&&plain(disp[j])==='')j++;
  if(O.ww&&!(border(i)&&border(j)))return false;
  out.total++;
  if(out.rows.length<MAX){
    var r=document.createRange();
    r.setStart(dn[i],doff[i]);r.setEnd(dn[j-1],doff[j-1]+1);
    hits.push([r,r.toString()]);
    out.rows.push({before:cut(Math.max(0,i-80),i,40),match:cut(i,Math.min(j,i+400)),
      after:Array.from(disp.slice(j,j+120)).slice(0,60).join(''),heading:heading});
  }
  return true;
}
function flush(){
  if(disp&&!late()){
    var f="",fs=[],fe=[];
    for(var i=0;i<disp.length;){
      var ch=String.fromCodePoint(disp.codePointAt(i)),s=plain(ch);
      for(var u=0;u<s.length;u++){fs.push(i);fe.push(i+ch.length);}
      f+=s;i+=ch.length;
    }
    if(re){
      var m;re.lastIndex=0;
      while((m=re.exec(f))){
        if(!m[0].length){re.lastIndex+=f.codePointAt(re.lastIndex)>0xffff?2:1;}
        else hit(m.index,m.index+m[0].length,fs,fe);
        if(late())break;
      }
    }else{
      for(var p=f.indexOf(needle);p>=0;p=f.indexOf(needle,p)){
        p+=hit(p,p+needle.length,fs,fe)?needle.length:1;
        if(late())break;
      }
    }
  }
  disp="";dn=[];doff=[];gap=true;
}
var skip=/^(script|style|noscript|template|iframe|frame|object|embed|canvas|audio|video|input|textarea|select|title|desc|rp|rt)$/;
function walk(node,vis,ws){
  if(stop||(++steps%64===0&&late()))return;
  if(node.nodeType===3){if(vis)add(node,ws);return;}
  if(node.nodeType!==1)return;
  var tag=node.localName,cs=getComputedStyle(node);
  if(cs.display==='none'||cs.contentVisibility==='hidden')return;
  if(skip.test(tag)){
    if(tag==='iframe'||tag==='frame')out.frames=true;
    if(/^(iframe|input|textarea|select|object|video)$/.test(tag))flush();
    return;
  }
  if(tag==='br'){flush();return;}
  var block=!/^(inline|contents|ruby)/.test(cs.display);
  if(block)flush();
  if(/^h[1-6]$/.test(tag)||node.getAttribute('role')==='heading'){
    var h=(node.innerText||'').replace(/\s+/g,' ').trim();
    if(h){flush();heading=h.slice(0,200);}
  }
  var kids=node.shadowRoot?node.shadowRoot.childNodes:node.childNodes;
  if(tag==='slot'&&node.assignedNodes().length)kids=node.assignedNodes();
  if(tag==='details'&&!node.open){var sum=node.querySelector(':scope > summary');kids=sum?[sum]:[];}
  for(var k=0;k<kids.length&&!stop;k++)walk(kids[k],cs.visibility==='visible',cs.whiteSpace);
  if(block)flush();
}
try{var root=document.body||document.documentElement;if(root)walk(root,true,'normal');flush();}
catch(e){out.error="This page cannot be searched.";}
return JSON.stringify(out);
}))JS";
    auto flag = [](bool v) { return v ? "true" : "false"; };
    return std::string(kBody) + "(" + ExtensionsManager::js_string_literal(text) + ",{cs:" + flag(o.match_case) +
           ",ww:" + flag(o.whole_words) + ",acc:" + flag(o.ignore_accents) + ",re:" + flag(o.pattern) + "})";
}

// Scrolls the match of the last search to the middle and selects it. "gone" when the page changed since then, "lost" when
// nothing of that search is stored any more.
// The number the find bar shows after a jump to match `index` of the page (from 0): "3 of 13" for index 2. The bar's own
// count stays; a page that changed since can have fewer matches than the list. 0: the bar has counted nothing.
inline unsigned bar_number(int index, unsigned total) {
    if (index < 0 || total == 0) return 0;
    return std::min(static_cast<unsigned>(index) + 1, total);
}

// The line (from 0) of the find bar's match `current` (from 1). -1: the two do not hold the same matches.
inline int line_of_bar(unsigned current, unsigned total, int lines) {
    return current >= 1 && current <= total && total == static_cast<unsigned>(lines) ? static_cast<int>(current) - 1 : -1;
}

inline std::string go_script(int index) {
    static const char* const kBody = R"JS((function(i){
var h=globalThis.pwFindList;
if(!h)return 'lost';
var e=h[i];
if(!e)return 'gone';
var r=e[0];
if(!r.startContainer.isConnected||r.toString()!==e[1])return 'gone';
var el=r.startContainer.parentElement;
if(el)el.scrollIntoView({block:'center',inline:'nearest',behavior:'instant'});
function mid(){var b=r.getBoundingClientRect();return b.top+b.height/2;}
for(var p=el;p&&p!==document.body&&p!==document.documentElement;p=p.parentElement){
  if(p.scrollHeight>p.clientHeight&&/(auto|scroll)/.test(getComputedStyle(p).overflowY))
    p.scrollBy({top:mid()-(p.getBoundingClientRect().top+p.clientHeight/2),behavior:'instant'});
}
window.scrollBy({top:mid()-window.innerHeight/2,behavior:'instant'});
var s=window.getSelection();s.removeAllRanges();s.addRange(r.cloneRange());
return 'ok';
}))JS";
    return std::string(kBody) + "(" + std::to_string(index) + ")";
}

// A part of a row: valid UTF-8, no control characters, at most 200 characters (the end of it when keep_end).
inline std::string clean_part(const std::string& raw, bool keep_end = false) {
    const std::string s = passkeys::sanitize_utf8(raw);
    std::vector<std::string> chars;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        size_t n = 1;
        while (i + n < s.size() && (static_cast<unsigned char>(s[i + n]) & 0xC0) == 0x80) ++n;
        if (c == '\t' || c == '\n' || c == '\r') chars.emplace_back(" ");
        else if (c >= 0x20 && c != 0x7F && !(c == 0xC2 && n == 2 && static_cast<unsigned char>(s[i + 1]) < 0xA0))
            chars.push_back(s.substr(i, n));
        i += n;
    }
    const size_t count = chars.size() < kMaxPartChars ? chars.size() : kMaxPartChars;
    std::string out;
    for (size_t i = keep_end ? chars.size() - count : 0, end = i + count; i < end; ++i) out += chars[i];
    return out;
}

// The answer of search_script(). Anything that is not that shape is an error, never a crash.
inline Result parse(const std::string& json) {
    Result out;
    passkeys::Json j;
    if (json.size() > kMaxReplyBytes || !passkeys::json_parse(json, j, 8) || !j.is_object()) {
        out.error = kUnsearchable;
        return out;
    }
    std::string error = clean_part(j.get_string("error"));
    if (!error.empty()) {
        out.error = error == kUnsearchable ? kUnsearchable : kBadPattern;  // the engine's English message is not shown
        return out;
    }
    if (const passkeys::Json* rows = j.find("rows"); rows && rows->is_array()) {
        for (const passkeys::Json& r : rows->items) {
            if (out.rows.size() >= kMaxRows) break;
            if (!r.is_object()) continue;
            Row row;
            row.before = clean_part(r.get_string("before"), true);
            row.match = clean_part(r.get_string("match"));
            row.after = clean_part(r.get_string("after"));
            row.heading = clean_part(r.get_string("heading"));
            row.index = static_cast<int>(out.rows.size());  // the place of its range in the page
            out.rows.push_back(std::move(row));
        }
    }
    const int shown = static_cast<int>(out.rows.size());
    const double total = j.get_number("total", shown);
    out.total = !(total > shown) ? shown : total > 1e8 ? 100000000 : static_cast<int>(total);
    out.stopped = j.get_bool("stopped");
    out.frames = j.get_bool("frames");
    return out;
}

// Why a pattern is not run at all ("" = it is): too long, a repeat inside a repeat, or a back reference.
inline std::string refuse(const std::string& pattern) {
    size_t chars = 0;
    for (unsigned char c : pattern)
        if ((c & 0xC0) != 0x80) ++chars;
    if (chars > kMaxPatternChars) return kTooSlow;
    const size_t n = pattern.size();
    std::vector<bool> repeats{false};  // per open group: does it hold a repeat of varying length
    bool in_class = false, group_repeats = false;  // group_repeats: the thing just read is a group that holds one
    for (size_t i = 0; i < n; ++i) {
        const char c = pattern[i];
        if (c == '\\') {
            const char e = i + 1 < n ? pattern[i + 1] : '\0';
            if (!in_class && ((e >= '1' && e <= '9') || (e == 'k' && i + 2 < n && pattern[i + 2] == '<'))) return kTooSlow;
            ++i;
            if ((e == 'p' || e == 'P' || e == 'u') && i + 1 < n && pattern[i + 1] == '{')
                while (i + 1 < n && pattern[i] != '}') ++i;  // the braces name a character, they do not count
            group_repeats = false;
            continue;
        }
        if (in_class) {
            if (c == ']') in_class = false;
            continue;
        }
        bool quantifier = false, varies = false, many = false;
        if (c == '*' || c == '+') {
            quantifier = varies = many = true;
        } else if (c == '{') {  // {n}, {n,} or {n,m}; anything else is a plain brace
            size_t k = i + 1;
            auto number = [&](long& v) {
                const size_t from = k;
                for (v = 0; k < n && pattern[k] >= '0' && pattern[k] <= '9'; ++k)
                    if (v < 100000) v = v * 10 + (pattern[k] - '0');
                return k > from;
            };
            long low = 0, high = 0;
            if (number(low)) {
                bool open_end = false;
                high = low;
                if (k < n && pattern[k] == ',') {
                    ++k;
                    open_end = !number(high);
                }
                if (k < n && pattern[k] == '}') {
                    quantifier = true;
                    varies = open_end || high != low;
                    many = open_end || high > 1;
                    i = k;
                }
            }
        }
        if (quantifier) {
            if (many && group_repeats) return kTooSlow;
            if (varies) repeats.back() = true;
            if (i + 1 < n && pattern[i + 1] == '?') ++i;  // the lazy form
            group_repeats = false;
            continue;
        }
        group_repeats = false;
        if (c == '[') {
            in_class = true;
        } else if (c == '(') {
            repeats.push_back(false);
            if (i + 1 < n && pattern[i + 1] == '?') ++i;  // (?: (?= (?! (?<
        } else if (c == ')' && repeats.size() > 1) {
            group_repeats = repeats.back();
            repeats.pop_back();
            if (group_repeats) repeats.back() = true;
        }
    }
    return "";
}

inline std::string with_commas(int n) {
    std::string s = std::to_string(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}

// The line above the list.
inline std::string title(const Result& r) {
    if (!r.error.empty()) return r.error;
    std::string out;
    if (r.stopped)
        out = "Stopped after 300 ms. First " + with_commas(static_cast<int>(r.rows.size())) + " matches.";
    else if (r.total <= 0)
        out = "No matches";
    else if (r.total > static_cast<int>(r.rows.size()))
        out = "First " + with_commas(static_cast<int>(r.rows.size())) + " of " + with_commas(r.total) + " matches";
    else
        out = with_commas(r.total) + (r.total == 1 ? " match" : " matches");
    if (r.frames) out += std::string(out.back() == '.' ? " " : ". ") + "Text in frames is not listed.";
    return out;
}

// The line after `current` (or before it), going round at both ends; -1 = none is chosen yet, and the answer for no lines.
inline int step(int current, int total, bool back) {
    if (total <= 0) return -1;
    if (current < 0 || current >= total) return back ? total - 1 : 0;
    return (current + (back ? total - 1 : 1)) % total;
}

inline std::string escape_markup(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '\'') out += "&#39;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

// One line of the list as Pango markup: the match in bold.
inline std::string markup(const Row& r) {
    return escape_markup(r.before) + "<b>" + escape_markup(r.match) + "</b>" + escape_markup(r.after);
}

// "Copy all": the matches only, one per line.
inline std::string copy_text(const Result& r) {
    std::string out;
    for (const Row& row : r.rows) out += (out.empty() ? "" : "\n") + row.match;
    return out;
}

}  // namespace horeyeus::find_list
