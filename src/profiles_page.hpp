#pragma once
// perow://profiles/ (by roman a. s. arco): the profiles of this computer account, with a form for a new one and Open,
// Rename and Delete per row. Linux only. Pure: the browser acts on the messages the page posts and checks them again.
//
// Messages posted: profile-create:{id:"",name}, profile-open:{id,name}, profile-rename:{id,name} (the new name) and
// profile-delete:{id,name} (after a question in the row). They keep the real bridge; the page loads itself again after
// them, and its address says where the focus goes then.

#include "builtin_extra_pages.hpp"  // extra_html_escape; it includes this file at its end
#include "profiles.hpp"

#include <sstream>
#include <string>
#include <vector>

namespace horeyeus {

// Defined in tools_pages.hpp, which is included at the end: that header itself needs all of builtin_extra_pages.hpp.
namespace tools_pages_detail {
inline std::string page(const std::string& title, const std::string& subtitle, const std::string& actions_html,
                        const std::string& body_html, const std::string& script, const std::string& footer_label,
                        const UserConfig* cfg, bool user_title, bool user_subtitle);
}

namespace profiles_page {

inline bool is_request(const std::string& url) {
    std::string low = url.substr(0, 17);
    for (char& c : low)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return low.rfind("perow://profiles", 0) == 0 && (low.size() == 16 || low[16] == '/' || low[16] == '?' || low[16] == '#');
}

inline const char* script() {
    return R"JS(
var livepost=post;
function trim(s){return s.replace(/^ +| +$/g,'');}
function rows(){return Array.from(document.querySelectorAll('[data-profile]'));}
function rowOf(e){return e.closest('[data-profile]');}
function field(){return document.getElementById('p-new');}
function say(p,text){p.textContent=text;p.hidden=!text;}
function problem(name,row){if(!name)return 'Enter a name.';
if(/[\u0000-\u001f\u007f-\u009f\u061c\u200e\u200f\u2028-\u202e\u2066-\u2069]/.test(name))return 'A name cannot contain control characters.';
if(Array.from(name).length>40)return 'This name is too long.';
var low=name.toLowerCase();
if(rows().some(function(r){return r!==row&&r.dataset.name.toLowerCase()===low;}))return 'There is already a profile with this name.';
return '';}
// The page is loaded again after a change; its address says where the focus goes then.
function note(q){try{history.replaceState(null,'','?'+q);sessionStorage.setItem('hy_profiles',location.search);}catch(_){}}
function noteRow(r,what){note('at='+encodeURIComponent(r.dataset.id)+'&do='+what+'&row='+rows().indexOf(r));}
function again(ms){setTimeout(function(){location.reload();},ms);}
function updateCreate(){say(document.getElementById('p-new-err'),'');document.getElementById('p-create').disabled=!trim(field().value);}
function createProfile(){var name=trim(field().value),e=problem(name,null);
if(e){say(document.getElementById('p-new-err'),e);field().focus();return false;}
document.getElementById('p-create').disabled=true;note('new='+encodeURIComponent(name));
livepost('profile-create:'+JSON.stringify({id:'',name:name}));again(400);return false;}
function openProfile(b){var r=rowOf(b);noteRow(r,'open');
livepost('profile-open:'+JSON.stringify({id:r.dataset.id,name:r.dataset.name}));again(1500);}
function editing(r,on){r.querySelector('.p-edit').hidden=!on;r.querySelector('.p-head').hidden=on;r.querySelector('.row-ctl').hidden=on;
var d=r.querySelector('.row-desc');if(d)d.hidden=on;}
function editName(b){var r=rowOf(b),f=r.querySelector('.p-edit'),i=f.querySelector('input');
editing(r,true);say(f.querySelector('.p-err'),'');i.value=r.dataset.name;i.focus();i.select();}
function cancelName(e){var r=rowOf(e);editing(r,false);r.querySelector('.p-ren').focus();}
function saveName(f){var r=rowOf(f),i=f.querySelector('input'),to=trim(i.value);
if(to===r.dataset.name){cancelName(f);return false;}
var e=problem(to,r);if(e){say(f.querySelector('.p-err'),e);i.focus();return false;}
noteRow(r,'ren');livepost('profile-rename:'+JSON.stringify({id:r.dataset.id,name:to}));again(400);return false;}
function asking(r,on){r.classList.toggle('asking',on);r.querySelector('.confirm').classList.toggle('show',on);r.querySelector('.p-del').hidden=on;}
function askDelete(b){var r=rowOf(b);asking(r,true);r.querySelector('.p-no').focus();}
function cancelDelete(e){var r=rowOf(e);asking(r,false);r.querySelector('.p-del').focus();}
function confirmDelete(b){var r=rowOf(b),d=r.querySelector('.p-del');asking(r,false);d.disabled=true;d.textContent='Deleting\u2026';
noteRow(r,'del');livepost('profile-delete:'+JSON.stringify({id:r.dataset.id,name:r.dataset.name}));again(800);}
// A window of another profile may close while this page is shown. It is drawn again then, unless something is being
// typed or asked here: when it gets the focus, and where the browser watches the profiles (__profilesHeld).
var born=Date.now();
function held(){return rows().filter(function(r){return r.dataset.held;}).map(function(r){return r.dataset.id;}).join(',');}
function idle(){return !trim(field().value)&&rows().every(function(r){var f=r.querySelector('.p-edit');
return !r.classList.contains('asking')&&(!f||f.hidden);});}
function draw(){if(!document.hidden&&idle())location.reload();}
// Not right after loading (no loop), and a moment later: the click that brought the focus comes first.
function back(){if(held()&&Date.now()-born>1000)setTimeout(draw,300);}
window.addEventListener('focus',back);
document.addEventListener('visibilitychange',back);
window.__profilesHeld=function(now){if(now!==held())draw();};
document.addEventListener('DOMContentLoaded',function(){var q;
try{q=new URLSearchParams(location.search||window.__pageQuery||'');}catch(_){return;}
var made=q.get('new'),at=q.get('at'),what=q.get('do'),f=field();
// Only what this page noted itself before loading again: an address from elsewhere fills and focuses nothing.
var own=false;try{own=sessionStorage.getItem('hy_profiles')===location.search;sessionStorage.removeItem('hy_profiles');}catch(_){}
if(!own){made=null;at=null;}
if(location.search){try{history.replaceState(null,'',location.pathname||'/');}catch(_){}}
function focus(r,cls){var b=r&&(r.querySelector('.'+cls)||r.querySelector('button'));if(b)b.focus();return !!b;}
if(made!==null){var n=rows().find(function(x){return x.dataset.name===made;});
if(n)focus(n,'p-open');else{f.value=made;updateCreate();f.focus();}}
else if(at!==null){var r=rows().find(function(x){return x.dataset.id===at;});
if(!r&&what==='del')r=rows()[Math.min(+q.get('row')||0,rows().length-1)];  // deleted: the row in its place
if(!focus(r,what==='ren'?'p-ren':what==='del'?'p-del':'p-open'))f.focus();}
else if(rows().length<2)f.focus();});
)JS";
}

// A row that offers no Delete only because another window has the profile open.
inline bool held_elsewhere(const profiles::Profile& p) { return p.id != profiles::kMainId && !p.active && p.in_use; }

// The ids of those rows, as the page's own held() words them.
inline std::string held_ids(const std::vector<profiles::Profile>& list) {
    std::string out;
    for (const auto& p : list)
        if (held_elsewhere(p)) out += (out.empty() ? "" : ",") + p.id;
    return out;
}

inline std::string row_html(const profiles::Profile& p) {
    const bool main = p.id == profiles::kMainId;
    const std::string name = extra_html_escape(p.name);
    const char* why = main        ? "Your first profile. It cannot be deleted."
                      : p.active ? "Close this window to delete this profile from another one."
                      : p.in_use ? "Open in another window. Close it to delete this profile."
                                 : "";
    std::ostringstream r;
    r << "<div class=\"row p-row\" data-profile data-id=\"" << extra_html_escape(p.id) << "\" data-name=\"" << name << "\""
      << (held_elsewhere(p) ? " data-held=\"1\"" : "") << ">"
      << "<div><div class=\"p-head\"><strong class=\"row-title\"" << (main && p.name == profiles::kMainName ? "" : " translate=\"no\"") << ">" << name << "</strong>"
      << (p.active ? "<span class=\"badge badge-acc\">This window</span>" : "") << "</div>";
    if (*why) r << "<span class=\"row-desc\">" << why << "</span>";
    if (!main)
        r << "<form class=\"p-edit\" onsubmit=\"return saveName(this)\" "
             "onkeydown=\"if(event.key==='Escape'){event.preventDefault();cancelName(this);}\" hidden>"
             "<input type=\"text\" maxlength=\"200\" autocomplete=\"off\" aria-label=\"New name for " << name
          << "\" oninput=\"say(this.form.querySelector('.p-err'),'')\">"
             "<button type=\"submit\" class=\"btn btn-sm btn-primary\">Save</button>"
             "<button type=\"button\" class=\"btn btn-sm btn-ghost\" onclick=\"cancelName(this)\">Cancel</button>"
             "<p class=\"p-err\" role=\"alert\" hidden></p></form>";
    r << "</div><div class=\"row-ctl\">";
    if (!p.active)
        r << "<button type=\"button\" class=\"btn btn-sm p-open\" aria-label=\"Open profile " << name
          << "\" onclick=\"openProfile(this)\">Open</button>";
    if (!main)
        r << "<button type=\"button\" class=\"btn btn-sm btn-ghost p-ren\" aria-label=\"Rename profile " << name
          << "\" onclick=\"editName(this)\">Rename</button>";
    if (!*why)
        r << "<button type=\"button\" class=\"btn btn-sm btn-del p-del\" aria-label=\"Delete profile " << name
          << "\" onclick=\"askDelete(this)\">Delete</button>"
          << "<span class=\"confirm\" role=\"group\" aria-label=\"Delete profile " << name
          << "\" onkeydown=\"if(event.key==='Escape'){event.preventDefault();cancelDelete(this);}\"><span>Delete " << name
          << " with all its bookmarks, history and passwords? This cannot be undone.</span>"
          << "<button type=\"button\" class=\"btn btn-sm btn-del\" onclick=\"confirmDelete(this)\">Delete</button>"
          << "<button type=\"button\" class=\"btn btn-sm p-no\" onclick=\"cancelDelete(this)\">Cancel</button></span>";
    r << "</div></div>";
    return r.str();
}

inline std::string page_html(const UserConfig& cfg, const std::vector<profiles::Profile>& list) {
    const bool full = list.size() >= profiles::kMaxProfiles;
    std::ostringstream body;
    body << "<style>.p-head{display:flex;gap:8px;align-items:center;flex-wrap:wrap}"
            ".p-row .row-title,.p-row .confirm span{min-width:0;overflow-wrap:anywhere}"
            ".p-row.asking{flex-wrap:wrap}.p-row.asking>.row-ctl{flex:1 1 100%}"
            ".p-edit{display:flex;flex-wrap:wrap;gap:8px;align-items:center}.p-edit input{flex:1 1 200px;width:auto}"
            ".p-err{flex:0 0 100%;margin:0;font-size:13px;color:var(--danger)}"
            "#p-form{margin:8px 0 0}#p-new{flex:1;min-width:0}"
            "@media(max-width:640px){.p-row{flex-wrap:wrap}}</style>"
         << "<section class=\"card\"><label class=\"row-title\" for=\"p-new\">New profile</label>"
            "<form class=\"searchrow\" id=\"p-form\" onsubmit=\"return createProfile()\">"
            "<input id=\"p-new\" class=\"input\" type=\"text\" maxlength=\"200\" autocomplete=\"off\" placeholder=\"Name, for example Work\" "
            "aria-describedby=\"p-new-err\" oninput=\"updateCreate()\"" << (full ? " disabled" : "") << ">"
            "<button type=\"submit\" class=\"btn btn-primary\" id=\"p-create\" style=\"flex:none\" disabled>Create</button></form>"
            "<p class=\"p-err\" id=\"p-new-err\" role=\"alert\" hidden></p>";
    if (full) body << "<p class=\"muted\">You have 20 profiles. Delete one to add another.</p>";
    body << "</section><section class=\"card\"><h2>Your profiles</h2>";
    for (const auto& p : list) body << row_html(p);
    body << "</section><p class=\"muted\">Profiles keep things apart. They do not protect against other people who use this "
            "computer account.</p>";
    return tools_pages_detail::page("Profiles", "Each profile has its own bookmarks, history, passwords and sign-ins.", "",
                                    body.str(), script(), "Profiles", &cfg, false, false);
}

inline std::string page_html(const UserConfig& cfg) { return page_html(cfg, profiles::list(profiles::base_root())); }

}  // namespace profiles_page
}  // namespace horeyeus

#include "tools_pages.hpp"
