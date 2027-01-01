#pragma once
// Offer to save a password at sign-in: the login that waits for an answer and how it goes into the vault. Pure logic,
// used by every port's question bar. The password is held in memory only and wiped when the question ends.

#include "save_login_api.hpp"

#include <cstdint>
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
