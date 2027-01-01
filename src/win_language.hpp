// The language changed: the built-in pages that are open are drawn again at once, each where it was scrolled to and
// with what was typed into it. Which pages: the rule Linux uses between windows (settings_follow.hpp), and the AI
// page, whose chat comes back from its service. Password fields are never read.
// Members of BrowserApp::Impl, included inside it.
#pragma once

std::map<int, std::string> lang_places;  // tab id -> the script that puts the redrawn page back where it was

void lang_redraw(int shown) {  // `shown`: the tab that is being drawn with the new language already
    static const wchar_t* const kWhere =
        L"(function(){var f=[];document.querySelectorAll('input,textarea').forEach(function(e,i){"
        L"if(e.tagName==='INPUT'&&!/^(|text|search|url|email|number|tel)$/i.test(e.getAttribute('type')||''))return;"
        L"if(e.value!==e.defaultValue)f.push([i,e.value]);});return {x:scrollX,y:scrollY,f:f};})()";
    for (const auto& tab : tabs) {
        WinTab* t = tab.get();
        const bool drawn = t->webview && t->internal_doc && !t->goudp_view;
        if (t->id == shown || !drawn ||
            (t->url.rfind("perow://ai", 0) != 0 && !settings_follow::reloads(t->url, settings_follow::kAllPages, false)))
            continue;
        t->webview->ExecuteScript(kWhere, Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [this, ia = alive, id = t->id](HRESULT hr, LPCWSTR json) -> HRESULT {
                if (!*ia) return S_OK;
                WinTab* x = find_tab_id(id);
                if (!x || !x->internal_doc) return S_OK;
                if (SUCCEEDED(hr) && json && json[0] == L'{')
                    lang_places[id] = "(function(s){function go(){var f=document.querySelectorAll('input,textarea');"
                                      "s.f.forEach(function(p){var e=f[p[0]];if(e&&e.value!==p[1]){e.value=p[1];"
                                      "e.dispatchEvent(new Event('input',{bubbles:true}));}});scrollTo(s.x,s.y);}"
                                      "go();setTimeout(go,250);})(" + to_utf8(json) + ");";
                std::string address = x->url;  // an old "?lang=" would set the old language again
                if (const size_t at = address.find("lang="); at != std::string::npos && at > 0) {
                    const size_t end = address.find('&', at);
                    address.erase(at, end == std::string::npos ? std::string::npos : end + 1 - at);
                    while (!address.empty() && (address.back() == '?' || address.back() == '&')) address.pop_back();
                }
                navigate_tab(x, address);
                return S_OK;
            }).Get());
    }
}

// A page has loaded: one that was redrawn gets its place and its typed text back.
void lang_restore(WinTab* t) {
    const auto it = lang_places.find(t->id);
    if (it == lang_places.end()) return;
    const std::string script = std::move(it->second);
    lang_places.erase(it);
    if (t->internal_doc && t->webview) t->webview->ExecuteScript(to_wide(script).c_str(), nullptr);
}
