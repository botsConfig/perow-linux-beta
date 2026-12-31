#pragma once
// PEROW "save the password?" after a sign-in: when to ask, which of the sent fields is the password, what to ask and
// the sites never to ask about. Pure logic, no browser calls. Nothing here logs or keeps a password.
// The answer of scan_script() holds what was typed: treat it like the password itself (no log, no error text, wipe it).

#include "save_login_api.hpp"
#include "navigation.hpp"
#include "passkeys.hpp"

#include <algorithm>
#include <sstream>

namespace horeyeus::save_login {

// ==================== LIMITS ====================
inline constexpr size_t kMaxUserBytes = 256;
inline constexpr size_t kMaxPasswordBytes = 1024;
inline constexpr size_t kMaxScanBytes = 1024 * 1024;  // 20 forms of 5 cut values, all escaped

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

inline std::vector<std::string> never_sites(const UserConfig& cfg) {
    std::vector<std::string> out;
    std::istringstream in(UserConfig::sanitize_password_never_sites(cfg.password_never_sites));
    std::string host;
    while (std::getline(in, host, ',')) out.push_back(host);
    return out;
}

inline bool may_ask(const UserConfig& cfg, const std::string& uri, bool isolated, bool tor, bool udp) {
    if (!cfg.password_manager_enabled || isolated || tor || udp) return false;
    std::string scheme;
    const std::string host = host_of(uri, &scheme);
    if (host.empty()) return false;
    if (scheme != "https" && host != "127.0.0.1" && host != "localhost") return false;
    const auto never = never_sites(cfg);
    return std::find(never.begin(), never.end(), host) == never.end();
}

// ==================== WHICH FIELD IS THE PASSWORD ====================
// Run in the script world "horeyeus_vault" of the main frame before the form is sent. For every form with a password field
// it gives the names ("p") and present values ("pv") of those fields, and of the text field before the first one ("u",
// "uv"). At most 20 forms of 5 fields; a value is cut after 1025 characters, which is over every limit here.
inline std::string scan_script() {
    return "(function(){var all=document.querySelectorAll('input'),forms=[],out=[];"
           "for(var i=0;i<all.length&&i<1000;i++){var e=all[i],f=e.form;if(!f)continue;"
           "if(/one-time-code/i.test(e.getAttribute('autocomplete')||''))continue;"
           "var k=forms.indexOf(f);if(k<0){k=forms.push(f)-1;out.push({p:[],pv:[]});}"
           "var o=out[k],t=e.type,n=e.getAttribute('name')||'';"
           "if(t==='password'){if(o.p.length<4){o.p.push(n);o.pv.push(String(e.value).slice(0,1025));}}"
           "else if(!o.p.length&&/^(text|email|tel|url|number)$/.test(t)){o.u=n;o.uv=String(e.value).slice(0,1025);}}"
           "return JSON.stringify(out.filter(function(o){return o.p.length;}).slice(0,20));})()";
}

// Overwrites every string of a parsed scan.
inline void wipe_scan(passkeys::Json& j) {
    passkeys::secure_wipe(j.string);
    for (auto& item : j.items) wipe_scan(item);
    for (auto& member : j.members) wipe_scan(member.second);
}

// `fields` are the text fields of the form being sent, in page order; `scan_json` is the answer of scan_script().
// False (`out` untouched) when there is nothing to offer.
// The signal does not say which frame sends the form, and `uri` is that of the main frame. So an offer needs the sent
// values to be in the main frame, byte for byte: a form in a frame of another site is never offered under this host.
inline bool pick(const std::string& uri, const Fields& fields, const std::string& scan_json, Login& out) {
    const std::string host = host_of(uri);
    if (host.empty() || scan_json.size() > kMaxScanBytes) return false;
    passkeys::Json scan;
    struct Wipe { passkeys::Json& j; ~Wipe() { wipe_scan(j); } } wipe{scan};
    if (!passkeys::json_parse(scan_json, scan, 4) || !scan.is_array()) return false;
    const size_t none = fields.size();
    const auto find_from = [&](const std::string& name, size_t from) {
        while (from < none && fields[from].first != name) ++from;
        return from;
    };
    // The scan covers every form of the page: the sent one is a form whose names and values are all among the fields, with
    // the most password fields, then one with a user name.
    std::vector<size_t> best;
    size_t best_user = none;
    for (const passkeys::Json& form : scan.items) {
        const passkeys::Json* p = form.find("p");
        const passkeys::Json* u = form.find("u");
        const passkeys::Json* pv = form.find("pv");
        const passkeys::Json* uv = form.find("uv");
        if (!p || !p->is_array() || p->items.empty() || p->items.size() > 3) continue;
        if (!pv || !pv->is_array() || pv->items.size() != p->items.size()) continue;
        const bool has_user = u && u->is_string();
        if (has_user && (!uv || !uv->is_string())) continue;
        size_t from = 0;
        if (has_user) {
            from = find_from(u->string, 0);
            if (from == none) continue;
            ++from;
        }
        std::vector<size_t> at;
        for (size_t n = 0; n < p->items.size(); ++n) {
            const passkeys::Json &name = p->items[n], &value = pv->items[n];
            const size_t i = name.is_string() ? find_from(name.string, from) : none;
            if (i == none || !value.is_string() || fields[i].second != value.string) break;
            at.push_back(i);
            from = i + 1;
        }
        if (at.size() != p->items.size()) continue;
        size_t user = none;
        if (has_user)
            for (size_t i = 0; i < at.front(); ++i)
                if (fields[i].first == u->string) user = i;
        if (has_user && (user == none || fields[user].second != uv->string)) continue;
        if (at.size() > best.size() || (at.size() == best.size() && best_user == none && user != none)) {
            best = at;
            best_user = user;
        }
    }
    if (best.empty()) return false;
    // One field: that one. New password and repeat (maybe after the old one): the value that occurs twice.
    size_t chosen = best.size() == 1 ? best[0] : none;
    for (size_t a = 0; a < best.size() && chosen == none; ++a)
        for (size_t b = a + 1; b < best.size(); ++b)
            if (fields[best[a]].second == fields[best[b]].second) chosen = best[a];
    if (chosen == none) return false;
    const std::string& password = fields[chosen].second;
    if (password.empty() || password.size() > kMaxPasswordBytes) return false;
    if (best_user != none && fields[best_user].second.size() > kMaxUserBytes) return false;
    out.host = host;
    out.user = best_user != none ? fields[best_user].second : std::string();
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
    std::string user = login.user;
    for (char& c : user)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) c = ' ';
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
