#pragma once
// perow://help/, "Where is it?": the names people know from Chrome and Firefox, what they are called here, and a way
// to get there. The page changes nothing and needs no network.

#include "config.hpp"
#include "did_you_mean.hpp"
#include "keybinds.hpp"
#include "page_art.hpp"
#include "page_style.hpp"

#include <cctype>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace horeyeus {

// From builtin_extra_pages.hpp, which includes this header before its own definitions.
inline std::string shortcut_kbd(const std::string& combo, bool apple);

namespace help_page {

#if defined(__APPLE__)
inline constexpr bool kMacKeys = true;
#else
inline constexpr bool kMacKeys = false;
#endif

struct Entry {
    const char* group;
    const char* theirs;       // the name in Chrome or Firefox
    const char* ours;         // the name here
    const char* text;         // one sentence
    const char* href;         // "" = no page to open
    const char* action;       // keybinds.hpp ids separated by spaces; "" = none
    const char* menu;         // the place in words, shown when there is no key
    const char* extra_words;  // more words the search finds the row by
};

inline constexpr const char* kTabs = "Tabs and windows";
inline constexpr const char* kPages = "Pages";
inline constexpr const char* kLibrary = "Bookmarks and history";
inline constexpr const char* kPrivacy = "Privacy";
inline constexpr const char* kSettings = "Settings and add-ons";
inline constexpr const char* kMissing = "Not in PEROW";

inline const std::vector<const char*>& groups() {
    static const std::vector<const char*> list = {kTabs, kPages, kLibrary, kPrivacy, kSettings, kMissing};
    return list;
}

// One row per feature, in the order of the page. A row or a sentence under #if is there only for the builds that have
// the feature as it says.
inline const std::vector<Entry>& entries() {
    static const std::vector<Entry> list = {
        // ==================== TABS AND WINDOWS ====================
        {kTabs, "Incognito window, private window", "Isolated tab",
         "It has its own cookies, and nothing goes into the history. It is a tab, not a window.", "", "new_iso_tab",
         "Menu, Isolated tab", "inprivate"},
        {kTabs, "Reopen closed tab, undo close tab", "Reopen closed tab", "Brings back the tab you closed last.", "", "reopen_tab",
         "Menu, Tabs and windows, Reopen closed tab", ""},
        {kTabs, "Tab groups", "Tab groups", "Right-click a tab and choose Add to new group.", "", "", "Right-click a tab", ""},
        {kTabs, "Pin tab", "Pin tab", "Pinned tabs stay small, stand first and are not closed by accident.", "", "pin_tab",
         "Right-click a tab, Pin tab", "pinned"},
        {kTabs, "Mute site, mute tab", "Mute tab", "Turns the sound of one tab off.", "", "mute", "Menu, Tabs and windows, Mute tab", ""},
        {kTabs, "Media controls, which tab is playing sound", "What is playing",
         "While a tab plays sound, a button in the toolbar pauses it, mutes it or takes you there.", "", "",
         "Toolbar, What is playing", "music audio noise"},
        {kTabs, "Picture-in-picture, pop out video, floating video", "Video in the corner",
         "The video stays in a small box while you use other tabs.", "", "video_corner", "Quick find, Show the video in the corner",
         "mini player pip"},
        {kTabs, "Search tabs, list all tabs", "Search open tabs", "Finds a tab by its title or address.", "perow://tabs/",
         "tab_search", "Menu, Tabs and windows, All open tabs", ""},
        {kTabs, "Split view, side by side", "Split screen", "Shows two tabs beside each other.", "", "split", "Menu, Tabs and windows, Split screen",
         ""},
#if defined(__linux__) || defined(_WIN32)
        {kTabs, "Tor window", "Tor tab",
         "Opens websites through the Tor network. Tor has to be installed or running on this computer.", "", "new_tor_tab",
         "Menu, Tor tab", ""},
#endif
        // ==================== PAGES ====================
        {kPages, "Reading mode, reader view", "Reader mode", "Shows only the text and pictures of an article.", "", "reader",
         "Menu, Page tools, Reader mode", ""},
        {kPages, "Find, find in page", "Find in page", "Searches the page you are looking at.", "", "find", "Menu, Find in page", ""},
        {kPages, "Mini menu, quick search for selected text", "Tools for the selected text",
         "A small bar beside selected text copies, searches or highlights it and calculates or converts units.", "", "selection_tools",
         "Select text, or Quick find, Tools for the selected text", "selection popup convert units calculator"},
#if defined(__linux__) || defined(__APPLE__)
        {kPages, "Zoom", "Zoom", "PEROW remembers the zoom of each website.", "perow://site-settings/", "zoom_in zoom_out",
         "Menu, Zoom", "per site"},
#else
        {kPages, "Zoom", "Zoom", "Makes pages larger or smaller.", "", "zoom_in zoom_out", "Menu, Zoom", ""},
#endif
        {kPages, "Print, save as PDF", "Print or save as PDF", "Choose a printer or save the page as a file.", "", "print",
         "Menu, Page tools, Print or save as PDF", ""},
        {kPages, "Screenshot, take a screenshot", "Screenshot", "Of the visible part or the whole page.", "",
         "screenshot screenshot_full", "Menu, Page tools, Screenshot of the whole page", ""},
#if defined(__linux__)
        {kPages, "Screenshot, snip, crop", "Screenshot of a part",
         "Choose a part, cover what nobody should see, then copy or save it.", "", "screenshot_part",
         "Menu, Page tools, Screenshot of a part", "cut, cut out, snip, crop, region"},
#endif
        {kPages, "View page source", "View page source", "Shows the code of the page.", "", "view_source",
         "Menu, Page tools, View page source", ""},
#if defined(__APPLE__)
        // The shortcut does not open the tools in the Mac build.
        {kPages, "Developer tools, inspect, web developer tools", "Developer tools", "For people who build websites.", "", "",
         "Right-click the page, Inspect Element", ""},
#else
        {kPages, "Developer tools, inspect, web developer tools", "Developer tools", "For people who build websites.", "", "devtools",
         "Menu, Help, Developer tools", ""},
#endif
        {kPages, "Site information, padlock", "Page info",
#if defined(_WIN32)
         "Connection, cookies and permissions of the page.",  // a click on the word left of the address does nothing here
#else
         "Connection, cookies and permissions of the page. Click the word left of the address.",
#endif
         "", "", "Menu, Page tools, Page info", ""},
        {kPages, "New tab page widgets, to-do list, tasks", "Your day on the start page",
         "The date, a to-do list, new articles from your feeds and what to read next.", "perow://home/", "", "",
         "todo today reminders"},
        // ==================== BOOKMARKS AND HISTORY ====================
        {kLibrary, "Bookmark manager, manage bookmarks, library", "Bookmarks", "All saved pages, in folders.", "perow://bookmarks/", "",
         "", ""},
        {kLibrary, "Bookmarks bar, bookmarks toolbar", "Bookmarks bar", "Show it always, only on new tabs, or never.",
         "perow://settings/?tab=browsing", "bookmarks_bar", "Settings, Tabs and browsing, Bookmarks bar", ""},
        {kLibrary, "Sidebar, bookmarks sidebar, history sidebar", "Side panel", "Bookmarks, history and reading list beside the page.",
         "", "side_panel", "Menu, Appearance, Side panel", ""},
        {kLibrary, "Reading list, Pocket", "Reading list", "Pages to read later, also without a network if you save a copy.",
         "perow://reading/", "read_later", "Menu, Page tools, Save to reading list", ""},
        {kLibrary, "History", "History", "It is kept until you close PEROW, unless you choose a longer time.",
         "perow://settings/?tab=general#downloads", "history", "Menu, History", "how long"},
        {kLibrary, "Recently closed", "Recently closed tabs", "Tabs you closed, ready to open again.", "perow://recently-closed/", "",
         "", ""},
        {kLibrary, "Downloads", "Downloads", "Files you downloaded and their progress.", "", "downloads", "Menu, Downloads", ""},
        // ==================== PRIVACY ====================
        {kPrivacy, "Site permissions, site settings", "Site settings", "Camera, location, pop-ups and zoom for single websites.",
         "perow://site-settings/", "", "", ""},
        {kPrivacy, "Notifications, permission requests", "What sites may ask for", "Refuse questions from all websites at once.",
         "perow://settings/?tab=privacy#site-asks", "", "", ""},
        {kPrivacy, "Cookies and site data", "Cookies", "Which websites stored cookies, and how to delete them.", "perow://cookies/", "",
         "", ""},
        {kPrivacy, "Clear browsing data, clear recent history", "Delete browsing data",
         "Removes history, cookies and more for a time you choose.", "perow://clear-data/", "clear_data",
         "Menu, Privacy, Delete browsing data", ""},
        {kPrivacy, "Stay signed in, exceptions for cookies", "Privacy and security", "Choose there which sites remember you.",
         "perow://settings/?tab=privacy#stay-signed-in",
         "", "", "staying"},
#if defined(__linux__)
        {kPrivacy, "Ad blocker, uBlock, enhanced tracking protection", "Block ads and trackers",
         "One switch. PEROW keeps the lists up to date.", "perow://settings/?tab=privacy#cfg-adblock", "", "",
         "blocking own"},
#else
        {kPrivacy, "Ad blocker, uBlock, enhanced tracking protection", "Block ads and trackers with a filter list",
         "Works with a list file that you download yourself.", "perow://settings/?tab=privacy#cfg-filter-list", "", "",
         "blocking own"},
#endif
#if defined(__linux__)
        {kPrivacy, "Phishing protection, safe browsing", "Warn about copycat websites",
         "PEROW compares the address with the sites you use. It asks no service.", "perow://settings/?tab=privacy", "", "",
         "fake"},
#endif
        {kPrivacy, "Password manager, logins and passwords", "Passwords", "Your saved logins, encrypted on this computer.",
         "perow://passwords/", "", "", ""},
        {kPrivacy, "Autofill, sign in automatically, saved passwords", "Sign in with a saved password",
         "Click the sign-in field of a page and pick your saved name.", "",
#if __has_include("gtk_sign_in.hpp")
         "sign_in",
#else
         "",
#endif
         "Key button in the toolbar", ""},
        // ==================== SETTINGS AND ADD-ONS ====================
        {kSettings, "Search engine", "Search engine", "Used by the address bar and the start page.",
         "perow://settings/?tab=general#search", "", "", ""},
        {kSettings, "Home button, homepage, new tab page", "Home page and new tabs", "Choose what new windows and new tabs show.",
         "perow://settings/?tab=general#search", "", "", ""},
        {kSettings, "On startup, open previous windows and tabs", "When PEROW starts", "Reopen your tabs or open chosen pages.",
         "perow://settings/?tab=general#startup", "", "", "pages at start"},
        {kSettings, "Default browser", "Make PEROW the default browser", "Links from other programs then open here.",
         "perow://settings/?tab=general#search", "", "", ""},
        {kSettings, "Import bookmarks and settings, import data", "Import from another browser", "Brings your bookmarks and history over.",
         "perow://import/", "", "", ""},
        {kSettings, "Firefox keyboard shortcuts", "Shortcut set", "Switches to the Firefox set of shortcuts.",
         "perow://settings/?tab=shortcuts#kb-sets", "", "", "from"},
        {kSettings, "Themes, appearance", "Theme", "Colours for the whole browser.", "perow://settings/?tab=appearance#themes", "", "",
         ""},
        {kSettings, "Download location", "Download folder", "Where files are saved, and whether PEROW asks each time.",
         "perow://settings/?tab=general#downloads", "", "", "downloads folder"},
        {kSettings, "Update, about Chrome, about Firefox", "About PEROW", "Version and details for a bug report.", "perow://about/", "",
         "", "version updates"},
        {kSettings, "Add-ons, extensions, plugins", "Extensions", "Own extensions and those from the market.", "perow://extensions/", "",
         "", ""},
        {kSettings, "Flags, about:config", "Advanced", "Rarely needed settings, and the way back to the defaults.",
         "perow://settings/?tab=advanced", "", "", "reset"},
        // ==================== NOT IN PEROW ====================
#if !defined(__linux__) || defined(__APPLE__)
        {kMissing, "Sync, Chrome sync, Firefox account", "Export and import",
         "Bookmarks and history are not copied between your computers. Export your bookmarks on one and import the file on the other.",
         "perow://bookmarks/", "", "", ""},
#endif
        {kMissing, "Chrome Web Store, Firefox add-ons", "Extensions market",
         "Extensions for Chrome and Firefox do not run here. PEROW has its own.", "perow://market/", "", "", ""},
        // Nothing here replaces it, so there is no way to show.
        {kMissing, "Translate this page, Google Translate", "Not available", "PEROW does not translate websites.", "", "", "", ""},
        {kTabs, "Profiles, people", "Profiles", "Each profile has its own bookmarks, history, passwords and sign-ins.",
         "perow://profiles/", "", "Menu, Tabs and windows, Profiles", "users accounts"},
        {kTabs, "Guest window, containers", "Isolated tabs",
         "An isolated tab has its own cookies, so you can sign in with a second account.", "", "new_iso_tab",
         "Menu, Isolated tab", "multi-account"},
#if defined(__linux__) && !defined(__APPLE__)
        {kTabs, "Sync, Chrome sync, Firefox account", "Your devices",
         "Bookmarks and open tabs on two computers, directly and without an account.", "perow://devices/", "",
         "Menu, Tabs and windows, Your devices", ""},
#endif
#if defined(__linux__)
        {kTabs, "Auto refresh, reload every few seconds, tab reloader", "Reload by itself", "Loads a page again after a time you choose.",
         "", "", "Right-click a tab, Reload by itself", "automatically"},
#endif
        {kPages, "Scroll to top, go to bottom of page", "Go to the top or end of the page", "Jumps to the start or the end of a long page.",
         "", "scroll_top scroll_bottom", "Quick find, Go to the top of the page", "scroll up down"},
#if defined(__linux__)
        {kPages, "PDF, fill in form, annotate, sign, signature, Acrobat", "Fill in or sign a PDF",
         "Open the PDF in a tab. Mark, write, comment and sign with the buttons above it. This puts your signature on "
         "the page as a picture. It is not a digital certificate signature.",
         "", "", "Menu, Page tools", ""},
#endif
        {kPages, "Install site as app, create shortcut, web app, PWA", "Website apps",
         "A website gets its own window and its own icon among your programs.", "perow://apps/", "",
         "Menu, Tabs and windows, Make this website an app", "desktop"},
#if defined(__linux__)
        {kLibrary, "Delete address suggestion, remove autocomplete entry", "Remove from suggestions",
         "Takes a page or a search you no longer want out of the history.", "", "",
         "In the address bar, Shift+Delete while it is marked", "omnibox awesome bar url"},
        {kLibrary, "Search history, search bookmarks, search tabs from the address bar", "Search one place only",
         "Type @history, @bookmarks or @tabs, a space and your words.", "", "", "In the address bar", ""},
        {kLibrary, "One-off search buttons, search with another search engine", "Search with another engine",
         "Buttons below the address bar list search your words once with one of your search keywords.",
         "", "", "In the address bar, below the suggestions", ""},
#endif
        {kLibrary, "RSS reader, follow websites, live bookmarks", "Feeds", "New articles from the websites you follow, in one place.",
         "perow://feeds/", "", "Menu, Library, Feeds", "subscribe atom"},
        {kLibrary, "Pause download, resume download", "Pause a download",
         "Pause in the Downloads list and continue later, when the server allows it.", "perow://downloads/", "downloads",
         "Menu, Downloads", ""},
        {kLibrary, "Downloads panel, download bubble", "Downloads under the button",
         "The download button shows the newest downloads in a small list, where you can pause or open them.",
         "", "", "Download button in the toolbar", "popup popover list"},
#if defined(__linux__)
        {kLibrary, "Bookmark tags, labels", "Tags",
         "Add words to a bookmark when you edit it, then find it by them in the address bar.", "perow://bookmarks/", "", "", ""},
#endif
        {kLibrary, "Delete several history entries, select history", "Select pages in History",
         "Choose Select on the History page, tick the pages and choose Delete.", "perow://history/", "history",
         "Menu, History", "remove many"},
        {kSettings, "Greasemonkey, Tampermonkey, userscripts, bookmarklets", "User scripts",
         "Small programs you add to websites. Add only what you trust.", "perow://scripts/", "", "Quick find, User scripts", ""},
        {kSettings, "Accessibility, high contrast, reduce motion", "Reading aids for websites",
         "High contrast, more space in text, underlined links, a clear keyboard mark and less motion.",
         "perow://settings/?tab=browsing#reading-aids", "", "Settings, Tabs and browsing", "accessibility contrast dyslexia animations"},
        {kPages, "Reading ruler, line focus", "Reading line",
         "A clear band of three lines follows the pointer and the rest of the page is dimmed.", "", "reading_line",
         "Quick find, Reading line", "dyslexia"},
        {kPages, "Link preview, peek, Glance", "Preview a link",
#if defined(__APPLE__)  // Alt is the Option key there
         "Option+click shows the page of a link in a card over this one, and Esc closes it.", "", "",
         "Option+click a link, or right-click it, Preview Link", "alt enter"},
#else
         "Alt+click shows the page of a link in a card over this one, and Esc closes it.", "", "",
         "Alt+click a link, or right-click it, Preview Link", "alt enter"},
#endif
    };
    return list;
}

inline bool is_request(const std::string& url) {
    const std::string low = did_you_mean_detail::lower(url.substr(0, 13));
    return low.rfind("perow://help", 0) == 0 && (low.size() == 12 || low[12] == '/' || low[12] == '?' || low[12] == '#');
}

// What the search looks at: the old names, the new name, the sentence and the extra words, in lower case.
inline std::string find_text(const Entry& e) {
    return did_you_mean_detail::lower(std::string(e.theirs) + " " + e.ours + " " + e.text +
                                      (*e.extra_words ? std::string(" ") + e.extra_words : std::string()));
}

// macOS keeps these for itself when Command or Option is the modifier (port_common.hpp mac_key_is_reserved), so a
// shortcut like this never reaches the browser there.
inline bool mac_takes(const std::string& combo) {
    const std::string key = combo.substr(combo.rfind('+') == std::string::npos ? 0 : combo.rfind('+') + 1);
    if (combo.find("ctrl+") != std::string::npos) return key == "h" || key == "m" || key == "q" || key == "tab" || key == "space";
    return combo.find("alt+") != std::string::npos &&
           (key == "left" || key == "right" || key == "up" || key == "down" || key == "backspace" || key == "delete");
}

// The shortcut shown for an action: the first one that works on this system; "" when none does. The macOS menu opens
// the history with Command+Y whatever the shortcuts say, because Command+H hides the application.
inline std::string shown_combo(const std::string& id, const std::vector<std::string>& combos, bool mac) {
    for (const std::string& combo : combos)
        if (!mac || !mac_takes(combo)) return combo;
    return mac && id == "history" ? "ctrl+y" : "";
}

// The user's keys for the row's actions; "" when none of them has one.
inline std::string keys_html(const Entry& e, const keybinds::Keymap& keymap) {
    std::string out;
    std::istringstream ids(e.action);
    for (std::string id; ids >> id;) {
        if (!keybinds::find_action(id)) continue;  // not on this system
        const std::string combo = shown_combo(id, keymap.combos(id), kMacKeys);
        if (!combo.empty()) out += "<span class=\"hp-keys\">" + shortcut_kbd(keybinds::display(combo), kMacKeys) + "</span>";
    }
    return out;
}

inline std::string row_html(const Entry& e, const keybinds::Keymap& keymap) {
    const auto esc = [](const std::string& s) { return did_you_mean_detail::escape(s); };
    std::string out = "<div class=\"hp-row\" data-hp data-find=\"" + esc(find_text(e)) + "\"><strong class=\"hp-old\">" + esc(e.theirs) +
                      "</strong><div><span class=\"row-title\">" + esc(e.ours) + "</span><span class=\"row-desc\">" + esc(e.text) +
                      "</span></div><div class=\"hp-way\">";
    std::string way = keys_html(e, keymap);
    if (way.empty() && *e.menu) way = "<span class=\"muted\">" + esc(e.menu) + "</span>";
    if (*e.href) {
        const bool setting = std::strncmp(e.href, "perow://settings/", std::strlen("perow://settings/")) == 0;
        const std::string label = setting ? "Open setting" : "Open";
        std::string name = e.ours;  // "Open: reading list"
        name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
        way += "<a class=\"btn btn-sm\" href=\"" + esc(e.href) + "\" aria-label=\"" + label + ": " + esc(name) + "\">" + label + "</a>";
    }
    if (way.empty()) way = "<span class=\"muted\">No replacement</span>";
    return out + way + "</div></div>";
}

inline std::string page_html(const UserConfig& cfg, const keybinds::Keymap& keymap) {
    const auto pal = cfg.palette();
    const auto& all = entries();
    std::ostringstream out;
    out << "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        << "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        << "<title>Where is it? // PEROW</title><style>" << page_base_css(pal)
        << ".hp-h{font-size:16px;margin:var(--s5) 0 var(--s1)}"
           ".hp-row{display:grid;grid-template-columns:220px minmax(0,1fr) auto;gap:var(--s1) var(--s4);align-items:center;"
           "padding:var(--s3) 0}"
           ".hp-old{font-weight:500;color:var(--muted)}"
           ".hp-way{display:flex;flex-wrap:wrap;gap:var(--s2);align-items:center;justify-content:flex-end;max-width:240px;text-align:right}"
           ".hp-keys{white-space:nowrap}"
           "@media(max-width:640px){.hp-row{grid-template-columns:minmax(0,1fr)}"
           ".hp-way{justify-content:flex-start;max-width:none;text-align:left}}"
        << "</style></head><body><main class=\"wrap\">"
        << "<header class=\"top\"><div class=\"brand\">" << art::img("mascot/searching", pal.is_light, 112, 91)
        << "<div><h1>Where is it?</h1>"
        << "<div class=\"muted\">Look for the name you know from Chrome or Firefox.</div></div></div>"
        << "<div class=\"actions\"><a class=\"btn\" href=\"perow://pages/\">All PEROW pages</a></div></header>"
        << "<section class=\"card\"><div style=\"display:flex;gap:8px;align-items:center;margin-bottom:12px;\">"
        << "<input id=\"hp-q\" type=\"search\" autocomplete=\"off\" placeholder=\"Search, for example incognito\" aria-label=\"Search the help\">"
        << "<span class=\"badge\" id=\"hp-cnt\" role=\"status\" aria-live=\"polite\" style=\"flex:none;white-space:nowrap\">" << all.size()
        << " entries</span></div>";
    for (const char* group : groups()) {
        std::string rows;
        for (const Entry& e : all)
            if (std::strcmp(e.group, group) == 0) rows += row_html(e, keymap);
        if (!rows.empty()) out << "<section data-hp-group><h2 class=\"hp-h\">" << group << "</h2>" << rows << "</section>";
    }
    out << "<div class=\"empty\" id=\"hp-none\" hidden>" << art::img("empty/search", pal.is_light, 220, 132)
        << "<p class=\"empty-title\" id=\"hp-none-t\"></p>"
        << "<p class=\"muted\">Try another word, or look through <a href=\"perow://pages/\">all pages</a> or "
           "<a href=\"perow://settings/\">Settings</a>.</p>"
        << "<p class=\"muted\"><a href=\"#\" id=\"hp-clear\">Clear search</a></p></div>"
        << "</section><footer><span>PEROW &middot; Where is it?</span><span>by roman a. s. arco</span></footer></main>"
        << R"HPJS(<script>(function(){
var q=document.getElementById('hp-q'),cnt=document.getElementById('hp-cnt'),none=document.getElementById('hp-none'),
rows=Array.prototype.slice.call(document.querySelectorAll('[data-hp]')),groups=Array.prototype.slice.call(document.querySelectorAll('[data-hp-group]'));
function run(){var t=q.value.trim(),words=t.toLowerCase().split(/\s+/),n=0;
 rows.forEach(function(r){var f=r.getAttribute('data-find'),ok=!t||words.every(function(w){return f.indexOf(w)>=0;});r.style.display=ok?'':'none';if(ok)n++;});
 groups.forEach(function(g){var any=Array.prototype.some.call(g.querySelectorAll('[data-hp]'),function(r){return r.style.display!=='none';});g.style.display=any?'':'none';});
 cnt.textContent=(t?n+' of '+rows.length:rows.length)+' entries';
 none.hidden=n>0;if(!n)document.getElementById('hp-none-t').textContent='Nothing found for \u201c'+t+'\u201d';}
q.addEventListener('input',run);
document.getElementById('hp-clear').addEventListener('click',function(e){e.preventDefault();q.value='';run();q.focus();});
document.addEventListener('keydown',function(e){if(e.key!=='/'||e.ctrlKey||e.metaKey||e.altKey)return;
 var t=e.target,n=t&&t.tagName;if(n==='INPUT'||n==='TEXTAREA'||n==='SELECT'||(t&&t.isContentEditable))return;
 e.preventDefault();q.focus();q.select();});
q.addEventListener('keydown',function(e){if(e.key!=='Escape')return;e.preventDefault();if(q.value){q.value='';run();}else q.blur();});
try{q.value=new URLSearchParams(location.search||window.__pageQuery||'').get('q')||'';}catch(_){}
run();
})();</script></body></html>)HPJS";
    return out.str();
}

// The page with the shortcuts the user has now.
inline std::string page_html(const UserConfig& cfg) {
    keybinds::Keymap keymap;
    keymap.load(UserConfig::data_root_dir());
    return page_html(cfg, keymap);
}

}  // namespace help_page
}  // namespace horeyeus
