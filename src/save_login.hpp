#pragma once
// PEROW "save the password?" after a sign-in: when to ask, which of the sent fields is the password, what to ask and
// the sites never to ask about. Pure logic, no browser calls. Nothing here logs or keeps a password.
// The answer of scan_script() holds what was typed: treat it like the password itself (no log, no error text, wipe it).

#include "save_login_api.hpp"
#include "navigation.hpp"
#include "passkeys.hpp"
#include "sign_in.hpp"

#include <algorithm>
#include <sstream>

namespace horeyeus::save_login {

// ==================== LIMITS ====================
inline constexpr size_t kMaxUserBytes = 256;
inline constexpr size_t kMaxPasswordBytes = 1024;
inline constexpr size_t kMaxScanBytes = 1024 * 1024;  // one form of 5 cut values, all escaped, with room to spare
inline constexpr int kRecentMs = 5000;  // how old a submit event or a user action may be at the scan: the time a
                                        // browser counts a click as the user's, so a slow check before sending still asks

// ==================== HOST AND PERMISSION ====================
// Host of an http(s) address, "" for anything else. Only scheme://authority is parsed: a sign-in address can be very long.
inline std::string host_of(const std::string& uri, std::string* scheme = nullptr) {
    const size_t at = uri.find("://");
    if (at == std::string::npos) return {};
    const std::string origin = uri.substr(0, uri.find_first_of("/?#", at + 3));
    if (origin.size() > 2048) return {};
    const WebAddress u = parse_web_address(origin);
    if (!u.valid) return {};
    if (scheme) *scheme = u.scheme;
    return u.host;
}

// The website of an http(s) address as logins are kept and compared: "scheme://host", with ":port" unless it is the
// scheme's standard one; "" for anything else.
inline std::string origin_of(const std::string& uri) {
    std::string scheme;
    if (host_of(uri, &scheme).empty()) return {};
    return scheme + "://" + Vault::normalize_host(uri.substr(0, uri.find_first_of("/?#", uri.find("://") + 3)));
}
// "host" or "host:port" of that website: what a login of it is stored under.
inline std::string site_of(const std::string& uri) {
    const std::string origin = origin_of(uri);
    return origin.empty() ? origin : origin.substr(origin.find("://") + 3);
}

inline std::vector<std::string> never_sites(const UserConfig& cfg) {
    std::vector<std::string> out;
    std::istringstream in(UserConfig::sanitize_password_never_sites(cfg.password_never_sites));
    std::string host;
    while (std::getline(in, host, ',')) out.push_back(host);
    return out;
}

// A listed host counts for every port of it, a listed "host:port" for that port only.
inline bool never_listed(const UserConfig& cfg, const std::string& site) {
    const auto never = never_sites(cfg);
    const auto listed = [&never](const std::string& s) { return std::find(never.begin(), never.end(), s) != never.end(); };
    return listed(site) || listed(Vault::bare_host(site));
}

inline bool may_ask(const UserConfig& cfg, const std::string& uri, bool isolated, bool tor, bool udp) {
    if (!cfg.password_manager_enabled || isolated || tor || udp) return false;
    std::string scheme;
    const std::string host = host_of(uri, &scheme);
    if (host.empty()) return false;
    if (scheme != "https" && host != "127.0.0.1" && host != "localhost") return false;
    return !never_listed(cfg, site_of(uri));
}

// ==================== WHICH FIELD IS THE PASSWORD ====================
// The engine cannot say what a sent form holds (asking it kills the browser when the form has no text field), so the page
// is asked. Both scripts run only in the script world "horeyeus_vault" of the main frame: the page's own scripts can
// neither see nor change what they remember.
// A user script at document start. It remembers the form of the last submit event and the time of the last click, or of
// Enter in a field. Events a page script made up are not believed. No value of a field is read or kept here.
inline std::string listen_script() {
    return "(function(){if(!/^https?:$/.test(location.protocol))return;"
           "var s=window.perowSignIn={form:null,sent:0,acted:0};"
           "addEventListener('submit',function(e){if(e.isTrusted){s.form=e.target;s.sent=performance.now();}},true);"
           "addEventListener('click',function(e){if(e.isTrusted)s.acted=performance.now();},true);"
           "addEventListener('keydown',function(e){var t=e.composedPath()[0];"
           "if(e.isTrusted&&e.key==='Enter'&&t&&t.tagName==='INPUT')s.acted=performance.now();},true);})()";
}

// Run before the held form is sent. Nothing is read unless a real click or Enter of the user happened in the page just
// before: a page script can send a form (requestSubmit) and would learn from the question whether its guess is a saved
// login. The form is the one of a recent submit event; without that event (form.submit()) it is the only form with a
// filled password field. One action gives one answer. For that form it gives the address of
// the page ("at"), the present values of its password fields ("p") and of the text field before the first one ("u"), and
// "" when there is no such form. A value is cut after 1025 characters, which is over every limit here.
inline std::string scan_script() {
    const std::string recent = std::to_string(kRecentMs);
    return "(function(){var s=window.perowSignIn;if(!s)return '';var now=performance.now(),"
           "recent=function(t){return typeof t==='number'&&t>0&&now-t<=" + recent + ";},"
           "sent=recent(s.sent)?s.form:null;if(!recent(s.acted))return '';"
           "var all=document.querySelectorAll('input'),forms=[],found=[];"
           "for(var i=0;i<all.length&&i<1000;i++){var e=all[i],f=e.form;if(!f)continue;"
           "if(/one-time-code/i.test(e.getAttribute('autocomplete')||''))continue;"
           "var k=forms.indexOf(f);if(k<0){k=forms.push(f)-1;found.push({p:[]});}"
           "var o=found[k],t=e.type;"
           "if(t==='password'){if(o.p.length<4)o.p.push(String(e.value).slice(0,1025));}"
           "else if(!o.p.length&&/^(text|email|tel|url|number)$/.test(t))o.u=String(e.value).slice(0,1025);}"
           "var one=null;if(sent)one=found[forms.indexOf(sent)];"
           "else{var filled=found.filter(function(o){return o.p.some(function(v){return v!=='';});});"
           "if(filled.length===1)one=filled[0];}"
           "if(!one||!one.p.length)return '';one.at=location.protocol+'//'+location.host;"
           "s.form=null;s.sent=0;s.acted=0;return JSON.stringify(one);})()";
}

// Overwrites every string of a parsed scan.
inline void wipe_scan(passkeys::Json& j) {
    passkeys::secure_wipe(j.string);
    for (auto& item : j.items) wipe_scan(item);
    for (auto& member : j.members) wipe_scan(member.second);
}

// `scan_json` is the answer of scan_script(). False (`out` untouched) when there is nothing to offer.
// The signal does not say which frame sends the form, and `uri` is that of the main frame. The values come only from the
// main frame, so a form in a frame of another site is never offered under this host; and the page they were read from has
// to have the scheme, host and port of `uri`, the tab's address now, so a page that moved on meanwhile is not either.
inline bool pick(const std::string& uri, const std::string& scan_json, Login& out) {
    const std::string here = origin_of(uri);
    if (here.empty() || scan_json.size() > kMaxScanBytes) return false;
    passkeys::Json scan;
    struct Wipe { passkeys::Json& j; ~Wipe() { wipe_scan(j); } } wipe{scan};
    if (!passkeys::json_parse(scan_json, scan, 4) || !scan.is_object()) return false;
    const passkeys::Json* at = scan.find("at");
    const passkeys::Json* u = scan.find("u");
    const passkeys::Json* p = scan.find("p");
    if (!at || !at->is_string() || origin_of(at->string) != here) return false;
    if (u && !u->is_string()) return false;
    if (!p || !p->is_array() || p->items.empty() || p->items.size() > 3) return false;
    for (const passkeys::Json& value : p->items)
        if (!value.is_string()) return false;
    // One field: that one. New password and repeat (maybe after the old one): the value that occurs twice.
    const passkeys::Json* chosen = p->items.size() == 1 ? &p->items[0] : nullptr;
    for (size_t a = 0; a < p->items.size() && !chosen; ++a)
        for (size_t b = a + 1; b < p->items.size(); ++b)
            if (p->items[a].string == p->items[b].string) chosen = &p->items[a];
    if (!chosen) return false;
    const std::string& password = chosen->string;
    if (password.empty() || password.size() > kMaxPasswordBytes) return false;
    if (u && u->string.size() > kMaxUserBytes) return false;
    out.host = here.substr(here.find("://") + 3);
    out.user = u ? u->string : std::string();
    out.password = password;
    return true;
}

// ==================== WHAT TO ASK ====================
// The text of the bar is plain text: a user name from a page cannot add lines to it.
inline Offer offer_for(const Login& login, const std::vector<VaultEntry>& stored) {
    Offer offer;
    for (const VaultEntry& e : stored) {
        if (e.host != login.host) continue;
        // A form without a user name (second step of a sign-in) with a password that is already stored: known.
        if (e.password == login.password && (login.user.empty() || e.username == login.user)) return Offer{};
        if (e.username == login.user && offer.entry_id.empty()) offer.entry_id = e.id;
    }
    offer.kind = offer.entry_id.empty() ? Offer::Save : Offer::Update;
    const std::string user = passkeys::sanitize_display_text(login.user, sign_in::kNameChars);  // as in the list
    offer.text = std::string(offer.kind == Offer::Save ? "Save" : "Update") + " the password" +
                 (user.empty() ? std::string() : " for " + user) + " on " + login.host + "?";
    return offer;
}

// ==================== NEVER FOR THIS SITE ====================
inline void set_never_sites(UserConfig& cfg, const std::vector<std::string>& hosts) {
    std::string joined;
    for (const auto& h : hosts) joined += (joined.empty() ? "" : ",") + h;
    cfg.password_never_sites = joined;
}

// True when the list changed. False for a bad host, one already listed or a full list.
inline bool never_ask(UserConfig& cfg, const std::string& host) {
    const std::string h = UserConfig::sanitize_password_never_sites(host);
    if (h.empty() || h.find(',') != std::string::npos) return false;
    auto hosts = never_sites(cfg);
    if (hosts.size() >= UserConfig::kMaxPasswordNeverSites || std::find(hosts.begin(), hosts.end(), h) != hosts.end()) return false;
    hosts.push_back(h);
    set_never_sites(cfg, hosts);
    return true;
}

// True when the host was listed.
inline bool ask_again(UserConfig& cfg, const std::string& host) {
    auto hosts = never_sites(cfg);
    const auto it = std::find(hosts.begin(), hosts.end(), UserConfig::sanitize_password_never_sites(host));
    if (it == hosts.end()) return false;
    hosts.erase(it);
    set_never_sites(cfg, hosts);
    return true;
}

}  // namespace horeyeus::save_login
