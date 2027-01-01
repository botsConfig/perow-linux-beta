#pragma once
// Offer to save a password at sign-in: the login that waits for an answer, those of tabs that are not in front and how a
// login goes into the vault. Pure logic, used by every port's question bar. A password is held in memory only and wiped
// when its question ends.

#include "save_login_api.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace horeyeus::save_login_ui {

inline constexpr int64_t kLifeMs = 5 * 60 * 1000;  // a question, and the wait for the vault to be unlocked

// The login the question is about, one at a time.
struct Waiting {
    save_login::Login login;
    save_login::Offer offer;
    uint64_t number = 0;      // of the question: an old timer or a closed tab only ends its own
    int64_t until_ms = 0;     // 0 = nothing waits
    bool for_unlock = false;  // Save was chosen while the vault was locked

    // Copies (a moved short string leaves its bytes behind) and starts the five minutes.
    uint64_t hold(const save_login::Login& l, const save_login::Offer& o, int64_t now_ms) {
        clear();
        login = l;
        offer = o;
        until_ms = now_ms + kLifeMs;
        return ++number;
    }
    // Five more minutes for the unlock. The new number takes the login away from the tab and the old timer.
    uint64_t wait_for_unlock(int64_t now_ms) {
        for_unlock = true;
        until_ms = now_ms + kLifeMs;
        return ++number;
    }
    bool live(int64_t now_ms) {  // false once the time is over; the login is wiped then
        if (until_ms != 0 && now_ms >= until_ms) clear();
        return until_ms != 0;
    }
    bool empty() const { return until_ms == 0; }
    void clear() {
        Vault::wipe(login.host);
        Vault::wipe(login.user);
        Vault::wipe(login.password);
        Vault::wipe(offer.entry_id);
        Vault::wipe(offer.text);
        offer.kind = save_login::Offer::None;
        for_unlock = false;
        until_ms = 0;
    }
};

// The question a window asks and the logins of tabs that are not in front, one per tab, each for five minutes. `tab` is
// the port's own number of a tab, never 0. The login a person chose to save, while it waits for the unlock, is never
// replaced; whatever else comes meanwhile waits like that of a tab behind.
struct Questions {
    // The login's question now: Offer::None when there is nothing to ask (any more).
    using OfferNow = std::function<save_login::Offer(const save_login::Login&)>;

    Waiting asked;           // on the screen, or chosen and waiting for the unlock
    uint64_t asked_tab = 0;  // 0: it belongs to no tab any more
    std::map<uint64_t, Waiting> aside;

    // A sign-in was read from `tab`. True: it is the question now. False: it waits until its tab is in front.
    bool sign_in(uint64_t tab, const save_login::Login& login, const save_login::Offer& offer, bool in_front, int64_t now_ms) {
        expire(now_ms);
        drop_aside(tab);
        if (!in_front || asked.for_unlock) {
            aside[tab].hold(login, offer, now_ms);
            return false;
        }
        set_aside(tab);
        asked.hold(login, offer, now_ms);
        asked_tab = tab;
        return true;
    }
    // `tab` is in front now, or the screen got free. True: the login that waited for it is the question, with the time
    // that it had left.
    bool next(uint64_t tab, int64_t now_ms, const OfferNow& offer_now) {
        expire(now_ms);
        const auto it = aside.find(tab);
        if (asked.for_unlock || it == aside.end()) return false;
        const save_login::Offer offer = offer_now(it->second.login);
        if (offer.kind == save_login::Offer::None) {
            drop_aside(tab);
            return false;
        }
        const uint64_t number = asked.number;
        set_aside(tab);
        copy(asked, it->second);
        asked.number = number + 1;  // another question than the one before it
        asked.offer = offer;
        asked_tab = tab;
        drop_aside(tab);
        return true;
    }
    void wait_for_unlock(int64_t now_ms) {
        asked.wait_for_unlock(now_ms);
        asked_tab = 0;
    }
    // The question was answered or closed.
    void end() {
        asked.clear();
        asked_tab = 0;
    }
    // The tab closed or got another view: what was read in it goes, but not a login that already waits for the unlock.
    void tab_closed(uint64_t tab) {
        drop_aside(tab);
        if (tab != 0 && asked_tab == tab) end();
    }
    // Wipes what is older than its time.
    void expire(int64_t now_ms) {
        if (!asked.live(now_ms)) asked_tab = 0;
        for (auto it = aside.begin(); it != aside.end();) {
            if (it->second.live(now_ms)) ++it;
            else it = aside.erase(it);  // live() wiped it
        }
    }
    // Milliseconds until the next of them is over, -1 when nothing is held.
    int64_t due_in(int64_t now_ms) const {
        int64_t first = asked.until_ms;
        for (const auto& w : aside)
            if (first == 0 || w.second.until_ms < first) first = w.second.until_ms;
        if (first == 0) return -1;
        return first > now_ms ? first - now_ms : 0;
    }
    void clear() {
        end();
        for (auto& w : aside) w.second.clear();
        aside.clear();
    }

private:
    static void copy(Waiting& to, const Waiting& from) {
        to.clear();  // wiped first: the copy may take other buffers
        to = from;
    }
    void drop_aside(uint64_t tab) {
        const auto it = aside.find(tab);
        if (it == aside.end()) return;
        it->second.clear();
        aside.erase(it);
    }
    // The question of another tab makes room: it comes back when its tab is in front.
    void set_aside(uint64_t new_tab) {
        if (!asked.empty() && !asked.for_unlock && asked_tab != 0 && asked_tab != new_tab && !aside.count(asked_tab))
            copy(aside[asked_tab], asked);
        end();
    }
};

// What to ask about this login as things are now: nothing for a site never to ask about, or with the manager off.
inline save_login::Offer offer_now(const UserConfig& cfg, Vault* vault, const save_login::Login& login) {
    if (!cfg.password_manager_enabled || save_login::never_listed(cfg, login.host)) return save_login::Offer{};
    std::vector<VaultEntry> stored;
    if (vault && vault->unlocked()) stored = vault->for_host(login.host);
    const save_login::Offer offer = save_login::offer_for(login, stored);
    Vault::wipe(stored);
    return offer;
}

// Writes the login into the unlocked vault and returns the words for the toast.
inline std::string store(Vault& vault, const save_login::Login& login) {
    std::vector<VaultEntry> stored = vault.for_host(login.host);
    const save_login::Offer o = save_login::offer_for(login, stored);  // the vault may have changed since the question
    Vault::wipe(stored);
    std::string err;
    if (o.kind == save_login::Offer::Update) err = vault.update(o.entry_id, login.host, login.user, login.password);
    else if (o.kind == save_login::Offer::Save) err = vault.add(login.host, login.user, login.password);
    else return "This password is already saved.";  // stored meanwhile: in the manager or another window
    if (!err.empty()) return err;
    return o.kind == save_login::Offer::Update ? "Password updated" : "Password saved";
}

}  // namespace horeyeus::save_login_ui
