#pragma once
// What the filter list stopped, as far as a page can tell. A stopped script or picture only fires "error" at its element
// (Resource Timing does not list it), so a script in every frame reports the hosts of failed elements and HostIndex keeps
// those the list names. The message is page content: whoever reads it checks and caps it. Pure, unit-tested.

#include <string>
#include <vector>

namespace horeyeus::blocked_report {

inline constexpr char kPrefix[] = "blocked-hosts:";
inline constexpr size_t kPrefixLength = sizeof(kPrefix) - 1;
inline constexpr size_t kMaxMessage = kPrefixLength + 4096;
inline constexpr size_t kMaxHosts = 50;  // per message

// One entry per failed address; at most 50 hosts in a message and 20 messages from one document.
inline std::string script() {
    return R"JS((function(){
if(location.protocol==='perow:')return;
var seen=new Set(),waiting=[],sent=0,timer=0;
function send(){
  timer=0;
  var hosts=[],size=0;
  while(waiting.length&&hosts.length<50&&size+waiting[0].length<4000){size+=waiting[0].length+1;hosts.push(waiting.shift());}
  if(!hosts.length||sent>=20)return;
  sent++;
  try{window.webkit.messageHandlers.horeyeus.postMessage('blocked-hosts:'+hosts.join(','));}catch(e){}
  if(waiting.length&&sent<20)timer=setTimeout(send,200);
}
window.addEventListener('error',function(ev){
  try{
    var el=ev.target;
    if(!el||!el.tagName||seen.size>=1000)return;
    var src=el.currentSrc||el.src||el.data||(el.tagName==='LINK'?el.href:'');
    if(typeof src!=='string'||!src)return;
    var url=new URL(src,document.baseURI);
    if(url.protocol!=='http:'&&url.protocol!=='https:')return;
    var host=url.hostname.toLowerCase();
    if(seen.has(url.href)||!/^[a-z0-9._-]{1,253}$/.test(host))return;
    seen.add(url.href);waiting.push(host);
    if(!timer)timer=setTimeout(send,200);
  }catch(e){}
},true);
})();)JS";
}

inline std::vector<std::string> parse(const std::string& msg) {
    std::vector<std::string> hosts;
    if (msg.rfind(kPrefix, 0) != 0 || msg.size() > kMaxMessage) return hosts;
    for (size_t start = kPrefixLength; start < msg.size() && hosts.size() < kMaxHosts;) {
        size_t end = msg.find(',', start);
        if (end == std::string::npos) end = msg.size();
        const std::string host = msg.substr(start, end - start);
        bool ok = !host.empty() && host.size() <= 253;
        for (const char c : host)
            ok = ok && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_');
        if (ok) hosts.push_back(host);
        start = end + 1;
    }
    return hosts;
}

}  // namespace horeyeus::blocked_report
