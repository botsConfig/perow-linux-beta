// "Hide cookie banners" (Settings -> Privacy and security): a user style sheet for websites that does not show the cookie
// questions of the common providers and gives scrolling back. Nothing is clicked and no choice is sent.
#pragma once

#include <string>
#include <vector>

#if defined(__linux__) && !defined(__APPLE__)
#include <dlfcn.h>
#endif

namespace horeyeus::cookie_banners {

// The banners and their dark backgrounds: exact ids and classes of known providers only, never a word search, so that a
// site's own content is not hidden.
inline const std::vector<std::string>& selectors() {
    static const std::vector<std::string> list{
        // OneTrust
        "#onetrust-banner-sdk", ".onetrust-pc-dark-filter",
        // Cookiebot
        "#CybotCookiebotDialog", "#CybotCookiebotDialogBodyUnderlay",
        // Quantcast
        "#qc-cmp2-container",
        // Didomi
        "#didomi-host",
        // Usercentrics
        "#usercentrics-root", "#usercentrics-cmp-ui",
        // Sourcepoint: every message has its own number, so the id is known by the provider's start of it only
        "div[id^=\"sp_message_container_\"]",
        // CookieYes
        ".cky-consent-container", ".cky-overlay", "#cookie-law-info-bar",
        // Complianz
        "#cmplz-cookiebanner-container", ".cmplz-cookiebanner",
        // iubenda
        "#iubenda-cs-banner",
        // TrustArc
        "#truste-consent-track", "#consent_blackbar", ".truste_overlay", ".truste_box_overlay",
        // Klaro
        ".klaro .cookie-notice", ".klaro .cookie-modal",
        // Osano
        ".osano-cm-dialog",
        // Cookie Consent
        ".cc-window.cc-banner", ".cc-window.cc-floating", "#cc-main",
        // tarteaucitron
        "#tarteaucitronAlertBig", "#tarteaucitronBack",
        // consentmanager
        "#cmpbox", "#cmpbox2",
        // Funding Choices
        ".fc-consent-root",
        // Borlabs
        "#BorlabsCookieBox",
        // Axeptio
        "#axeptio_overlay",
    };
    return list;
}

// The whole style sheet. One rule for each selector: a selector the engine refuses takes no other with it.
inline std::string sheet() {
    std::string css;
    for (const std::string& s : selectors()) css += s + "{display:none !important}\n";
    // A provider that stops the page from scrolling marks html or body with its own class; only those get scrolling back.
    for (const char* cls : {"ot-overflow-hidden", "didomi-popup-open", "sp-message-open", "qc-cmp2-ui-showing",
                            "cli-barmodal-open", "disable--interaction", "tarteaucitron-modal-open"})
        css += std::string("html.") + cls + ",body." + cls + "{overflow:visible !important}\n";
    return css;
}

// URL patterns on which the sheet does not work: both schemes of every host. Anything that is not a plain host name is left
// out, so that no entry can widen a pattern.
inline std::vector<std::string> block_list(const std::vector<std::string>& hosts) {
    std::vector<std::string> out;
    for (const std::string& h : hosts) {
        if (h.empty() || h.size() > 253) continue;
        bool plain = true;
        for (unsigned char c : h)
            if (c <= 0x20 || c == 0x7f || c == '/' || c == '\\' || c == '*' || c == '?' || c == '#' || c == '@') plain = false;
        if (!plain) continue;
        out.push_back("http://" + h + "/*");
        out.push_back("https://" + h + "/*");
    }
    return out;
}

#if defined(__linux__) && !defined(__APPLE__)
// Puts the sheet on one WebKitUserContentManager (on) or takes it off, and touches no other sheet. Open pages change at
// once. The manager remembers its own sheet, so it can be taken off later.
inline void apply(void* manager, bool on, const std::vector<std::string>& hosts) {
    using Destroy = void (*)(void*);
    using NewFn = void* (*)(const char*, int, int, const char* const*, const char* const*);
    using SheetFn = void (*)(void*, void*);
    using GetFn = void* (*)(void*, const char*);
    using SetFn = void (*)(void*, const char*, void*, Destroy);
    static const auto create = reinterpret_cast<NewFn>(dlsym(RTLD_DEFAULT, "webkit_user_style_sheet_new"));
    static const auto unref = reinterpret_cast<Destroy>(dlsym(RTLD_DEFAULT, "webkit_user_style_sheet_unref"));
    static const auto add = reinterpret_cast<SheetFn>(dlsym(RTLD_DEFAULT, "webkit_user_content_manager_add_style_sheet"));
    static const auto remove = reinterpret_cast<SheetFn>(dlsym(RTLD_DEFAULT, "webkit_user_content_manager_remove_style_sheet"));
    static const auto get = reinterpret_cast<GetFn>(dlsym(RTLD_DEFAULT, "g_object_get_data"));
    static const auto set = reinterpret_cast<SetFn>(dlsym(RTLD_DEFAULT, "g_object_set_data_full"));
    if (!manager || !create || !unref || !add || !remove || !get || !set) return;
    static const char* const key = "perow-cookie-banners";
    if (void* old = get(manager, key)) {
        remove(manager, old);
        set(manager, key, nullptr, nullptr);  // drops the reference
    }
    if (!on) return;
    static const char* const websites[] = {"http://*/*", "https://*/*", nullptr};
    const std::vector<std::string> blocked = block_list(hosts);
    std::vector<const char*> block;
    for (const std::string& p : blocked) block.push_back(p.c_str());
    block.push_back(nullptr);
    // 0, 0: all frames, user level.
    void* made = create(sheet().c_str(), 0, 0, websites, block.data());
    if (!made) return;
    add(manager, made);
    set(manager, key, made, unref);
}
#endif

}  // namespace horeyeus::cookie_banners
