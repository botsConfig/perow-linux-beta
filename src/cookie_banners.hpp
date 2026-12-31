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
// site's own content is not hidden. "unproven": neither a public filter list nor the provider's own code at hand showed
// the name; it carries the provider's prefix, so it takes nothing from a site.
inline const std::vector<std::string>& selectors() {
    static const std::vector<std::string> list{
        // OneTrust
        "#onetrust-banner-sdk", ".onetrust-pc-dark-filter",
        // Cookiebot
        "#CybotCookiebotDialog", "#CybotCookiebotDialogBodyUnderlay",
        // Quantcast, as an id and as a class
        "#qc-cmp2-container", ".qc-cmp2-container",
        // Didomi
        "#didomi-host",
        // Usercentrics: #usercentrics-cmp-ui is unproven (harmless, prefixed)
        "#usercentrics-root", "#usercentrics-cmp-ui",
        // Sourcepoint: every message has its own number, so the id is known by the provider's start of it only
        "div[id^=\"sp_message_container_\"]",
        // CookieYes
        ".cky-consent-container", ".cky-overlay", "#cookie-law-info-bar",
        // Complianz
        "#cmplz-cookiebanner-container", ".cmplz-cookiebanner",
        // iubenda
        "#iubenda-cs-banner",
        // TrustArc: a site may put the overlay classes on html or body themselves, which must stay
        "#truste-consent-track", "#consent_blackbar", ".truste_overlay:not(body):not(html)",
        ".truste_box_overlay:not(body):not(html)",
        // Klaro
        ".klaro .cookie-notice", ".klaro .cookie-modal",
        // Osano: unproven (harmless, prefixed)
        ".osano-cm-dialog",
        // Cookie Consent
        ".cc-window.cc-banner", ".cc-window.cc-floating",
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
        // GDPR Cookie Compliance (Moove)
        "#moove_gdpr_cookie_info_bar",
        // Cookie Notice: the id alone is a common one, the class is the one its script gives the banner it shows
        "#cookie-notice.cookie-notice-visible",
    };
    return list;
}

// The whole style sheet. One rule for each selector: a selector the engine refuses takes no other with it.
inline std::string sheet() {
    std::string css;
    for (const std::string& s : selectors()) css += s + "{display:none !important}\n";
    // A provider that stops the page from scrolling marks html or body with its own class; only those get scrolling back.
    // Unproven (harmless, prefixed): didomi-popup-open, qc-cmp2-ui-showing, disable--interaction.
    for (const char* cls : {"didomi-popup-open", "sp-message-open", "qc-cmp2-ui-showing", "cli-barmodal-open",
                            "disable--interaction", "tarteaucitron-modal-open", "tarteaucitron-modal-open-noscroll"})
        css += std::string("html.") + cls + ",body." + cls + "{overflow:visible !important}\n";
    // OneTrust writes overflow:hidden into the style of body and html. Scrolling comes back only while its banner stands
    // there; once OneTrust has hidden it (inline display:none) the page keeps what it set. Each :has rule stands alone.
    for (const char* tag : {"html", "body"})
        css += std::string(tag) + "[style*=\"overflow\"]:has(#onetrust-banner-sdk:not([style*=\"display: none\"])"
               ":not([style*=\"display:none\"])){overflow:visible !important}\n";
    return css;
}

#if defined(__linux__) && !defined(__APPLE__)
// Puts the sheet on one WebKitUserContentManager (on) or takes it off, and touches no other sheet. Open pages change at
// once. The manager remembers its own sheet, so it can be taken off later; a call that changes nothing does nothing, so
// that a page is not restyled for it. Which page gets the sheet is the caller's choice (gtk_site_blocking.hpp).
inline void apply(void* manager, bool on) {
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
    void* old = get(manager, key);
    if (on == (old != nullptr)) return;
    if (!on) {
        remove(manager, old);
        set(manager, key, nullptr, nullptr);  // drops the reference
        return;
    }
    static const char* const websites[] = {"http://*/*", "https://*/*", nullptr};
    // 0, 0: all frames, user level.
    void* made = create(sheet().c_str(), 0, 0, websites, nullptr);
    if (!made) return;
    add(manager, made);
    set(manager, key, made, unref);
}
#endif

}  // namespace horeyeus::cookie_banners
