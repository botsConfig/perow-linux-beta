// What the Permissions API of a website says goes with what the browser does: a kind that is refused (the site's own
// Block, or Settings "What sites may ask for") reads "denied" where WebView2 can be told so. The browser's own store
// stays the one that counts: before a document loads, everything that is not refused is put back to the default, so
// nothing an engine profile kept can outlast a change of the settings.
// Members of BrowserApp::Impl, included inside it.
#pragma once

std::set<std::string> perm_asked;  // "origin kind" refused by the settings in this run: its message was shown

static const char* perm_kind_name(COREWEBVIEW2_PERMISSION_KIND kind) {
    switch (kind) {
        case COREWEBVIEW2_PERMISSION_KIND_CAMERA: return "camera";
        case COREWEBVIEW2_PERMISSION_KIND_MICROPHONE: return "microphone";
        case COREWEBVIEW2_PERMISSION_KIND_GEOLOCATION: return "location";
        case COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS: return "notifications";
        default: return "";
    }
}

void perm_state(WinTab* t, const std::string& origin, COREWEBVIEW2_PERMISSION_KIND kind, bool deny) {
    ComPtr<ICoreWebView2_13> view;
    ComPtr<ICoreWebView2Profile> profile;
    ComPtr<ICoreWebView2Profile4> profile4;
    if (!t->webview || FAILED(t->webview.As(&view)) || !view || FAILED(view->get_Profile(&profile)) || !profile ||
        FAILED(profile.As(&profile4)) || !profile4)
        return;
    profile4->SetPermissionState(kind, to_wide(origin).c_str(),
                                 deny ? COREWEBVIEW2_PERMISSION_STATE_DENY : COREWEBVIEW2_PERMISSION_STATE_DEFAULT, nullptr);
}

// A website's document starts to load. A kind the settings refuse stays at the default until the site has asked once,
// so that the browser hears the question and can say why nothing happens.
void perm_states_for(WinTab* t, const std::string& url) {
    const std::string origin = origin_of_win(url), host = SitePrefs::host_of(url);
    if (origin.empty() || host.empty() || !is_web_uri(url) || t->tor || config.tor_whole_browser) return;
    for (const COREWEBVIEW2_PERMISSION_KIND kind : {COREWEBVIEW2_PERMISSION_KIND_CAMERA, COREWEBVIEW2_PERMISSION_KIND_MICROPHONE,
                                                    COREWEBVIEW2_PERMISSION_KIND_GEOLOCATION, COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS}) {
        const std::string name = perm_kind_name(kind);
        const Perm own = t->isolated ? Perm::Ask : g_site_prefs.permission(host, name);
        const bool deny = own == Perm::Block ||
                          (own == Perm::Ask && permission_defaults::blocked(config.permission_defaults, name) && perm_asked.count(origin + ' ' + name));
        perm_state(t, origin, kind, deny);
    }
}

// A request was refused. Only for the page's own site: a frame's site is never put back by a load of its own.
void perm_refused(WinTab* t, const std::string& uri, COREWEBVIEW2_PERMISSION_KIND kind) {
    const std::string origin = origin_of_win(uri);
    if (origin.empty() || origin != origin_of_win(t->url)) return;
    perm_asked.insert(origin + ' ' + perm_kind_name(kind));
    perm_state(t, origin, kind, true);
}
