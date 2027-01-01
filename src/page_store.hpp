#pragma once
// What a built-in page remembers across a redraw (by roman a. s. arco). Where such a page is loaded from a string
// (Windows) the engine gives it no sessionStorage and refuses history.replaceState(..., "?x"), so a page that is drawn
// again has forgotten its section, its search and its scroll position. The script below gives both back: the values go
// to the browser, which holds them per tab, in memory only, and writes them into the next drawing of the same page.
// Pure text handling; where sessionStorage works the script does nothing.

#include "extensions_manager.hpp"  // js_string_literal

#include <cstddef>
#include <map>
#include <string>

namespace horeyeus::page_store {

inline constexpr const char* kMessage = "page-store:";  // page-store:<page>:<the values as a JSON object>
inline constexpr std::size_t kMaxBytes = 128 * 1024;    // of one page's values; more is not kept

// "settings" for "perow://settings/?tab=privacy"; "" for anything that is not a built-in page.
inline std::string page_of(const std::string& url) {
    const std::string scheme = "perow://";
    if (url.rfind(scheme, 0) != 0) return "";
    const std::string name = url.substr(scheme.size(), url.find_first_of("/?#", scheme.size()) - scheme.size());
    for (const char c : name)
        if (!((c >= 'a' && c <= 'z') || c == '-')) return "";
    return name.empty() ? "home" : name;
}

// Takes a message of the script (the bridge prefix already removed). False: it is another message.
inline bool keep(std::map<std::string, std::string>& store, const std::string& msg) {
    const std::string head = kMessage;
    if (msg.rfind(head, 0) != 0) return false;
    const std::size_t colon = msg.find(':', head.size());
    if (colon == std::string::npos) return true;
    const std::string page = msg.substr(head.size(), colon - head.size());
    if (page.empty() || page_of("perow://" + page) != page) return true;
    const std::string values = msg.substr(colon + 1);
    if (values.size() > kMaxBytes || values.empty() || values.front() != '{') store.erase(page);
    else store[page] = values;
    return true;
}

// The <script> written in front of the page `url`. `bridge_prefix` is "@internal:<token>:", which the page holds anyway.
inline std::string script(const std::map<std::string, std::string>& store, const std::string& url, const std::string& bridge_prefix) {
    const std::string page = page_of(url);
    if (page.empty()) return "";
    const auto found = store.find(page);
    return "<script>(function(){try{if(window.sessionStorage)return;}catch(_){}var P=" +
           ExtensionsManager::js_string_literal(bridge_prefix + kMessage + page + ":") + ",m={};try{m=JSON.parse(" +
           ExtensionsManager::js_string_literal(found == store.end() ? "{}" : found->second) +
           ")||{};}catch(_){}"
           "function save(){try{window.chrome.webview.postMessage(P+JSON.stringify(m));}catch(_){}}"
           "function has(k){return Object.prototype.hasOwnProperty.call(m,k);}"
           "var s={getItem:function(k){return has(k)?m[k]:null;},setItem:function(k,v){m[k]=String(v);save();},"
           "removeItem:function(k){if(has(k)){delete m[k];save();}},clear:function(){m={};save();},"
           "key:function(i){var a=Object.keys(m);return i<a.length?a[i]:null;}};"
           "Object.defineProperty(s,'length',{get:function(){return Object.keys(m).length;}});"
           "Object.defineProperty(window,'sessionStorage',{configurable:true,get:function(){return s;}});"
           // "?show=x" and the like: refused by the engine, so the next drawing gets it as window.__pageQuery.
           "var h=window.history,r=h&&h.replaceState;if(r)h.replaceState=function(a,b,u){try{r.call(h,a,b,u);}catch(_){"
           "var t=String(u||''),i=t.indexOf('?');if(i>=0){window.__pageQuery=t.slice(i);m.hy_query=JSON.stringify({q:t.slice(i),t:Date.now()});save();}}};"
           "try{var o=JSON.parse(m.hy_query||'null');if(o){delete m.hy_query;save();"
           "if(Date.now()-o.t<5000&&!window.__pageQuery)window.__pageQuery=o.q;}}catch(_){}"
           "})();</script>";
}

}  // namespace horeyeus::page_store
