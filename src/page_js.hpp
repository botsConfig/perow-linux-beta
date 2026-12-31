#pragma once
// Page scripts of the Linux port that are built as strings (no GTK).

#include "content_scripts.hpp"

#include <string>

namespace horeyeus {

// A page with typed-in text (fields changed from their defaults, editable areas) stays loaded.
static const char* memory_saver_unsaved_js() {
    return "(function(){try{var e=document.querySelectorAll('input,textarea,[contenteditable]');for(var i=0;i<e.length;i++){var x=e[i];"
           "if(x.tagName==='INPUT'){var t=(x.type||'text').toLowerCase();if(t==='checkbox'||t==='radio'){if(x.checked!==x.defaultChecked)return true;}"
           "else if(t!=='hidden'&&t!=='submit'&&t!=='button'&&t!=='reset'&&t!=='image'&&x.value!==x.defaultValue)return true;}"
           "else if(x.tagName==='TEXTAREA'){if(x.value!==x.defaultValue)return true;}"
           "else if(x.isContentEditable&&(x.textContent||'').trim().length>0)return true;}return false;}catch(_){return true;}})()";
}

static std::string force_dark_apply_js() {
    return "(function(){try{var D=document;if(window.__horeyeusFD)return;var css=" +
           content_scripts_detail::js_literal(force_dark_css()) +
           ";try{var sh=new CSSStyleSheet();sh.replaceSync(css);D.adoptedStyleSheets=D.adoptedStyleSheets.concat([sh]);window.__horeyeusFD=sh;return;}catch(_){}"
           "var s=D.createElement('style');s.textContent=css;(D.head||D.documentElement).appendChild(s);window.__horeyeusFD=s;}catch(_){}})()";
}
static std::string force_dark_remove_js() {
    return "(function(){try{var h=window.__horeyeusFD;if(!h)return;"
           "if(typeof CSSStyleSheet!=='undefined'&&h instanceof CSSStyleSheet){document.adoptedStyleSheets=document.adoptedStyleSheets.filter(function(x){return x!==h;});}"
           "else if(h.parentNode){h.parentNode.removeChild(h);}window.__horeyeusFD=null;}catch(_){}})()";
}

// A user script that runs only on web pages (the shared user scripts also reach built-in pages).
static std::string web_pages_only_js(const std::string& script) {
    return "if(/^https?:$/.test(location.protocol)){" + script + "\n}";
}

// Adds one style sheet to the page (the page's own policy cannot stop an adopted sheet). Used for hidden elements.
static std::string site_css_js(const std::string& css) {
    return "(function(){try{var D=document,css=" + content_scripts_detail::js_literal(css) +
           ";try{var sh=new CSSStyleSheet();sh.replaceSync(css);D.adoptedStyleSheets=D.adoptedStyleSheets.concat([sh]);return;}catch(_){}"
           "var s=D.createElement('style');s.textContent=css;(D.head||D.documentElement).appendChild(s);}catch(_){}})()";
}

}  // namespace horeyeus
