#pragma once
// PEROW Passkeys — the texts of the prompt window, put together from a request (by roman a. s. arco).
// Every text goes through `say` (ui_i18n::say) as a whole sentence. What the site chose (name, account) is only ever
// put into the translated sentence afterwards, so it can never be taken for a part of it. No GTK here.

#include "passkeys.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::passkeys {

using SayFn = std::function<std::string(const std::string&)>;

// An empty string is a line or a button that is not shown.
struct PromptTexts {
    std::string window_title, heading, site, requested_by;  // trusted, from the browser
    std::string page_name, account_claim, saved_note;       // create: what the page says
    std::string choose;                                     // above the chooser
    std::vector<std::string> choices;                       // get with more than one account
    std::string account;                                    // get with one account
    std::string notice, private_note, pin_intro, pin_placeholder, confirm_placeholder, error;
    std::string cancel, ok;
};

// The sentence `frame` with `value` where it says <1/>. The frame is looked up with the placeholder still in it.
inline std::string framed(const SayFn& say, const std::string& frame, const std::string& value) {
    std::string out = say(frame);
    const size_t at = out.find("<1/>");
    if (at != std::string::npos) out.replace(at, 4, value);
    return out;
}

inline PromptTexts prompt_texts(const PromptRequest& req, const SayFn& say) {
    const bool create = req.kind == CeremonyKind::Create;
    const bool notice = req.notice_only, consent = req.consent_only;
    // account_label() writes this one itself for a credential without a name.
    auto account_name = [&say](const std::string& label) { return label == "(unnamed account)" ? say(label) : label; };
    PromptTexts t;
    t.window_title = say(create ? "PEROW Passkeys — Create a passkey" : "PEROW Passkeys — Sign in");
    t.heading = say(create ? "CREATE A PASSKEY" : "SIGN IN WITH A PASSKEY");
    t.site = framed(say, "Site (passkey is bound to): <1/>", req.rp_id);
    t.requested_by = framed(say, "Requested by: <1/>", req.origin);
    if (create && !notice) {
        if (!req.rp_name.empty()) t.page_name = framed(say, "The page calls itself: “<1/>”", req.rp_name);
        t.account_claim = framed(say, "Account (named by the page): <1/>",
                                 account_name(account_label(req.user_name, req.user_display_name)));
        if (!consent) t.saved_note = say("The passkey is saved in PEROW Passkeys on this computer.");
    }
    if (!create && !notice) {
        if (req.accounts.size() > 1) {
            t.choose = say("Choose an account:");
            for (const std::string& a : req.accounts) t.choices.push_back(account_name(a));
        } else if (!req.accounts.empty()) {
            t.account = framed(say, "Account: <1/>", account_name(req.accounts[0]));
        }
    }
    // Written by the passkey core; its only values are the site's id and numbers.
    if (!req.notice.empty()) t.notice = say(req.notice);
    if (req.private_mode && !notice)
        t.private_note = say("This tab is in Isolation / Tor mode. PEROW Passkeys still work here, and using one "
                             "lets this site recognise your account.");
    if (!notice && !consent) {
        if (req.setup_pin) {
            const std::string rule = req.pin_rule.empty() ? std::string("at least 6 characters") : req.pin_rule;
            t.pin_intro = say("Set a passkey PIN (" + rule + "). It protects every PEROW passkey and is asked each time a passkey "
                              "is used. A long PIN matters: anyone who copies your passkey file can try to guess it.");
            t.pin_placeholder = say("New passkey PIN");
            t.confirm_placeholder = say("Confirm passkey PIN");
        } else {
            t.pin_intro = say("Enter your passkey PIN to continue.");
            t.pin_placeholder = say("Passkey PIN");
        }
    }
    if (!req.error.empty()) t.error = say(req.error);
    t.cancel = say(notice ? "CLOSE" : "CANCEL");
    if (!notice) t.ok = say(consent ? "CONTINUE" : create ? "CREATE PASSKEY" : "SIGN IN");
    return t;
}

}  // namespace horeyeus::passkeys
