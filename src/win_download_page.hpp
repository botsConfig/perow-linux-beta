// A link or a typed address that turned into a download (by roman a. s. arco). Included inside Impl of
// browser_ui_windows.cpp. The engine reports the new address when the navigation starts and no page ever comes of it,
// so the address and the security pill go back to the page that is on screen.

// From DownloadStarting. Does nothing for a download the page started without leaving.
void dl_page_stays(WinTab* t) {
    if (!t || !t->webview || t->goudp_view) return;
    std::string shown = t->trail.peek(0);  // a built-in page is only known from the list
    LPWSTR src = nullptr;
    if (SUCCEEDED(t->webview->get_Source(&src)) && src) {
        const std::string u = to_utf8(src);
        if (u != "about:blank" && parse_web_address(u).valid) shown = u;
    }
    CoTaskMemFree(src);
    if (shown.empty() || shown == t->url) return;
    t->url = shown;
    t->download_navigation = t->navigation;  // its NavigationCompleted is not a page that failed to load
    t->internal_doc = shown.rfind("perow://", 0) == 0;
    if (!t->internal_doc) {
        apply_js_policy(t);
        apply_site_view_settings(t, shown);
    }
    if (t == cur) { set_address(shown); update_badges(); }
    invalidate_tabbar();
}

// From NavigationCompleted. True: the navigation became a download, and there is nothing to do for it.
bool dl_ended_navigation(WinTab* t, ICoreWebView2NavigationCompletedEventArgs* args) {
    UINT64 id = 0;
    if (!t || !t->download_navigation || !args || FAILED(args->get_NavigationId(&id)) || id != t->download_navigation) return false;
    t->download_navigation = 0;
    t->internal_doc = t->url.rfind("perow://", 0) == 0;
    return true;
}
