// Reading aids for websites (by roman a. s. arco): contrast, spacing, underlined links, a keyboard ring, less motion and
// the reading line. Here are the style sheet, the sites left alone, the Settings card and the line's script. The sheet is
// put on the tabs by gtk_reading_aids.hpp. Pure C++, portable.
#pragma once

#include "config.hpp"
#include "passkeys.hpp"  // json_quote

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

namespace horeyeus::reading_aids {

struct Aid { const char* name; bool UserConfig::*on; const char* title; const char* desc; };
inline const std::vector<Aid>& aids() {
    static const std::vector<Aid> list = {
        {"contrast", &UserConfig::aid_contrast, "High contrast",
         "Black text on white, or white on black with a dark theme. Links are underlined. Pictures and videos stay as they are."},
        {"spacing", &UserConfig::aid_spacing, "More space in text", "Taller lines and wider gaps between letters, words and paragraphs."},
        {"links", &UserConfig::aid_links, "Underline links", "Every link has a line under it."},
        {"focus", &UserConfig::aid_focus, "Show clearly where the keyboard is", "A wide ring in two colours around the thing the keyboard is on."},
        {"motion", &UserConfig::aid_motion, "Less motion", "Animations on websites end at once and pages do not glide."}};
    return list;
}

inline bool any(const UserConfig& cfg) {
    for (const Aid& a : aids())
        if (cfg.*a.on) return true;
    return false;
}

// ==================== THE STYLE SHEET ====================
struct Colours { const char* paper; const char* text; const char* link; const char* visited; };
inline Colours colours(bool dark) {
    return dark ? Colours{"#000000", "#ffffff", "#ffff00", "#ffb3ff"} : Colours{"#ffffff", "#000000", "#0000cc", "#551a8b"};
}

// Added as a sheet of the user: with !important it wins over the page's own rules. "" when no aid is on.
inline std::string sheet(const UserConfig& cfg, bool dark) {
    std::string o;
    if (cfg.aid_contrast) {
        const Colours c = colours(dark);
        const std::string paper = c.paper, text = c.text, link = c.link, visited = c.visited;
        o += std::string(":root{color-scheme:") + (dark ? "dark" : "light") + " !important}"
             // "Make websites dark" turns the whole page round with a filter; here the colours are decided, so it is taken off.
             "html,img,video,picture,canvas,svg image,iframe,[style*=\"background-image\"]{filter:none !important}"
             "html,body{background-color:" + paper + " !important}"
             // Empty boxes keep their colour, so a layer over a picture does not hide it. :where() keeps the link rules stronger.
             "*:where(:not(img,video,canvas,svg,svg *,picture,iframe,object,embed,:empty)){background-color:" + paper + " !important}"
             "*:where(:not(svg,svg *)),*::before,*::after{color:" + text + " !important;-webkit-text-fill-color:currentcolor !important;"
             "text-shadow:none !important}"
             "input,textarea,select,button{color:" + text + " !important;background-color:" + paper + " !important;"
             "background-image:none !important;border:1px solid " + text + " !important}"
             "::placeholder{color:" + text + " !important}"
             "a[href],a[href] *{color:" + link + " !important}"
             "a:visited,a:visited *{color:" + visited + " !important}"
             "a[href]{text-decoration-color:" + link + " !important}";
    }
    if (cfg.aid_contrast || cfg.aid_links) o += "a[href],a[href] *{text-decoration-line:underline !important}";
    if (cfg.aid_spacing)  // the values of WCAG 1.4.12
        o += "*{line-height:1.5 !important;letter-spacing:0.12em !important;word-spacing:0.16em !important}"
             "p{margin-bottom:2em !important}";
    if (cfg.aid_focus)
        // A positioned neighbour must not paint over the ring. position is without !important on purpose: at user level it
        // then loses to every position the page sets itself, so nothing jumps.
        o += "a:focus-visible,button:focus-visible,input:focus-visible,select:focus-visible,textarea:focus-visible,"
             "summary:focus-visible{position:relative}"
             ":focus-visible{outline:3px solid #0b3cc1 !important;outline-offset:0 !important;box-shadow:0 0 0 6px #ffd400 !important;"
             "z-index:2147483647 !important}";
    if (cfg.aid_motion)
        o += "*,*::before,*::after{animation-delay:0s !important;animation-duration:0.001s !important;"
             "animation-iteration-count:1 !important;transition-delay:0s !important;transition-duration:0.001s !important;"
             "scroll-behavior:auto !important}";
    return o;
}

// For an engine without style sheets of the user: a script that puts the sheet into a document, on websites only and not on
// the sites left alone. It is run in every new document, and again in the open ones after a change; an empty sheet takes
// the one it put there away. A constructed sheet is not stopped by a page's content security policy.
inline std::string sheet_script(const std::string& css, const std::vector<std::string>& skip_hosts) {
    std::string skip;
    for (const std::string& h : skip_hosts) skip += (skip.empty() ? "" : ",") + passkeys::json_quote(h);
    return "(function(){try{var p=location.protocol;if(p!=='http:'&&p!=='https:')return;var css=" + passkeys::json_quote(css) +
           ",skip=[" + skip + "],h=location.hostname.toLowerCase();"
           "if(skip.some(function(s){return h===s||h.slice(-s.length-1)==='.'+s;}))css='';"
           "var s=window.__perowAids;"
           "if(!css){if(s)document.adoptedStyleSheets=document.adoptedStyleSheets.filter(function(x){return x!==s;});"
           "window.__perowAids=undefined;return;}"
           "if(!s){s=new CSSStyleSheet();window.__perowAids=s;}s.replaceSync(css);"
           "var put=function(){if(window.__perowAids===s&&document.adoptedStyleSheets.indexOf(s)<0)"
           "document.adoptedStyleSheets=document.adoptedStyleSheets.concat(s);};put();"
           "document.addEventListener('DOMContentLoaded',put,{once:true});addEventListener('load',put,{once:true});"
           "}catch(_){}})()";
}

// The sheet is for websites only: built-in pages, goudp and files are never matched.
inline std::vector<std::string> allow_patterns() { return {"http://*/*", "https://*/*"}; }

// ==================== SITES LEFT ALONE ====================
// The host of an address or of what was typed, lower-case and without "www."; "" when it is none.
inline std::string host_of(const std::string& address) {
    const std::size_t first = address.find_first_not_of(" \t\r\n");
    if (first == std::string::npos || address.size() > 2000) return {};
    const std::string text = address.substr(first, address.find_last_not_of(" \t\r\n") - first + 1);
    const std::size_t scheme = text.find("://");
    const std::size_t begin = scheme == std::string::npos ? 0 : scheme + 3;
    const std::size_t end = text.find_first_of("/?#", begin);
    std::string part = text.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
    const std::size_t at = part.rfind('@');
    if (at != std::string::npos) part.erase(0, at + 1);
    const std::string host = UserConfig::normalize_top_site_host(part);
    return host.find('.') == std::string::npos ? std::string() : host;
}

inline std::vector<std::string> sites(const std::string& hosts) {
    std::vector<std::string> out;
    std::istringstream in(UserConfig::sanitize_cookie_keep_sites(hosts, UserConfig::kMaxAidSkipSites));
    for (std::string h; std::getline(in, h, ',');) out.push_back(h);
    return out;
}

inline std::vector<std::string> skip_patterns(const std::string& hosts) {
    std::vector<std::string> out;
    for (const std::string& h : sites(hosts))
        for (const char* before : {"http://", "https://", "http://*.", "https://*."}) out.push_back(before + h + "/*");
    return out;
}

inline bool covers(const std::string& entry, const std::string& host) {
    return host == entry ||
           (host.size() > entry.size() && host.compare(host.size() - entry.size() - 1, std::string::npos, "." + entry) == 0);
}

inline bool site_skipped(const UserConfig& cfg, const std::string& host) {
    for (const std::string& entry : sites(cfg.aid_skip_sites))
        if (covers(entry, host)) return true;
    return false;
}

inline void store_sites(UserConfig& cfg, const std::vector<std::string>& list) {
    std::string out;
    for (const std::string& h : list) out += (out.empty() ? "" : ",") + h;
    cfg.aid_skip_sites = out;
}

// true: the site is on the list now. false: not a website address, or the list is full.
inline bool add_site(UserConfig& cfg, const std::string& text) {
    const std::string host = host_of(text);
    if (host.empty()) return false;
    std::vector<std::string> list = sites(cfg.aid_skip_sites);
    if (std::find(list.begin(), list.end(), host) != list.end()) return true;
    if (list.size() >= UserConfig::kMaxAidSkipSites) return false;
    list.push_back(host);
    store_sites(cfg, list);
    return true;
}

// One line of the list is taken away.
inline void remove_site(UserConfig& cfg, const std::string& host) {
    std::vector<std::string> list = sites(cfg.aid_skip_sites);
    list.erase(std::remove(list.begin(), list.end(), host), list.end());
    store_sites(cfg, list);
}

// Every line that covers this host is taken away, so the aids reach it again.
inline void allow_site(UserConfig& cfg, const std::string& host) {
    std::vector<std::string> list = sites(cfg.aid_skip_sites);
    list.erase(std::remove_if(list.begin(), list.end(), [&](const std::string& e) { return covers(e, host); }), list.end());
    store_sites(cfg, list);
}

// ==================== MESSAGES OF THE SETTINGS PAGE ====================
// "cfg_aid:<name>=1|0", "cfg_aid_skip:<host>", "cfg_aid_skip_remove:<host>". false: nothing to save; `problem` then says
// why, when the user should be told.
inline bool apply_message(UserConfig& cfg, const std::string& msg, std::string& problem) {
    if (msg.rfind("cfg_aid:", 0) == 0) {
        const std::string choice = msg.substr(8);
        for (const Aid& a : aids()) {
            const std::string on = std::string(a.name) + "=1", off = std::string(a.name) + "=0";
            if (choice != on && choice != off) continue;
            cfg.*a.on = choice == on;
            return true;
        }
    } else if (msg.rfind("cfg_aid_skip:", 0) == 0) {
        const std::string text = msg.substr(13);
        if (add_site(cfg, text)) return true;
        problem = host_of(text).empty() ? "Type a website address, for example example.org"
                                        : "The list is full (200 websites). Remove one first.";
    } else if (msg.rfind("cfg_aid_skip_remove:", 0) == 0) {
        remove_site(cfg, msg.substr(20));
        return true;
    }
    return false;
}

// ==================== THE SETTINGS CARD ====================
// What the row "Make websites dark" says while High contrast is on; the card's script shows and hides it. A line of its
// own under the description: inside it, the two would be one longer text that the page translation does not know.
inline std::string dark_note(bool contrast) {
    return std::string("<span class=\"row-desc\" id=\"aid-dark-note\"") + (contrast ? "" : " hidden") +
           ">High contrast is on, so it decides the colours.</span>";
}

// The sample paragraph, its styles and the script that shows a switch at once.
inline std::string sample_html(const UserConfig& cfg, bool dark) {
    const Colours c = colours(dark);
    std::string classes = "aid-sample";
    for (const Aid& a : aids())
        if (cfg.*a.on) classes += std::string(" aid-") + a.name;
    return std::string("<style>.aid-sample{margin-top:var(--s4);padding:var(--s4);border:1px solid var(--border);"
                       "border-radius:var(--r-card);color:var(--muted);line-height:1.3}.aid-sample p{margin:0 0 8px}"
                       ".aid-sample a{color:var(--accent-text);text-decoration:none}") +
           ".aid-sample.aid-contrast{background:" + c.paper + ";color:" + c.text + "}"
           ".aid-sample.aid-contrast a{color:" + c.link + ";text-decoration:underline}"
           ".aid-sample.aid-links a{text-decoration:underline}"
           ".aid-sample.aid-spacing p{line-height:1.5;letter-spacing:.12em;word-spacing:.16em;margin-bottom:2em}"
           ".aid-sample.aid-focus a{outline:3px solid #0b3cc1;box-shadow:0 0 0 6px #ffd400}"
           ".aid-list .row{flex-wrap:nowrap}.aid-list .row-title{overflow-wrap:anywhere}</style>"
           "<div class=\"" + classes + "\" id=\"aid-sample\" role=\"img\" aria-label=\"Sample\">"
           "<p>The harbour woke up slowly that morning. Two boats came in, and somebody opened the caf&eacute; by the water.</p>"
           "<p><a>This is what a link looks like.</a></p></div>"
           "<script>function aidSample(){const s=document.getElementById('aid-sample');if(!s)return;"
           "document.querySelectorAll('#reading-aids input[data-post]').forEach(e=>{const n=e.dataset.post.split(':')[1];"
           "s.classList.toggle('aid-'+n,e.checked);if(n==='contrast'){const d=document.getElementById('aid-dark-note');"
           "if(d)d.hidden=!e.checked;}});}</script>";
}

// The card on Settings > Tabs and browsing. The page builder passes its heading and its row and switch makers. Like the
// Reader mode card it comes without its closing tag.
template <class Row, class Switch>
std::string card_html(const UserConfig& cfg, const std::string& heading, Row row, Switch toggle) {
    std::string o = "<div class=\"card\" id=\"reading-aids\" data-keywords=\"reading aids accessibility contrast dyslexia "
                    "animations motion spacing underline links focus keyboard\">" + heading +
                    "<p class=\"muted\">They change how websites look, in every tab. PEROW's own pages stay as they are.</p>";
    for (const Aid& a : aids()) {
        std::string box = toggle(std::string("cfg_aid:") + a.name, cfg.*a.on, a.title);
        const std::string usual = "onchange=\"toggle(this)\"";
        const std::size_t at = box.find(usual);
        if (at != std::string::npos)
            box.replace(at, usual.size(), "onchange=\"post(this.dataset.post+'='+(this.checked?'1':'0'));flashSaved();aidSample()\"");
        o += row(a.title, a.desc, std::string("reading aids accessibility ") + a.name, box);
    }
    o += sample_html(cfg, !cfg.palette().is_light);
    o += "<h3 class=\"row-title\" style=\"margin:var(--s4) 0 4px\">Not on these sites</h3>";
    const std::vector<std::string> list = sites(cfg.aid_skip_sites);
    if (list.empty()) o += "<p class=\"muted\">No website yet.</p>";
    else {
        o += "<div class=\"aid-list\">";
        for (const std::string& h : list)  // a stored host holds letters, digits, dots and hyphens only
            o += row("<span translate=\"no\">" + h + "</span>", "", "reading aids not on these sites " + h,
                     "<button type=\"button\" class=\"btn btn-del btn-sm\" aria-label=\"Remove " + h +
                         " from the list\" onclick=\"post('cfg_aid_skip_remove:" + h + "');setTimeout(()=>location.reload(),150)\">Remove</button>");
        o += "</div>";
    }
    o += row("Add a website", "For example example.org. Its subdomains are included.", "reading aids not on these sites add a website",
             "<input id=\"aid-skip-add\" class=\"ctl-wide\" type=\"text\" spellcheck=\"false\" autocomplete=\"off\" maxlength=\"300\" "
             "placeholder=\"example.org\" aria-label=\"Website without reading aids\">"
             "<button type=\"button\" class=\"btn\" onclick=\"var v=document.getElementById('aid-skip-add').value.trim();"
             "if(v){post('cfg_aid_skip:'+v);setTimeout(()=>location.reload(),150)}\">Add</button>");
    return o;
}

// ==================== READING LINE ====================
// Runs in a script world of its own. One element with a closed shadow root that lets the pointer through: a clear band
// of three text lines, everything around it dimmed.
inline std::string line_script(bool on) {
    if (!on) return "(function(){if(window.__perowLine)window.__perowLine.end();})()";
    return R"JS((function(){
if(window.__perowLine)return;
var d=document,W=window,de=d.documentElement;if(!de||!de.attachShadow)return;
var host=d.createElement('perow-reading-line');
host.setAttribute('style','all:initial !important;display:block !important;position:fixed !important;top:0 !important;left:0 !important;right:0 !important;bottom:0 !important;overflow:hidden !important;pointer-events:none !important;z-index:2147483647 !important');
var cs=W.getComputedStyle(d.body||de),lh=parseFloat(cs.lineHeight);
if(!(lh>0))lh=(parseFloat(cs.fontSize)||16)*1.4;
lh=Math.max(16,Math.min(60,lh));
var f=W.getComputedStyle(de).filter;
if(f&&f.indexOf('invert')>=0)host.style.setProperty('filter',f,'important');
var band=d.createElement('div'),h=Math.round(lh*3),top=0,last=null;
band.setAttribute('style','position:absolute;left:0;right:0;height:'+h+'px;pointer-events:none;box-shadow:0 0 0 200vmax rgba(0,0,0,0.35)');
function at(y){top=Math.max(0,Math.min(y,W.innerHeight-h));band.style.top=top+'px';}
function follow(e){if(!e.isTrusted||e.clientY===last)return;last=e.clientY;at(e.clientY-h/2);}
host.attachShadow({mode:'closed'}).appendChild(band);
de.appendChild(host);
at(Math.round(W.innerHeight/4-h/2));
W.addEventListener('mousemove',follow,{capture:true,passive:true});
W.__perowLine={step:function(n){at(top+n*lh);},end:function(){W.removeEventListener('mousemove',follow,{capture:true});host.remove();W.__perowLine=null;}};
})())JS";
}

inline std::string line_step_script(int lines) {
    return "(function(){if(window.__perowLine)window.__perowLine.step(" + std::to_string(lines < 0 ? -1 : 1) + ");})()";
}

}  // namespace horeyeus::reading_aids
