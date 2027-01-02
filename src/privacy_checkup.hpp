#pragma once
// Privacy check-up (by roman a. s. arco): the card at the top of Settings > Privacy and security. One line per
// protection with its state, what it costs and at most one button. Pure: it only reads the settings (and whether the
// filter list file exists). A button changes exactly one setting through an existing page message, or jumps to the
// row in Settings where the user changes it.

#include "ad_lists.hpp"
#include "config.hpp"
#include "kept_cookies.hpp"
#include "page_art.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace horeyeus::privacy_checkup {

enum class State { On, Off, Attention };

// message: the page message the button posts ("" for none). href: selector of the control the button jumps to
// ("" for none). Both are empty, as is button, on a line that is On. All text is fixed and holds no user data.
struct CheckItem {
    std::string id;
    std::string title;
    std::string text;
    State state = State::Off;
    std::string message;
    std::string button;
    std::string href;
};

inline std::vector<CheckItem> items(const UserConfig& cfg) {
    std::vector<CheckItem> out;
    auto add = [&out](const char* id, const char* title, const char* text, State state, const char* button,
                      const char* message, const char* href) {
        CheckItem it;
        it.id = id;
        it.title = title;
        it.text = text;
        it.state = state;
        if (state != State::On) {
            it.button = button;
            it.message = message;
            it.href = href;
        }
        out.push_back(std::move(it));
    };
    auto on_off = [](bool on) { return on ? State::On : State::Off; };

    add("cookies", "Block cookies from other sites",
        "Stops many trackers, every time PEROW starts. Some embedded logins and payment boxes may stop working.",
        on_off(cfg.strict_tracker_block_on_start), "Turn on", "cfg_strict_trk:1", "");
    add("links", "Remove tracking tags from links",
        "Takes tags such as utm_source out of addresses you open. A few links may land on a different page.",
        on_off(cfg.strip_tracking_params), "Turn on", "cfg_cleantrack:1", "");
#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
#if defined(__linux__)
    {
        const ad_lists::Mode m = ad_lists::mode(cfg);
        const State s = m == ad_lists::Mode::Off ? State::Off : m == ad_lists::Mode::OwnMissing ? State::Attention : State::On;
        const char* text =
            m == ad_lists::Mode::Own ? "Uses your list file. Some sites may look different or ask you to turn it off."
            : m == ad_lists::Mode::OwnMissing ? "Switched on, but the list file was not found. Nothing is blocked."
            : m == ad_lists::Mode::Off ? "Hides ads and stops many trackers. Some sites may look different."
            : cfg.ui_language == "de" ? "Three lists from easylist.to, renewed by themselves. Some sites may look different."
                                      : "Two lists from easylist.to, renewed by themselves. Some sites may look different.";
        if (s == State::Off) add("ads", "Block ads and trackers", text, s, "Turn on", "cfg_adblock:1", "");
        else add("ads", "Block ads and trackers", text, s, "Choose a list", "", "#cfg-filter-list");
    }
#else
    {
        const State s = !cfg.adblock_enabled ? State::Off : cfg.filter_list_file_exists() ? State::On : State::Attention;
        add("ads", "Block ads and trackers with a list",
            s == State::On ? "Uses your list file. Some sites may look different or ask you to turn it off."
            : s == State::Off ? "Needs a list file that you download yourself. Some sites may look different."
                              : "Switched on, but the list file was not found. Nothing is blocked.",
            s, "Choose a list", "", "#cfg-filter-list");
    }
#endif
    add("https", "Secure connections only",
        "PEROW asks before it opens a website without a secure connection. A few old sites have none.",
        on_off(cfg.https_only), "Turn on", "cfg_https_only:1", "");
#endif
    add("popups", "Block pop-up windows",
        "Stops sites from opening extra windows. A site that needs one can be allowed on its own.",
        on_off(cfg.block_popups()), "Open setting", "", "#cfg-block-popups");
#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
    // Cookies are forgotten at closing anyway; only a saved session with cookies keeps them while the setting is off.
    const bool forgets = cfg.clear_cookies_on_exit ||
                         !kept_cookies::saved_session_has_cookies(std::filesystem::path(UserConfig::data_root_dir()) / "saved_data");
    add("exit", "Forget cookies when PEROW closes",
        forgets ? "Websites do not recognise you the next time, except those you chose under Stay signed in."
                : "You saved a session with its cookies. Websites recognise you until you switch this on.",
        on_off(forgets), "Turn on", "cfg_clear_cookies_exit:1", "");
#endif
    {
        // The same three settings that stop web_suggest_wanted() for every tab.
        const bool quiet = !cfg.web_suggestions_enabled || cfg.tor_whole_browser || cfg.search_engine == "custom";
        add("typing", "Keep what you type on this computer",
            quiet ? "Nothing is sent until you press Enter. You get no live suggestions."
                  : "What you type in the address bar is sent to your search engine for suggestions.",
            on_off(quiet), "Open setting", "", "[data-post=cfg_websug]");
    }
    add("tabs", "Forget tabs after closing",
        !cfg.restore_tabs ? "Nobody who opens PEROW later sees your tabs. You start without them."
                          : "PEROW reopens your last tabs. Anyone who opens it sees them.",
        on_off(!cfg.restore_tabs), "Stop reopening tabs", "cfg_restore_tabs:0", "");
    if (kAiCompanionAvailable) {  // Settings has no debug-log row without it
        add("logs", "Send no debug logs",
            !cfg.debug_logs_enabled
                ? "Nothing is sent after a crash. Problems may take longer to fix."
                : "Short logs with error codes go to horeyeus.com after a crash. They never hold addresses or page content.",
            cfg.debug_logs_enabled ? State::Attention : State::On, "Turn off logs", "cfg_debuglogs:0", "");
    }
    return out;
}

// "4 protections on. 3 things you can change. 1 needs attention." Parts with zero are left out.
inline std::string summary(const std::vector<CheckItem>& list) {
    int on = 0, off = 0, attention = 0;
    for (const auto& it : list) {
        if (it.state == State::On) ++on;
        else if (it.state == State::Off) ++off;
        else ++attention;
    }
    std::string out;
    auto part = [&out](int n, const char* one, const char* many) {
        if (n <= 0) return;
        if (!out.empty()) out += ' ';
        out += std::to_string(n) + (n == 1 ? one : many);
    };
    part(on, " protection on.", " protections on.");
    part(off, " thing you can change.", " things you can change.");
    part(attention, " needs attention.", " need attention.");
    return out;
}

namespace detail {

// The button posts its message itself (so the page-message scan of the tests sees every name) and then loads Settings
// again: no handler of these messages redraws the page, and the row, the summary and the switch further down must be
// right at once. chkKeep() remembers the section for that.
inline std::string button_action(const CheckItem& it) {
    if (!it.href.empty()) return "chkGoto('" + it.href + "')";
    const std::string post = "post('" + it.message + "');setTimeout(()=>location.reload(),150)";
    if (it.message == "cfg_strict_trk:1") return "this.disabled=true;chkKeep();" + post;
    if (it.message == "cfg_cleantrack:1") return "this.disabled=true;reloadHint(true);chkKeep();" + post;
    return "this.disabled=true;" + post;
}

inline std::string row_html(const CheckItem& it) {
    const char* state = it.state == State::On ? "on" : it.state == State::Off ? "off" : "attention";
    const char* pill = it.state == State::On ? "pill ok" : it.state == State::Off ? "pill" : "pill danger";
    const char* word = it.state == State::On ? "On" : it.state == State::Off ? "Off" : "Needs attention";
    std::string out = "<div class=\"row\" data-chk=\"" + it.id + "\" data-state=\"" + state +
                      "\" data-keywords=\"privacy check-up checkup safety protection\"><div><strong>" + it.title +
                      "</strong> <span class=\"" + pill + "\">" + word + "</span><span class=\"row-desc\">" + it.text + "</span></div>";
    if (!it.button.empty()) {
        out += std::string("<div class=\"row-ctl\"><button type=\"button\" class=\"btn btn-sm") +
               (it.state == State::Attention ? " btn-primary" : "") + "\" aria-label=\"" + it.button + ": " + it.title +
               "\" onclick=\"" + button_action(it) + "\">" + it.button + "</button></div>";
    }
    return out + "</div>";
}

// chkGoto uses setSection() of the Settings page and draws the same short outline as gotoHash(), on the row.
inline const char* script() {
    return R"JS(<script>
function chkKeep(){try{sessionStorage.setItem('hy_sec',JSON.stringify({s:CUR_SEC,t:Date.now()}));}catch(_){}}
function chkGoto(sel){const el=document.querySelector(sel);if(!el)return;const row=el.closest('.row'),sec=row&&row.closest('.sec');if(!sec)return;
 setSection(sec.id.slice(4));row.scrollIntoView({block:'center'});
 row.style.outline='2px solid var(--accent)';row.style.outlineOffset='4px';setTimeout(()=>{row.style.outline='';row.style.outlineOffset='';},1600);
 el.focus({preventScroll:true});}
</script>)JS";
}

// The other way round: a control that a line of the card reads was changed by hand, further down or in another section
// (the Save button of the filter list file counts too). The page is built again, with the same section, place, search
// and focused control. Linux only: the other ports show a page from a fixed text, which a reload would not renew.
inline const char* follow_script() {
#if defined(__linux__)
    return R"JS(<script>
const CHK_READ='[data-post=cfg_https_only],[data-post=cfg_strict_trk],[data-post=cfg_cleantrack],[data-post=cfg_adblock],[data-post=cfg_clear_cookies_exit],[data-post=cfg_websug],[data-post=cfg_restore_tabs],[data-post=cfg_debuglogs],#cfg-block-popups';
function chkAgain(sel){const q=document.getElementById('s-q');
 try{sessionStorage.setItem('chk_at',JSON.stringify({f:sel,q:q?q.value:'',y:window.pageYOffset||0}));}catch(_){}
 setTimeout(()=>location.reload(),150);}
document.addEventListener('change',e=>{const t=e.target;if(t&&t.matches&&t.matches(CHK_READ))chkAgain(t.id?'#'+t.id:'[data-post='+t.dataset.post+']');});
document.addEventListener('click',e=>{const b=e.target&&e.target.closest?e.target.closest('button'):null;if(b&&b.previousElementSibling&&b.previousElementSibling.id==='cfg-filter-list')chkAgain('#cfg-filter-list');});
document.addEventListener('DOMContentLoaded',()=>{try{const o=JSON.parse(sessionStorage.getItem('chk_at')||'null');sessionStorage.removeItem('chk_at');if(!o)return;
 const q=document.getElementById('s-q');if(q&&o.q){q.value=o.q;filterSettings(o.q);}
 const el=document.querySelector(o.f);if(el)el.focus({preventScroll:true});window.scrollTo(0,o.y);}catch(_){}});
</script>)JS";
#else
    return "";
#endif
}

}  // namespace detail

inline std::string card_html(const UserConfig& cfg) {
    const std::vector<CheckItem> list = items(cfg);
    std::string out =
        "<style>.chk-h{display:inline-flex;vertical-align:middle;font-size:16px;line-height:1.3}</style>"
        "<details class=\"card\" id=\"privacy-checkup\" open><summary><h2 class=\"h-ico chk-h\">" +
        art::icon("eye") + "<span>Privacy check-up</span></h2></summary><p class=\"muted\" id=\"chk-sum\">";
    // One element for each sentence of the summary, so that each is translated by itself.
    const std::string sum = summary(list);
    for (size_t at = 0, end = 0; at < sum.size(); at = end + 2) {
        end = std::min(sum.find(". ", at), sum.size() - 1);
        out += (at ? "<span> </span><span>" : "<span>") + sum.substr(at, end + 1 - at) + "</span>";
    }
    out += "</p>";
    std::string modes;
    if (cfg.tor_whole_browser) modes = "Tor is on for the whole browser.";
    if (cfg.isolate_tabs) modes += std::string(modes.empty() ? "" : " ") + "Every tab is isolated.";
    if (!modes.empty()) out += "<p class=\"muted\">" + modes + "</p>";
    for (const CheckItem& it : list) out += detail::row_html(it);
    return out + "</details>" + detail::script() + detail::follow_script();
}

}  // namespace horeyeus::privacy_checkup
