#pragma once
// "Go to the top / the end of the page" (by roman a. s. arco): the scripts. Portable and pure; the ports run them.

#include <string>

namespace horeyeus::page_scroll {

// The element that moves when "the page" is scrolled: the page itself, or its largest scrolling part.
inline std::string pick_js() {
    return "var page=document.scrollingElement||document.documentElement;"
           "function pick(){var a=getComputedStyle(document.documentElement).overflowY,"
           "b=document.body?getComputedStyle(document.body).overflowY:'';"
           "if(page.scrollHeight>page.clientHeight+1&&a!=='hidden'&&b!=='hidden')return page;"
           "var best=page,area=0,all=document.querySelectorAll('*'),n=Math.min(all.length,20000);"
           "for(var i=0;i<n;i++){var e=all[i];if(e===page||e.scrollHeight<=e.clientHeight+1)continue;"
           "var o=getComputedStyle(e).overflowY;if(o!=='auto'&&o!=='scroll')continue;"
           "var s=e.clientWidth*e.clientHeight;if(s>area){area=s;best=e;}}return best;}";
}

inline std::string go_js(bool end, bool smooth) {
    return "(function(){try{" + pick_js() + "var p=pick();p.scrollTo({top:" + (end ? "p.scrollHeight" : "0") + ",behavior:'" +
           (smooth ? "smooth" : "instant") + "'});}catch(_){}})()";
}

}  // namespace horeyeus::page_scroll
