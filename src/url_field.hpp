#pragma once
// The address field of the toolbar: what its site button says and what gives way when the field gets narrow.
// Pure: no GTK. Written by roman a. s. arco.

#include "command_palette.hpp"  // addrbar::Security

#include <string>

namespace horeyeus::url_field {

inline constexpr int kSmallest = 240;    // the field is never narrower
inline constexpr int kExtrasFrom = 320;  // below: no zoom and no key in the field
inline constexpr int kWordFrom = 300;    // below: "Not secure" is its icon only

enum class Site { Secure, NotSecure, OwnPage, File, Tor };

// `security` is what addrbar::security_state() says about `uri`; `tor` is true for a tab that goes over Tor.
// A warning stays a warning over Tor.
inline Site site_of(addrbar::Security security, const std::string& uri, bool tor) {
    if (security == addrbar::Security::NotSecure) return Site::NotSecure;
    if (security == addrbar::Security::Local) return uri.rfind("file://", 0) == 0 ? Site::File : Site::OwnPage;
    return tor ? Site::Tor : Site::Secure;
}

inline const char* icon_of(Site site) {
    switch (site) {
        case Site::Secure: return "lock";
        case Site::NotSecure: return "warning";
        case Site::Tor: return "globe";
        default: return "sliders";
    }
}

// The English name and tooltip of the site button.
inline const char* name_of(Site site) {
    switch (site) {
        case Site::Secure: return "Secure connection. About this website";
        case Site::NotSecure: return "Not secure. About this website";
        case Site::Tor: return "Over Tor. About this website";
        case Site::File: return "A file on this computer";
        default: return "A page of PEROW";
    }
}

inline bool has_website(Site site) { return site != Site::OwnPage && site != Site::File; }

// `width` is the field's width on screen, `scale` the interface size.
inline bool extras_shown(int width, double scale) { return width >= static_cast<int>(kExtrasFrom * scale); }
inline bool word_shown(Site site, int width, double scale) {
    return site == Site::NotSecure && width >= static_cast<int>(kWordFrom * scale);
}

}  // namespace horeyeus::url_field
