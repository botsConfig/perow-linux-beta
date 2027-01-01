#pragma once
// perow://apps/ "Website apps" (by roman a. s. arco): the form that makes a website an app and the list of the apps.
// Served by build_load_error_page_html (builtin_extra_pages.hpp), so the page frame is built here from the shared page
// stylesheet. Names and addresses come from websites: they are HTML-escaped, and the form is filled through .value.
//
// Messages posted: app-create:{"name":"...","url":"...","keep":"1"|"0"}, app-open:<id>, app-remove:<id>.

#include "config.hpp"
#include "page_style.hpp"
#include "site_apps.hpp"
#include "text_util.hpp"

#include <cctype>
#include <sstream>
#include <string>
#include <vector>

namespace horeyeus::site_apps_page {

inline bool is_request(const std::string& url) {
#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__)
    std::string low = url.substr(0, 13);
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return low.rfind("perow://apps", 0) == 0 && (low.size() == 12 || low[12] == '/' || low[12] == '?' || low[12] == '#');
#else
    (void)url;
    return false;
#endif
}

// The percent-decoded value of `key` in the query of the address; "" when it is not there.
inline std::string query_value(const std::string& url, const std::string& key) {
    const std::size_t q = url.find('?');
    if (q == std::string::npos) return "";
    const std::size_t end = std::min(url.find('#', q), url.size());
    auto hex = [](char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t from = q + 1; from < end;) {
        const std::size_t stop = std::min(url.find('&', from), end);
        const std::string part = url.substr(from, stop - from);
        from = stop + 1;
        if (part.compare(0, key.size() + 1, key + "=") != 0) continue;
        std::string out;
        for (std::size_t i = key.size() + 1; i < part.size(); ++i) {
            if (part[i] == '%' && i + 2 < part.size() && hex(part[i + 1]) >= 0 && hex(part[i + 2]) >= 0) {
                out.push_back(static_cast<char>(hex(part[i + 1]) * 16 + hex(part[i + 2])));
                i += 2;
            } else {
                out.push_back(part[i]);
            }
        }
        return out;
    }
    return "";
}

namespace detail {

inline std::string esc(const std::string& s) { return escape_html(s); }

inline std::string row(const site_apps::App& app) {
    const std::string name = esc(app.name);
    std::ostringstream out;
    out << "<div class=\"row\" data-id=\"" << esc(app.id) << "\" data-url=\"" << esc(app.url) << "\"><div class=\"ap-what\"><span class=\"row-title\" translate=\"no\">" << name
        << "</span><span class=\"row-desc\" translate=\"no\">" << esc(app.url) << "</span></div>"
        << "<div class=\"row-ctl\"><button type=\"button\" class=\"btn btn-sm\" data-open aria-label=\"Open " << name << "\">Open</button>"
        << "<button type=\"button\" class=\"btn btn-del btn-sm\" data-del aria-label=\"Remove " << name << "\">Remove</button></div>"
        << "<div class=\"confirm\" role=\"group\" aria-label=\"Remove " << name << " from the program menu? Your data on the website stays.\">"
        << "<span>Remove " << name << " from the program menu? Your data on the website stays.</span>"
        << "<button type=\"button\" class=\"btn btn-del btn-sm\" data-yes>Remove</button>"
        << "<button type=\"button\" class=\"btn btn-sm\" data-no>Cancel</button></div></div>";
    return out.str();
}

inline const char* css() {
    return ".ap-label{display:block;margin:12px 0 4px;font-size:14px;font-weight:500}.ap-label:first-of-type{margin-top:0}"
           ".ap-err{margin:4px 0 0;color:var(--danger);font-size:13px}.ap-err:empty{margin:0}"
           ".ap-tick{display:flex;gap:8px;align-items:center;margin:16px 0 4px;cursor:pointer}"
           "#ap-form .actions{margin-top:16px}"
           ".wrap .row{flex-wrap:wrap}.ap-what{flex:1 1 240px;min-width:0}.ap-what span{overflow-wrap:anywhere}.wrap .row-ctl{margin-left:auto}"
           ".confirm{display:none;gap:8px;align-items:center;flex-wrap:wrap;width:100%}.confirm.show{display:flex}"
           ".confirm span{overflow-wrap:anywhere}[hidden]{display:none!important}"
           "#ap-again{display:block;margin:6px 0 0}";
}

inline const char* script() {
    return R"APJS(function post(m){try{window.webkit.messageHandlers.horeyeus.postMessage(BRIDGE_PREFIX+m);}catch(_){}}
// The real bridge: the built-in pages' post() is later rerouted through a reload, which would empty the form.
var livepost=post;
(function(){
var KEY='hy_apps';
function $(id){return document.getElementById(id);}
var form=$('ap-form'),name=$('ap-name'),url=$('ap-url'),go=$('ap-go');
name.value=name.dataset.value;url.value=url.dataset.value;
function err(field,text){$(field.id+'-err').textContent=text;field.setAttribute('aria-invalid',text?'true':'false');}
// The same cleaning of an address as site_apps::canonical_url: an address that is already an app is told before Create.
function clean(u){var m=/^(https?):\/\/([^\/\\?#]*)([\s\S]*)$/i.exec(u.replace(/^[ \t\r\n]+|[ \t\r\n]+$/g,''));if(!m)return'';
 var a=m[2].slice(m[2].lastIndexOf('@')+1),i=a.charAt(0)==='['?a.indexOf(']')+1:a.indexOf(':');if(i<0)i=a.length;
 var host=a.slice(0,i).replace(/[A-Z]+/g,function(c){return c.toLowerCase();}),port=a.slice(i),rest=m[3];if(!host)return'';
 if(!rest||rest.charAt(0)==='?'||rest.charAt(0)==='#')rest='/'+rest;
 return m[1].toLowerCase()+'://'+host+(port===':'?'':port)+rest;}
function again(){var u=clean(url.value);$('ap-again').hidden=!(u&&Array.prototype.some.call(document.querySelectorAll('.row[data-url]'),
 function(r){return clean(r.dataset.url)===u;}));}
url.addEventListener('input',again);again();
form.addEventListener('submit',function(e){e.preventDefault();if(go.disabled)return;
 var n=name.value.trim(),u=url.value.trim();err(name,'');err(url,'');
 if(!n){err(name,'Enter a name.');name.focus();return;}
 if(!/^https?:\/\/[^\/\s]/i.test(u)){err(url,'The address must start with https:// or http://.');url.focus();return;}
 go.disabled=true;go.textContent='Creating\u2026';setTimeout(function(){go.disabled=false;go.textContent='Create';},4000);
 livepost('app-create:'+JSON.stringify({name:n,url:u,keep:$('ap-keep').checked?'1':'0'}));});
function shut(row,focus){row.querySelector('.confirm').classList.remove('show');row.querySelector('.row-ctl').hidden=false;
 if(focus)row.querySelector('[data-del]').focus();}
function ask(row){document.querySelectorAll('.confirm.show').forEach(function(c){shut(c.closest('.row'));});
 row.querySelector('.row-ctl').hidden=true;row.querySelector('.confirm').classList.add('show');row.querySelector('[data-no]').focus();}
function dels(){return Array.prototype.slice.call(document.querySelectorAll('[data-del]'));}
function yes(row){shut(row);try{sessionStorage.setItem(KEY,Date.now()+' '+dels().indexOf(row.querySelector('[data-del]')));}catch(_){}
 livepost('app-remove:'+row.dataset.id);setTimeout(function(){location.reload();},900);}
document.addEventListener('click',function(e){var b=e.target.closest('button');if(!b)return;var row=b.closest('.row');if(!row)return;
 if(b.hasAttribute('data-open'))livepost('app-open:'+row.dataset.id);else if(b.hasAttribute('data-del'))ask(row);
 else if(b.hasAttribute('data-no'))shut(row,true);else if(b.hasAttribute('data-yes'))yes(row);});
document.addEventListener('keydown',function(e){if(e.key!=='Escape')return;var c=document.querySelector('.confirm.show');if(!c)return;
 e.preventDefault();shut(c.closest('.row'),true);});
// After a removal the page is loaded again: the focus goes to the app in its place, else to the heading of the list.
var t=[];try{t=(sessionStorage.getItem(KEY)||'').split(' ');sessionStorage.removeItem(KEY);}catch(_){}
if(+t[0]&&Date.now()-t[0]<5000){var all=dels();(all[Math.min(+t[1]||0,all.length-1)]||$('ap-list')).focus();}
else if(name.hasAttribute('data-focus')){name.focus();name.select();}
// Filled from the address: Enter creates nothing until something in the form was changed by hand.
if(url.dataset.value)form.addEventListener('keydown',function(e){
 if(e.key==='Enter'&&e.target.tagName==='INPUT'&&name.value===name.dataset.value&&url.value===url.dataset.value)e.preventDefault();});
})();)APJS";
}

}  // namespace detail

inline std::string page_html(const UserConfig& cfg, const std::string& url, const std::vector<site_apps::App>& apps) {
    // ?add=<address>&name=<page title> fills the form; nothing is created before the press.
    std::string add = query_value(url, "add"), name;
    if (add.size() > site_apps::kMaxUrl || !site_apps::detail::plain_text(add)) add.clear();
    if (!add.empty()) {
        name = site_apps::clean_name(query_value(url, "name"));
        if (name.empty()) name = site_apps::clean_name(site_apps::host_name(add));
    }
    std::string token;
    for (char c : cfg.bridge_token)
        if (std::isalnum(static_cast<unsigned char>(c))) token.push_back(c);
    std::ostringstream out;
    out << "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        << "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        << "<title>Website apps</title><style>" << page_base_css(cfg.palette()) << detail::css() << "</style></head><body><main class=\"wrap\">"
        << "<header class=\"top\"><div class=\"brand\"><div><h1>Website apps</h1>"
        << "<div class=\"muted\">A website in a window of its own, with an entry in your program menu.</div></div></div></header>"
        << "<section class=\"card\"><h2>Make a website an app</h2><form id=\"ap-form\" novalidate autocomplete=\"off\">"
        << "<label class=\"ap-label\" for=\"ap-name\">Name</label>"
        << "<input class=\"input\" type=\"text\" id=\"ap-name\" maxlength=\"40\" aria-describedby=\"ap-name-err\" data-value=\""
        << detail::esc(name) << "\"" << (add.empty() ? "" : " data-focus") << "><p class=\"ap-err\" id=\"ap-name-err\" role=\"alert\"></p>"
        << "<label class=\"ap-label\" for=\"ap-url\">Address</label>"
        << "<input class=\"input\" type=\"text\" inputmode=\"url\" id=\"ap-url\" spellcheck=\"false\" aria-describedby=\"ap-url-err\" data-value=\""
        << detail::esc(add) << "\"><p class=\"ap-err\" id=\"ap-url-err\" role=\"alert\"></p>"
        << "<div role=\"status\"><span class=\"row-desc\" id=\"ap-again\" hidden>This website is already an app. "
           "Create updates its name and icon.</span></div>"
#if defined(_WIN32)
        // No list of websites to stay signed in on here: the choice is not offered.
        << "<input type=\"checkbox\" id=\"ap-keep\" hidden>"
#else
        << "<label class=\"ap-tick\"><input type=\"checkbox\" id=\"ap-keep\" aria-describedby=\"ap-keep-help\">"
        << "<span>Keep me signed in on this website</span></label>"
        << "<span class=\"row-desc\" id=\"ap-keep-help\">Without this you are signed out when you close the app.</span>"
#endif
        << "<div class=\"actions\"><button type=\"submit\" class=\"btn btn-primary\" id=\"ap-go\">Create</button></div></form></section>"
        << "<section class=\"card\"><h2 id=\"ap-list\" tabindex=\"-1\">Your apps</h2>";
    if (apps.empty())
        out << "<div class=\"empty\"><p class=\"empty-title\">No apps yet</p>"
               "<p class=\"muted\">Open a website and choose Make this website an app in the menu.</p></div>";
    for (const site_apps::App& app : apps) out << detail::row(app);
    out << "</section><footer><span>PEROW &middot; Website apps</span><span>by roman a. s. arco</span></footer></main>"
        << "<script>const BRIDGE_PREFIX='" << (token.empty() ? std::string() : "@internal:" + token + ":") << "';" << question_keys_js() << detail::script()
        << "</script></body></html>";
    return out.str();
}

inline std::string page_html(const UserConfig& cfg, const std::string& url) { return page_html(cfg, url, site_apps::list()); }

}  // namespace horeyeus::site_apps_page
