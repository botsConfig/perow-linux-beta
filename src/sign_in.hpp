#pragma once
// Sign in with one click: when the list of saved logins is shown, what its rows say and the script that notices a
// sign-in field. Pure logic, no browser calls. Nothing here sees a password.

#include "passkeys.hpp"
#include "sign_in_api.hpp"

#include <cstdint>
#include <utility>
#include <vector>

namespace horeyeus::sign_in {

inline constexpr const char* kWorld = "horeyeus_sign_in";  // the script world of the watcher
inline constexpr const char* kHandler = "perowSignIn";     // its only way out
inline constexpr size_t kRowsShown = 6;                    // more logins than this scroll
inline constexpr size_t kNameChars = 512;

// Enter, ISO_Enter, KP_Enter, Space and KP_Space: the keys that press a button.
inline constexpr unsigned kPressKeys[] = {0xff0d, 0xfe34, 0xff8d, 0x20, 0xff80};
inline constexpr std::uint32_t kLostReleaseMs = 2000;  // longer than any wait between the repeats of a held key

// These keys as the keyboard has them, fed with every press and release of the program. A row is chosen only by a key
// that went down in front of it: one held since before the list opened only repeats, and a repeat is no new press.
class PressKeys {
public:
    static bool one_of(unsigned keyval) { return index(keyval) >= 0; }
    // GTK gives every repeat of a held key the time of its first press.
    void press(unsigned keyval, std::uint32_t time) {
        const int i = index(keyval);
        if (i < 0) return;
        Key& k = keys_[i];
        if (k.down) {  // a repeat; unless so much later that the release must have gone to another window
            k.repeated = time - k.last <= kLostReleaseMs;
        } else {
            if (k.seen && time == k.last) return;  // a released press once more: a page hands back what it did not use
            k.down = k.seen = true;
            k.repeated = false;
        }
        k.last = time;
    }
    void release(unsigned keyval) {
        const int i = index(keyval);
        if (i >= 0) keys_[i].down = false;
    }
    // The press now on the way is the one that put the key down.
    bool fresh(unsigned keyval) const {
        const int i = index(keyval);
        return i >= 0 && keys_[i].down && !keys_[i].repeated;
    }

private:
    struct Key {
        bool down = false, seen = false, repeated = false;
        std::uint32_t last = 0;
    };
    static int index(unsigned keyval) {
        for (int i = 0; i < 5; ++i)
            if (kPressKeys[i] == keyval) return i;
        return -1;
    }
    Key keys_[5];
};

// The only things a page may say. Anything else is not listened to.
inline bool page_word(const std::string& word) { return word == "field" || word == "seen"; }

// A user script of the main frame in a world of its own: the page's scripts can neither see nor call it. It sends one of
// the two words and nothing else, never a value, a name or an address.
//   "field"  a password field, or the text field before one in the same form, got the focus after a click or a Tab
//   "seen"   a visible password field is there (looked up after loading and after changes, at most once per second)
inline std::string watch_script() {
    return "(function(){if(!/^https?:$/.test(location.protocol))return;"
           "var post=function(w){try{window.webkit.messageHandlers.perowSignIn.postMessage(w);}catch(e){}};"
           "var acted=-10000,sent=false,timer=0,last=-1000,obs=null;"
           "function visible(e){if(e.disabled)return false;var r=e.getBoundingClientRect();if(r.width<2||r.height<2)return false;"
           "var s=getComputedStyle(e);return s.visibility!=='hidden'&&s.opacity!=='0';}"
           "function wanted(t){if(!t||t.tagName!=='INPUT')return false;if(t.type==='password')return true;"
           "if(!/^(text|email|tel|url|number)$/.test(t.type)||!t.form)return false;"
           "var all=t.form.elements,before=null;for(var i=0;i<all.length&&i<200;i++){var e=all[i];if(e.tagName!=='INPUT')continue;"
           "if(e.type==='password'){if(visible(e)){if(before===t)return true;before=null;}}"
           "else if(/^(text|email|tel|url|number)$/.test(e.type)&&visible(e))before=e;}return false;}"
           "addEventListener('mousedown',function(e){if(e.isTrusted)acted=performance.now();},true);"
           "addEventListener('keydown',function(e){if(e.isTrusted&&e.key==='Tab')acted=performance.now();},true);"
           "function field(e){if(e.isTrusted&&performance.now()-acted<1000&&wanted(e.composedPath()[0]))post('field');}"
           "addEventListener('focusin',field,true);addEventListener('click',field,true);"
           "function look(){timer=0;if(sent)return;last=performance.now();"
           "var all=document.querySelectorAll('input[type=password]');for(var i=0;i<all.length&&i<50;i++)"
           "if(visible(all[i])){sent=true;if(obs)obs.disconnect();obs=null;post('seen');return;}}"
           "function plan(){if(!sent&&!timer)timer=setTimeout(look,Math.max(0,1000-(performance.now()-last)));}"
           "function watch(){if(!obs){obs=new MutationObserver(plan);obs.observe(document,{subtree:true,childList:true,"
           "attributes:true,attributeFilter:['type','style','class','hidden','disabled']});}plan();}"
           "if(document.readyState==='loading')addEventListener('DOMContentLoaded',watch);else watch();"
           "addEventListener('load',plan);"
           "addEventListener('pageshow',function(e){if(e.persisted){sent=false;watch();}});})()";
}

// `state.word` "" is the key button or the shortcut: it always answers. A word of the page opens something by itself
// only once per page, the locked list once per start (the caller keeps both), and otherwise leaves the dot.
inline Show decide(const State& state) {
    if (state.word.empty()) return !state.vault ? Show::SetUp : state.unlocked ? Show::List : Show::Unlock;
    if (!page_word(state.word) || !state.vault || !state.https) return Show::Nothing;
    if (state.unlocked && state.logins <= 0) return Show::Nothing;
    if (state.word == "field" && state.may_ask && !state.full_screen && !state.shown_here) {
        if (state.unlocked) return Show::List;
        if (!state.unlock_offered) return Show::Unlock;
    }
    return Show::Dot;
}

// One login of the list. `name` is plain text for a label, never markup; "" = the login has no user name.
struct Row {
    std::string id, name;
};
// `logins` holds id and user name. A name is one line without control or direction characters.
inline std::vector<Row> rows(const std::vector<std::pair<std::string, std::string>>& logins) {
    std::vector<Row> out;
    out.reserve(logins.size());
    for (const auto& login : logins)
        out.push_back(Row{login.first, passkeys::sanitize_display_text(login.second, kNameChars)});
    return out;
}

inline std::string title_for(const std::string& host) { return "Sign in on " + (host.empty() ? std::string("this site") : host); }
inline std::string nothing_for(const std::string& host) {
    return "No saved password for " + (host.empty() ? std::string("this site") : host) + ".";
}

}  // namespace horeyeus::sign_in
