#pragma once
// The watcher of a website: runs in a world of the browser's own, where the page can neither reach it nor send for it,
// and takes only events the engine marks as the user's. The script is an expression whose value is a promise: it answers
// one thing at a time, and is run again for the next one. Answers, as JSON text:
//   {"e":"up","x":..,"y":..}  a selection made with the mouse; where it was released, in device pixels
//   {"e":"off"}              the end of that selection
//   {"e":"link","u":".."}    Alt+click / Alt+Enter on a link (the click Enter makes has Alt too; Chromium would download)

#include <string>

namespace horeyeus::page_watch {

inline std::string watch_js() {
    return "(function(){var W=window;if(!W.__sbnext){var q=[],w=null,down=null;"
           "var put=function(m){if(w){var f=w;w=null;f(m);}else if(q.length<8)q.push(m);};"
           "W.__sbnext=function(){return new Promise(function(r){if(q.length)r(q.shift());else w=r;});};"
           "var off=function(){if(W.__sblive){W.__sblive=false;put('{\"e\":\"off\"}');}};"
           "addEventListener('mousedown',function(e){if(!e.isTrusted)return;off();"
           "down=e.button===0?[e.clientX,e.clientY]:null;},true);"
           "addEventListener('mouseup',function(e){if(!e.isTrusted||e.button!==0||!down)return;var d=down;down=null;"
           "if(e.altKey||e.detail<2&&Math.hypot(e.clientX-d[0],e.clientY-d[1])<4)return;W.__sblive=true;"
           "put(JSON.stringify({e:'up',x:e.clientX*devicePixelRatio,y:e.clientY*devicePixelRatio}));},true);"
           "addEventListener('click',function(e){if(!e.isTrusted||e.button!==0||!e.altKey||e.ctrlKey||e.shiftKey||e.metaKey)return;"
           "var p=e.composedPath?e.composedPath():[e.target];for(var i=0;i<p.length;i++){var a=p[i];"
           "if(a&&(a.tagName==='A'||a.tagName==='AREA')&&a.href){var u=String(a.href);if(!/^https?:/i.test(u)||u.length>4096)return;"
           "e.preventDefault();e.stopImmediatePropagation();put(JSON.stringify({e:'link',u:u}));return;}}},true);"
           "['wheel','keydown','scroll','pagehide','blur'].forEach(function(t){addEventListener(t,function(e){"
           "if(e.isTrusted&&(t!=='blur'||e.target===W))off();},{capture:true,passive:true});});}"
           "return W.__sbnext();})()";
}

}  // namespace horeyeus::page_watch
