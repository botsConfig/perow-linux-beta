#pragma once
// The page perow://feeds/ (by roman a. s. arco). Pure text, no browser calls. Titles, summaries and addresses come
// from strangers: they reach the page only escaped, and the script posts them from data-* attributes.
//
// The page posts feed-add:<address>, feed-remove:<address>, feed-read:{url,id}, feed-read-all:<address or nothing>
// and feeds-refresh:auto|now. Only feed-read: is a live message. The browser answers by loading the page again:
// plainly, through window.__feedsReload() (it waits while the address field is being typed in), or, when an address
// could not be added, with result_address(), which carries the reason or the feeds to choose from.

#include "config.hpp"
#include "feeds_api.hpp"
#include "feeds_store.hpp"
#include "page_actions.hpp"  // parse_query
#include "text_util.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus {

// From builtin_extra_pages.hpp, which includes this header before its own definitions.
inline std::string slash_focus_script(const std::string& input_id);

// From tools_pages.hpp, which the browser and the tests include after that.
namespace tools_pages_detail {
inline std::string page(const std::string& title, const std::string& subtitle, const std::string& actions_html,
                        const std::string& body_html, const std::string& script, const std::string& footer_label,
                        const UserConfig* cfg, bool user_title, bool user_subtitle);
inline std::string age_text(long long now, long long then);
}

namespace feeds {

constexpr int64_t kStaleSeconds = 30 * 60;
constexpr size_t kMaxChoices = 20;

inline bool is_request(const std::string& url) {
    std::string low = url.substr(0, 14);
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return low.rfind("perow://feeds", 0) == 0 && (low.size() == 13 || low[13] == '/' || low[13] == '?' || low[13] == '#');
}

namespace page_detail {

inline std::string encode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_') {
            out.push_back(static_cast<char>(c));
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

// Only these sentences are shown from an address, with or without their full stop.
inline std::string known_error(const std::string& s) {
    static const char* all[] = {"Enter an address that starts with https:// or http://.", "This website offers no feed.",
                                "This is not a feed.", "Not reachable.", "You already have this feed.",
                                "You have 100 feeds. Remove one to add another.", "Tor is not ready. Nothing was loaded.",
                                "The feed could not be saved.", "PEROW is busy. Try again.", "Your feeds could not be read.",
                                "Type the address of a feed in your own network yourself.",
                                "Open Feeds in a normal tab to add or refresh feeds."};
    for (const char* a : all)
        if (s == a || s + "." == a) return a;
    return std::string();
}

inline bool tor_reason(const std::string& s) { return s.rfind("Tor is not ready", 0) == 0; }
// Said in the status line: nothing is wrong with the address.
inline bool tab_reason(const std::string& s) { return s.rfind("Open Feeds in a normal tab", 0) == 0; }

// "example.org": the host of an address without "www.".
inline std::string site_name(const std::string& url) {
    const size_t s = url.find("://");
    std::string host = url.substr(s == std::string::npos ? 0 : s + 3);
    host = host.substr(0, host.find_first_of("/?#"));
    const size_t at = host.rfind('@');
    if (at != std::string::npos) host.erase(0, at + 1);
    if (host.rfind("www.", 0) == 0) host.erase(0, 4);
    return host;
}

inline std::string name_of(const Feed& f) { return f.title.empty() ? site_name(f.url) : f.title; }

inline const char* style_css() {
    return ".fd-x{overflow-wrap:anywhere}"
           ".fd-add label{display:block;font-weight:500;margin-bottom:8px}"
           ".fd-add .searchrow{flex-wrap:wrap;margin:0}.fd-add .input{flex:1 1 220px;width:auto;min-width:0}"
           "#fd-error{color:var(--danger);margin:8px 0 0}#fd-status{margin:0 0 12px}"
           ".fd-filter{display:flex;flex-wrap:wrap;gap:12px;align-items:center;margin-bottom:16px}"
           ".fd-filter select{width:auto;max-width:100%;min-width:0}"
           ".fd-list .row,.fd-feeds .row,#fd-choose .row{flex-wrap:wrap}"
           ".fd-list .row-title{font-weight:400}.fd-list .fd-unread .row-title{font-weight:600}a.row-title{color:var(--fg)}"
           ".fd-list .fd-text{display:-webkit-box;-webkit-line-clamp:3;-webkit-box-orient:vertical;overflow:hidden}"
           ".fd-reason{color:var(--danger)}#fd-more,#fd-done,#fd-none-one,#fd-none-all{margin-bottom:16px}";
}

inline const char* script() {
    return R"JS(
var fdLimit=100,fdFilter='unread',fdMarked=false;
function fdEl(i){return document.getElementById(i);}
function fdAll(s){return Array.prototype.slice.call(document.querySelectorAll(s));}
function fdGet(k){try{return JSON.parse(sessionStorage.getItem(k)||'null');}catch(_){return null;}}
function fdSet(k,v){try{if(v===null)sessionStorage.removeItem(k);else sessionStorage.setItem(k,JSON.stringify(v));}catch(_){}}
function fdNow(){return Math.floor(Date.now()/1000);}
function fdFeeds(){return fdAll('.fd-feed').map(function(r){return r.dataset.url;});}
function fdShown(){return fdAll('.fd-entry').filter(function(r){return !r.hidden;});}
function fdReadAll(){var b=fdEl('fd-readall'),s=fdEl('fd-feed');if(b)b.disabled=!fdAll('.fd-unread').some(function(r){
return !s||!s.value||r.dataset.feed===s.value;});}
function fdApply(){var list=fdEl('fd-list');if(!list)return;var feed=fdEl('fd-feed').value,hit=0,scope=0;
fdAll('.fd-entry').forEach(function(r){var own=!feed||r.dataset.feed===feed;if(own)scope++;
var m=own&&(fdFilter==='all'||r.classList.contains('fd-unread')||r.dataset.kept==='1');if(m)hit++;r.hidden=!(m&&hit<=fdLimit);});
var one=!!feed||fdFeeds().length===1;
list.hidden=!hit;fdEl('fd-more').hidden=hit<=fdLimit;
fdEl('fd-none-one').hidden=!(!scope&&one);fdEl('fd-none-all').hidden=!(!scope&&!one);
fdEl('fd-done').hidden=!(scope&&!hit);
fdAll('.fd-view').forEach(function(b){b.setAttribute('aria-pressed',b.dataset.view===fdFilter?'true':'false');});fdReadAll();}
function fdView(v){fdFilter=v;fdLimit=100;fdAll('.fd-entry').forEach(function(r){delete r.dataset.kept;});fdApply();fdSave();}
function fdKey(a){if(!a||a===document.body)return '';return a.id?'#'+a.id:(a.dataset&&a.dataset.k)||'';}
function fdSave(){var q=fdEl('fd-url');if(!q)return;var s=fdEl('fd-feed'),d=fdEl('fd-yours');
fdSet('fd-state',{t:fdNow(),filter:fdFilter,feed:s?s.value:'',text:q.value,y:window.pageYOffset,k:fdKey(document.activeElement),
limit:fdLimit,open:!!(d&&d.open),marked:fdMarked});}
function fdError(t){var e=fdEl('fd-error');e.textContent=t;e.hidden=!t;fdEl('fd-url').setAttribute('aria-invalid',t?'true':'false');}
function fdBusy(on){var b=fdEl('fd-add');b.textContent=on?'Adding…':'Add';b.disabled=on||!fdEl('fd-url').value.trim();
fdAll('.fd-pick').forEach(function(p){p.disabled=on;});}
function fdAdd(address,marked){var t=address.trim();if(!t)return;var have=fdFeeds();
if(!/^https?:\/\/[^\/?#\s]\S*$/i.test(t)){fdError('Enter an address that starts with https:// or http://.');return;}
if(have.indexOf(t)>=0){fdError('You already have this feed.');return;}
if(have.length>=100){fdError('You have 100 feeds. Remove one to add another.');return;}
fdError('');fdSet('fd-adding',{n:have.length,t:fdNow(),a:t,m:marked});fdBusy(true);fdSave();
post('feed-add:'+(marked?'?':'')+t);}
function fdLoading(n){fdEl('fd-status').textContent=n===1?'Loading 1 feed…':'Loading '+n+' feeds…';
var b=fdEl('fd-refresh');if(b)b.disabled=true;}
function fdOpened(r){if(!r.classList.contains('fd-unread'))return;r.classList.remove('fd-unread');r.dataset.kept='1';
var b=r.querySelector('.fd-new');if(b)b.remove();post('feed-read:'+JSON.stringify({url:r.dataset.feed,id:r.dataset.id}));fdReadAll();}
function fdAsk(row,on){var b=row.querySelector('.fd-remove');row.querySelector('.confirm').classList.toggle('show',on);b.hidden=on;
(on?row.querySelector('.fd-no'):b).focus();}
// Remove: the page is loaded again with the focus where it is now, so it goes to the next feed first.
function fdGone(row){var all=fdAll('.fd-feed'),i=all.indexOf(row),next=all[i+1]||all[i-1];
if(next)fdAsk(next,false);else fdSet('fd-gone',fdNow());post('feed-remove:'+row.dataset.url);}
window.__feedsReload=function(){var q=fdEl('fd-url');function go(){fdSave();location.reload();}
if(q&&document.activeElement===q)q.addEventListener('blur',function(){setTimeout(go,200);},{once:true});else go();};
document.addEventListener('DOMContentLoaded',function(){var root=fdEl('fd-root'),q=fdEl('fd-url');if(!root)return;
var n=fdFeeds().length,result=root.dataset.result==='1',st=fdGet('fd-state'),sel=fdEl('fd-feed'),yours=fdEl('fd-yours');
if(st&&fdNow()-st.t<600){fdFilter=st.filter==='all'?'all':'unread';fdLimit=st.limit||100;q.value=st.text||'';fdMarked=!!st.marked;
if(sel&&fdFeeds().indexOf(st.feed)>=0)sel.value=st.feed;if(yours)yours.open=!!st.open;}else st=null;
var given=q.form.dataset.add;if(given){q.value=given;fdMarked=true;}
fdApply();fdBusy(false);
var ad=fdGet('fd-adding');
if(ad){if(result){if(given&&ad.a===given&&!ad.m)fdMarked=false;fdSet('fd-adding',null);}
else if(n>ad.n){fdSet('fd-adding',null);q.value='';fdMarked=false;fdBusy(false);}
else if(fdNow()-ad.t<30){fdBusy(true);setTimeout(function(){fdSet('fd-adding',null);fdBusy(false);},(30-fdNow()+ad.t)*1000);}
else fdSet('fd-adding',null);}
var pick=document.querySelector('.fd-pick');
if(pick){var head=fdEl('fd-choose-t');if(head)head.focus();}else if(given||(!n&&fdNow()-(fdGet('fd-gone')||0)<60))q.focus();
else if(st&&st.k){var f=st.k.charAt(0)==='#'?fdEl(st.k.slice(1)):fdAll('[data-k]').filter(function(x){return x.dataset.k===st.k;})[0];
if(f)f.focus({preventScroll:true});}
fdSet('fd-gone',null);
if(st&&!result)window.scrollTo(0,st.y||0);
if(given||result){try{history.replaceState(null,'','perow://feeds/');}catch(_){}}
// Filled from the address: Enter adds nothing until the address was changed by hand.
if(given)q.addEventListener('keydown',function(e){if(e.key==='Enter'&&q.value===given)e.preventDefault();});
var load=fdGet('fd-load');
var due=+root.dataset.due;
if(load&&(result||(load.all?+root.dataset.tried>=load.since-2:!due)||fdNow()-load.since>600)){load=null;fdSet('fd-load',null);}
if(n&&!result&&fdNow()-(fdGet('fd-auto')||0)>=10){fdSet('fd-auto',fdNow());
if(due&&!load){load={since:fdNow(),all:false};fdSet('fd-load',load);}post('feeds-refresh:auto');}
if(load&&n)fdLoading(load.all?n:due);
q.addEventListener('input',function(){fdMarked=false;fdError('');fdBusy(false);fdSave();});
q.form.addEventListener('submit',function(e){e.preventDefault();if(!fdEl('fd-add').disabled)fdAdd(q.value,fdMarked);});
document.addEventListener('focusin',fdSave);
window.addEventListener('pagehide',fdSave);
document.addEventListener('click',function(e){var t=e.target.closest('button,a,summary');if(!t)return;
if(t.classList.contains('fd-open'))fdOpened(t.closest('.fd-entry'));
else if(t.classList.contains('fd-pick'))fdAdd(t.dataset.url,true);
else if(t.classList.contains('fd-view'))fdView(t.dataset.view);
else if(t.classList.contains('fd-remove'))fdAsk(t.closest('.fd-feed'),true);
else if(t.classList.contains('fd-no'))fdAsk(t.closest('.fd-feed'),false);
else if(t.classList.contains('fd-yes'))fdGone(t.closest('.fd-feed'));
else if(t.id==='fd-showall'){fdView('all');var a=document.querySelector('.fd-view[data-view=all]');a.focus();}
else if(t.id==='fd-more'){var k=fdShown().length;fdLimit+=100;fdApply();var r=fdShown()[k];
if(r){var l=r.querySelector('.fd-open');if(l)l.focus();}fdSave();}
else if(t.id==='fd-failed'){e.preventDefault();yours.open=true;yours.scrollIntoView();yours.querySelector('summary').focus();}
else if(t.id==='fd-refresh'){fdSet('fd-load',{since:fdNow(),all:true});fdLoading(fdFeeds().length);post('feeds-refresh:now');}
else if(t.id==='fd-readall'){post('feed-read-all:'+(sel?sel.value:''));}});
document.addEventListener('auxclick',function(e){var t=e.target.closest('.fd-open');if(t&&e.button===1)fdOpened(t.closest('.fd-entry'));});
document.addEventListener('keydown',function(e){if(e.key!=='Escape'||!e.target.closest)return;var c=e.target.closest('.confirm');
if(c){e.preventDefault();fdAsk(c.closest('.fd-feed'),false);}});
if(sel)sel.addEventListener('change',function(){fdView(fdFilter);});
});
)JS";
}

struct Row {
    Saved saved;
    const Feed* feed;
};

inline void write_entry(std::ostringstream& out, const Row& r, long long now) {
    const Entry& e = r.saved.entry;
    const std::string site = site_name(e.link.empty() ? r.feed->url : e.link);
    const std::string key = escape_html(r.feed->url + " " + e.id);
    out << "<div class=\"row fd-entry" << (e.read ? "" : " fd-unread") << "\" data-feed=\"" << escape_html(r.feed->url) << "\" data-id=\""
        << escape_html(e.id) << "\"><div class=\"fd-x\">";
    const std::string title = !e.title.empty() ? e.title : e.link;
    const std::string shown = title.empty() ? std::string("No title") : escape_html(title);
    const char* no = title.empty() ? "" : " translate=\"no\"";
    if (e.link.empty())
        out << "<span class=\"row-title\"" << no << ">" << shown << "</span>";
    else
        out << "<a class=\"row-title fd-open\"" << no << " data-k=\"" << key << "\" href=\"" << escape_html(e.link)
            << "\" target=\"_blank\" rel=\"noopener noreferrer\">" << shown << "</a>";
    if (!e.text.empty()) out << "<span class=\"row-desc fd-text\" translate=\"no\">" << escape_html(e.text) << "</span>";
    out << "<span class=\"muted\"><span translate=\"no\">" << escape_html(site) << "</span>";
    const std::string age = tools_pages_detail::age_text(now, e.time);
    if (!age.empty()) out << "<span>, </span><span>" << age << "</span>";
    out << "</span></div>";
    if (!e.read) out << "<span class=\"badge badge-acc fd-new\">New</span>";
    out << "</div>";
}

}  // namespace page_detail

// The address that shows why `typed` was not added (error), or the feeds of that website to choose from.
inline std::string result_address(const std::string& typed, const std::string& error,
                                  const std::vector<std::pair<std::string, std::string>>& choices = {}) {  // address, title
    std::string out = "perow://feeds/?add=" + page_detail::encode(typed.substr(0, kMaxAddress));
    if (!error.empty()) out += "&error=" + page_detail::encode(error);
    for (size_t i = 0; i < choices.size() && i < kMaxChoices; ++i)
        out += "&choose=" + page_detail::encode(choices[i].first) + "&name=" + page_detail::encode(choices[i].second.substr(0, 600));
    return out;
}

// url: the address of the page, with ?add= (and what result_address() puts there).
inline std::string page_html(const UserConfig& cfg, const std::string& url, const std::string& data_root,
                             long long now = static_cast<long long>(std::time(nullptr))) {
    namespace pd = page_detail;
    std::string given, error;
    std::vector<std::pair<std::string, std::string>> choices;
    bool skipped = false;
    for (const auto& [key, value] : page_actions::parse_query(url.substr(0, 65536))) {
        if (key == "add") {
            given = store_detail::one_line(value, kMaxAddress);
        } else if (key == "error") {
            error = pd::known_error(value);
        } else if (key == "choose") {
            skipped = !web_address(value) || choices.size() >= kMaxChoices;
            if (!skipped) choices.emplace_back(value, std::string());
        } else if (key == "name" && !skipped && !choices.empty()) {
            choices.back().second = store_detail::one_line(value, kMaxTitle);
        }
    }

    const std::vector<Feed> list = feeds(data_root);
    std::vector<pd::Row> rows;
    int64_t tried = 0;
    bool tor = pd::tor_reason(error);
    size_t due = 0, failed = 0, unread = 0;
    for (size_t i = 0; i < list.size(); ++i) {
        const Feed& f = list[i];
        tried = i == 0 ? f.tried : (std::min)(tried, f.tried);
        if (now - f.tried >= kStaleSeconds) ++due;
        if (pd::tor_reason(f.error)) tor = true;
        else if (!f.error.empty()) ++failed;
        for (Saved& s : saved_entries(data_root, f.url)) {
            if (!s.entry.read) ++unread;
            rows.push_back({std::move(s), &f});
        }
    }
    std::stable_sort(rows.begin(), rows.end(), [](const pd::Row& a, const pd::Row& b) { return a.saved.when() > b.saved.when(); });

    std::ostringstream body;
    std::string actions;
    body << "<style>" << pd::style_css() << "</style><div id=\"fd-root\" data-tried=\"" << tried << "\" data-due=\"" << due
         << "\" data-result=\"" << (!error.empty() || !choices.empty() ? 1 : 0) << "\">";

    // ---- the form, the choice and the status line ----
    const bool field_error = !error.empty() && !pd::tor_reason(error) && !pd::tab_reason(error);
    body << "<div class=\"card fd-add\"><form id=\"fd-form\" novalidate data-add=\"" << escape_html(given) << "\">"
         << "<label for=\"fd-url\">Website or feed address</label><div class=\"searchrow\">"
         << "<input id=\"fd-url\" class=\"input\" type=\"text\" inputmode=\"url\" autocomplete=\"off\" spellcheck=\"false\" maxlength=\""
         << kMaxAddress << "\" aria-describedby=\"fd-error\"" << (field_error ? " aria-invalid=\"true\"" : "") << ">"
         << "<button type=\"submit\" class=\"btn btn-primary\" id=\"fd-add\" disabled>Add</button></div>"
         << "<p id=\"fd-error\" role=\"alert\"" << (field_error ? ">" + escape_html(error) : std::string(" hidden>")) << "</p></form></div>";
    if (!choices.empty()) {
        body << "<div class=\"card\" id=\"fd-choose\"><p id=\"fd-choose-t\" tabindex=\"-1\">"
             << (choices.size() == 1 ? std::string("This website has 1 feed. Choose one.")
                                     : "This website has " + std::to_string(choices.size()) + " feeds. Choose one.")
             << "</p>";
        for (const auto& [address, title] : choices) {
            const std::string name = escape_html(title.empty() ? address : title);
            body << "<div class=\"row\"><div class=\"fd-x\"><span class=\"row-title\" translate=\"no\">" << name
                 << "</span>";
            if (!title.empty() && title != address)  // without a title the address is the row's name, once
                body << "<span class=\"row-desc\" translate=\"no\">" << escape_html(address) << "</span>";
            body << "</div><button type=\"button\" class=\"btn btn-sm fd-pick\" data-url=\"" << escape_html(address)
                 << "\" aria-label=\"Add feed " << name << "\">Add</button></div>";
        }
        body << "</div>";
    }
    body << "<p class=\"muted\" id=\"fd-status\" role=\"status\">";
    if (pd::tab_reason(error))
        body << "Open Feeds in a normal tab to add or refresh feeds.";
    else if (tor)
        body << "Tor is not ready. Nothing was loaded.";
    else if (failed)
        body << "<a href=\"#fd-yours\" id=\"fd-failed\">"
             << (failed == 1 ? std::string("1 feed could not be loaded.") : std::to_string(failed) + " feeds could not be loaded.") << "</a>";
    body << "</p>";

    if (list.empty() && !readable(data_root)) {
        body << "<div class=\"empty\"><p class=\"empty-title\">Your feeds could not be read.</p>"
                "<p class=\"muted\">The file is still on this computer. Nothing was deleted.</p></div>";
    } else if (list.empty()) {
        body << "<div class=\"empty\"><p class=\"empty-title\">No feeds yet</p><p class=\"muted\">Add the address of a website you like. "
                "If it offers a feed, new articles appear here.</p></div>";
    } else {
        actions = "<button type=\"button\" class=\"btn\" id=\"fd-refresh\">Refresh</button>"
                  "<button type=\"button\" class=\"btn btn-ghost\" id=\"fd-readall\"" +
                  std::string(unread ? "" : " disabled") + ">Mark all as read</button>";

        // ---- filter ----
        body << "<div class=\"fd-filter\"><div class=\"segmented\" role=\"group\" aria-label=\"Show\">"
                "<button type=\"button\" class=\"fd-view\" id=\"fd-v-unread\" data-view=\"unread\" aria-pressed=\"true\">Unread</button>"
                "<button type=\"button\" class=\"fd-view\" id=\"fd-v-all\" data-view=\"all\" aria-pressed=\"false\">All</button></div>"
                "<select id=\"fd-feed\" aria-label=\"Feed\"><option value=\"\">All feeds</option>";
        for (const Feed& f : list)
            body << "<option translate=\"no\" value=\"" << escape_html(f.url) << "\">" << escape_html(pd::name_of(f)) << "</option>";
        body << "</select></div>";

        // ---- entries ----
        body << "<div class=\"card fd-list\" id=\"fd-list\">";
        for (const pd::Row& r : rows) pd::write_entry(body, r, now);
        body << "</div><button type=\"button\" class=\"btn\" id=\"fd-more\" hidden>Show 100 more</button>"
             << "<div class=\"empty\" id=\"fd-done\" hidden><p class=\"empty-title\">You are up to date.</p>"
                "<button type=\"button\" class=\"btn\" id=\"fd-showall\">Show all</button></div>"
             << "<div class=\"empty\" id=\"fd-none-one\" hidden><p class=\"muted\">This feed has no articles.</p></div>"
             << "<div class=\"empty\" id=\"fd-none-all\" hidden><p class=\"muted\">There are no articles.</p></div>";

        // ---- the feeds ----
        body << "<details class=\"card fd-feeds\" id=\"fd-yours\"><summary id=\"fd-summary\">Your feeds (" << list.size() << ")</summary>";
        for (const Feed& f : list) {
            const std::string name = escape_html(pd::name_of(f)), address = escape_html(f.url);
            body << "<div class=\"row fd-feed\" data-url=\"" << address << "\"><div class=\"fd-x\"><span class=\"row-title\" translate=\"no\">"
                 << name << "</span><span class=\"row-desc\" translate=\"no\">" << address << "</span>";
            if (!f.error.empty()) body << "<span class=\"row-desc fd-reason\">" << escape_html(f.error) << "</span>";
            body << "</div><button type=\"button\" class=\"btn btn-sm btn-del fd-remove\" data-k=\"remove " << address
                 << "\" aria-label=\"Remove feed " << name << "\">Remove</button>"
                 << "<div class=\"confirm\" role=\"group\" aria-label=\"Remove this feed and its articles from the list?\">"
                    "<span>Remove this feed and its articles from the list?</span>"
                    "<button type=\"button\" class=\"btn btn-sm btn-del fd-yes\">Remove</button>"
                    "<button type=\"button\" class=\"btn btn-sm fd-no\">Cancel</button></div></div>";
        }
        body << "</details>";
    }
    body << "</div>" << slash_focus_script("fd-url");
    return tools_pages_detail::page("Feeds", "New articles from websites you chose.", actions, body.str(), pd::script(), "Feeds",
                                    &cfg, false, false);
}

}  // namespace feeds
}  // namespace horeyeus
