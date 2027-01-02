#pragma once
// What the built-in pages show for the ad blocker (by roman a. s. arco): the question of the walkthrough and of the
// start page card, the rows in Settings and the line in About. Pure: texts and markup; the state comes from
// ad_lists.hpp. Every page with a status defines window.adblockStatus(view), which the browser calls on each change.

#include "ad_lists.hpp"
#include "config.hpp"
#include "gtk_icons.hpp"
#include "page_art.hpp"
#include "page_style.hpp"

#include <string>

namespace horeyeus::ad_lists_page {

inline const char* const kCredit = "Block lists by the EasyList authors (https://easylist.to/)";

inline std::string esc(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else if (c == '\'') out += "&#39;";
        else out += c;
    }
    return out;
}

// German gets a third list (EasyList Germany), and the question says so.
inline std::string explain(const std::string& language) {
    return std::string(language == "de" ? ad_lists::kExplain3 : ad_lists::kExplain2);
}

// The link is one text, so that the dictionaries translate the whole sentence.
inline std::string credit_link() {
    return std::string("<a href=\"https://easylist.to/\" target=\"_blank\" rel=\"noopener\">") + kCredit + "</a>";
}

inline std::string warning_icon() {
    const gtk_icons::IconDef* def = gtk_icons::find("warning");
    if (!def) return std::string();
    return std::string("<svg class=\"ni\" viewBox=\"0 0 24 24\" width=\"16\" height=\"16\" fill=\"none\" stroke=\"currentColor\" "
                       "stroke-width=\"1.75\" stroke-linecap=\"round\" stroke-linejoin=\"round\" aria-hidden=\"true\"><path d=\"") +
           def->d + "\"/></svg>";
}

inline bool is_error(const std::string& state) { return state == "offline" || state == "refused" || state == "own_missing"; }

// ---- walkthrough, step "Your privacy" ----
// Nothing is chosen in advance: going on without an answer means "not answered".
inline std::string walkthrough_html(const UserConfig& cfg) {
    if (!ad_lists::should_ask(cfg)) return std::string();
    return "<fieldset class=\"choices\"><legend style=\"font-size:16px;font-weight:600\">" + std::string(ad_lists::kQuestion) +
           "</legend><p class=\"muted\" style=\"font-size:13px;margin:4px 0\">" + explain(cfg.ui_language) + "</p>"
           "<label class=\"choice\"><input type=\"radio\" name=\"adblock\" value=\"1\"><span><b>" + std::string(ad_lists::kYes) +
           "</b><small>You can change it any time in Settings.</small></span></label>"
           "<label class=\"choice\"><input type=\"radio\" name=\"adblock\" value=\"0\"><span><b>" + std::string(ad_lists::kNo) +
           "</b><small>Nothing is downloaded.</small></span></label></fieldset>";
}

// ---- card on the start page, for people who update ----
inline std::string home_card_html(const UserConfig& cfg) {
    if (!ad_lists::should_ask(cfg)) return std::string();
    std::string out =
        "<details class=\"card\" id=\"home-adblock\" open><summary>" + std::string(ad_lists::kQuestion) +
        "<button type=\"button\" class=\"btn btn-ghost btn-sm\" data-ab=\"close\" aria-label=\"Close\" title=\"Close\" "
        "style=\"float:right;font-size:18px;line-height:1\">&times;</button></summary>"
        "<div class=\"row\"><span class=\"row-ico\" aria-hidden=\"true\">" + art::icon("blocked") +
        "</span><div class=\"grow\"><span class=\"row-desc\">" + explain(cfg.ui_language) + "</span></div></div>"
        "<div class=\"row\" id=\"ab-ask\" style=\"justify-content:flex-end;gap:8px;flex-wrap:wrap\"><button type=\"button\" class=\"btn btn-primary\" data-ab=\"yes\">" +
        std::string(ad_lists::kYes) + "</button><button type=\"button\" class=\"btn\" data-ab=\"no\">" + std::string(ad_lists::kNo) +
        "</button></div>"
        "<div class=\"row\" id=\"ab-after\" style=\"display:none\"><div class=\"grow\" role=\"status\">"
        "<span id=\"ab-warn\" style=\"color:var(--danger)\" hidden>" + warning_icon() + " </span>"
        "<span id=\"ab-text\">Getting the lists\xE2\x80\xA6</span> "
        "<span id=\"ab-more\" hidden>Pages that are open now follow when you load them again.</span></div>"
        "<div class=\"row-ctl\"><button type=\"button\" class=\"btn\" id=\"ab-retry\" data-ab=\"retry\" hidden>Try again</button>"
        "<button type=\"button\" class=\"btn btn-primary\" id=\"ab-done\" data-ab=\"done\" hidden>Done</button></div></div>";
    out += R"JS(<script>(function(){
const AB_RENEW='adblock-renew';// built here: the name has a dash
const card=document.getElementById('home-adblock'),$=id=>document.getElementById(id);let yes=false;
window.adblockStatus=function(v){if(!yes)return;const err=v.state==='offline'||v.state==='refused';
 $('ab-text').textContent=v.text;$('ab-warn').hidden=!err;$('ab-text').style.color=err?'var(--danger)':'';
 $('ab-more').hidden=v.state!=='ready';$('ab-retry').hidden=!v.retry;$('ab-done').hidden=!(v.state==='ready'||err);};
card.addEventListener('click',e=>{const b=e.target.closest?e.target.closest('[data-ab]'):null;if(!b)return;e.preventDefault();
 const a=b.dataset.ab;
 if(a==='yes'){yes=true;$('ab-ask').style.display='none';card.querySelector('[data-ab=close]').hidden=true;$('ab-after').style.display='';post('cfg_adblock_auto:1');}
 else if(a==='no'||a==='close'){post('cfg_adblock_auto:0');card.remove();}
 else if(a==='retry'){b.hidden=true;post(AB_RENEW);}
 else if(a==='done')card.remove();});
})();</script>)JS";
    return out + "</details>";
}

// ---- Settings > Privacy and security ----
inline std::string row(const std::string& keywords, const std::string& title, const std::string& body, const std::string& ctl) {
    return "<div class=\"row\" data-keywords=\"" + keywords + "\"><div><span class=\"row-title\">" + title + "</span>" + body +
           "</div><div class=\"row-ctl\">" + ctl + "</div></div>";
}

inline std::string line(const char* id, const std::string& text) {
    return std::string("<span class=\"row-desc\" id=\"") + id + "\"" + (text.empty() ? " hidden" : "") + ">" + esc(text) + "</span>";
}

// `toggle` is the switch (settings_switch of cfg_adblock); `stored` says that list files are on this computer.
inline std::string settings_html(const UserConfig& cfg, const ad_lists::View& v, bool stored, const std::string& toggle) {
    const ad_lists::Mode mode = ad_lists::mode(cfg);
    const bool error = is_error(v.state), lists = v.state == "loading" || v.state == "ready" || v.state == "offline" || v.state == "refused";
    const bool own_in_use = mode == ad_lists::Mode::Own || mode == ad_lists::Mode::OwnMissing;
    const bool loading = v.state == "loading";
    const std::string words = "ads trackers filter list easylist adblock block ublock";

    std::string out = "<style>#ab-ask{display:none;gap:8px;align-items:center;flex-wrap:wrap}#ab-ask.show{display:flex}</style>";
    out += "<div id=\"cfg-adblock\" data-stored=\"" + std::string(stored ? "1" : "0") + "\">";
    out += row(words, "Block ads and trackers",
               "<span class=\"row-desc\" role=\"status\"><span id=\"ab-warn\" style=\"color:var(--danger)\"" + std::string(error ? "" : " hidden") +
                   ">" + warning_icon() + " </span><span id=\"ab-text\"" + (error ? " style=\"color:var(--danger)\"" : "") + ">" + esc(v.text) +
                   "</span></span>",
               "<button type=\"button\" class=\"btn btn-sm\" id=\"ab-retry\" data-ab=\"renew\"" + std::string(v.retry ? "" : " hidden") +
                   ">Try again</button>" + toggle);
    out += "<div class=\"confirm\" id=\"ab-ask\" role=\"group\" aria-labelledby=\"ab-q\"><span><strong id=\"ab-q\">Delete the lists too?</strong> "
           "<span class=\"muted\">They take 4 MB and can be loaded again.</span></span>"
           "<button type=\"button\" class=\"btn btn-sm btn-del\" data-ab=\"delete\">Delete the lists</button>"
           "<button type=\"button\" class=\"btn btn-sm btn-primary\" data-ab=\"keep\">Keep them</button></div></div>";

    out += "<div id=\"ab-lists\" data-optional" + std::string(lists ? "" : " hidden") + ">";
    out += row(words, "Block lists",
               line("ab-names", v.lists_line) + line("ab-left", v.left_line) +
                   "<span class=\"row-desc\" style=\"font-size:13px\">" + credit_link() + "</span>",
               "<button type=\"button\" class=\"btn btn-sm\" id=\"ab-renew\" data-ab=\"renew\"" + std::string(loading ? " disabled" : "") +
                   (v.renew || loading ? "" : " hidden") + ">" + (loading ? "Renewing\xE2\x80\xA6" : "Renew now") + "</button>");
    out += "</div>";

    const std::string path = UserConfig::valid_filter_list_path(cfg.filter_list_path) ? cfg.filter_list_path : std::string();
    // While PEROW keeps the lists, saving an empty field would only switch the blocker's source off.
    out += "<details" + std::string(own_in_use ? " open" : "") + "><summary style=\"padding:12px 0;cursor:pointer\">Use your own list file instead</summary>";
    out += row(words + " path", "List file",
               "<span class=\"row-desc\">Full path of the list file, for example /home/you/easylist.txt</span>",
               "<input id=\"cfg-filter-list\" class=\"ctl-wide\" type=\"text\" spellcheck=\"false\" value=\"" + esc(path) +
                   "\" aria-label=\"List file\"><button type=\"button\" class=\"btn\"" +
                   (mode == ad_lists::Mode::Auto ? "" : " data-own=\"1\"") +
                   " onclick=\"const v=document.getElementById('cfg-filter-list').value.trim();"
                   "if(v||this.dataset.own){post('cfg_filter_list:'+v);reloadHint(true);flashSaved()}\">Save</button>");
    if (own_in_use)
        out += "<p><button type=\"button\" class=\"btn btn-sm\" data-ab=\"auto\">Use the lists that PEROW keeps up to date</button></p>";
    out += "</details>";
    out += std::string("<script>") + question_keys_js() + R"JS(
(function(){
const AB_RENEW='adblock-renew',AB_DELETE='adblock-delete';// built here: the names have a dash
const $=id=>document.getElementById(id),sw=()=>document.querySelector('[data-post=cfg_adblock]');
function flag(v){try{if(v)sessionStorage.setItem('ab_del','1');else sessionStorage.removeItem('ab_del');}catch(_){}}
function ask(on){$('ab-ask').classList.toggle('show',on);if(on)$('ab-ask').querySelector('[data-ab=keep]').focus();}
function text(id,t){const e=$(id);e.textContent=t;e.hidden=!t;}
window.adblockStatus=function(v){const err=v.state==='offline'||v.state==='refused'||v.state==='own_missing',load=v.state==='loading';
 $('ab-text').textContent=v.text;$('ab-text').style.color=err?'var(--danger)':'';$('ab-warn').hidden=!err;$('ab-retry').hidden=!v.retry;
 $('ab-lists').hidden=!(load||v.state==='ready'||v.state==='offline'||v.state==='refused');
 text('ab-names',v.lists_line);text('ab-left',v.left_line);
 const r=$('ab-renew');r.disabled=load;r.hidden=!(v.renew||load);r.textContent=load?'Renewing\u2026':'Renew now';
 if(v.state==='ready')$('cfg-adblock').dataset.stored='1';};
// The page may be loaded again after the switch, so the open question is remembered.
document.addEventListener('change',e=>{if(e.target!==sw())return;const off=!e.target.checked&&$('cfg-adblock').dataset.stored==='1';flag(off);ask(off);});
document.addEventListener('click',e=>{const b=e.target.closest?e.target.closest('[data-ab]'):null;if(!b)return;const a=b.dataset.ab;
 if(a==='renew'){if(b.id==='ab-renew'){b.disabled=true;b.textContent='Renewing\u2026';}else b.hidden=true;post(AB_RENEW);}
 else if(a==='delete'||a==='keep'){if(a==='delete'){post(AB_DELETE);$('cfg-adblock').dataset.stored='0';}flag(false);ask(false);sw().focus();}
 else if(a==='auto'){b.disabled=true;post('cfg_adblock_auto:1');setTimeout(()=>location.reload(),150);}});
document.addEventListener('keydown',e=>{if(e.key==='Escape'&&$('ab-ask').classList.contains('show')){e.preventDefault();flag(false);ask(false);sw().focus();}});
window.addEventListener('load',()=>{let f=false;try{f=!!sessionStorage.getItem('ab_del');}catch(_){}
 if(f&&!sw().checked&&$('cfg-adblock').dataset.stored==='1')setTimeout(()=>ask(true),200);else flag(false);});
})();</script>)JS";
    return out;
}

// The credit in About, only while the lists that PEROW keeps are in use.
inline std::string about_html(const UserConfig& cfg) {
    if (ad_lists::mode(cfg) != ad_lists::Mode::Auto) return std::string();
    return "<p class=\"muted\">" + credit_link() + "</p>";
}

}  // namespace horeyeus::ad_lists_page
