#pragma once
// Which beta this build is, and what is new in it. This is the one place to edit for a release: the three values below
// change together with the top block of docs/BETA_RELEASES.md, and a test fails when the two differ.

#include <string>

namespace horeyeus {

// "2.12.0-1". Empty means "not a beta build": no beta line and no "What is new" anywhere.
inline constexpr const char* kBetaRelease = "2.12.0-8";
// The day of the release, YYYY-MM-DD.
inline constexpr const char* kBetaDate = "2027-01-02";
// The notes of this release as plain text, in the form of docs/BETA_RELEASES.md: a line with the name of the group
// ("New", "Easier to use", "Fixed"), then one line "- Title: sentence." per entry.
inline constexpr const char* kReleaseNotes =
    "New\n"
    "- Your devices: sync bookmarks and open tabs between your own computers, directly over your home or office network, with no server and no PEROW account. Open it from the menu or from the card in Settings, show a code on one computer and type it on the other. PEROW must be open on both. For now this is on Linux only.\n"
    "- What is synced: bookmarks of web pages with their folders and tags, and the titles and addresses of your open tabs, never of isolated, Tor or Driftline tabs. A few settings such as theme, search engine, zoom and reader sync only if you switch them on. Passwords, cookies, history and downloads stay on each computer.\n"
    "- Languages: the new texts of 2.12.0 are now in German, Spanish, French, Russian and Chinese.\n"
    "- New look everywhere: the toolbar, the tab strip with the window buttons in it, the three-dot menu with tiles and submenus, one address field with a list for the site, popups, questions, bars, the privacy panel, the start page, Settings and the side panel.\n"
    "- Two new looks: \"Ink Night\" and \"Ink Day\", calm colours with one tinted strip. Choose them in Settings under Appearance.\n"
    "- Short toolbar: a new profile starts with Ink and only a few toolbar buttons. The card \"Toolbar\" in Settings lets you choose them, and \"Reset settings\" now gives this look too.\n"
    "- Your look stays: older themes and reskins keep their colours, tabs and button order, and the start page offers the new look. Only the drawing behind a reskin's start page is gone.\n"
    "- Tab strip: a double click on its free space now maximizes the window. Before, it opened a new tab.\n"
    "- Copycat warning: a bar warns you when a page that asks for a password has nearly the same name as a website you use. The switch is in Settings under Privacy and security.\n"
    "- Screenshot of a part: press Ctrl+Alt+X and drag over the page, then use Mark, Arrow, Cover, Copy or Save.\n"
    "- Ad blocker: PEROW can now block ads itself. It asks before it downloads its block lists, and you can switch it off for one website in the shield panel.\n"
    "- Typed text: PEROW asks before it closes a tab or window with text you typed but have not sent.\n"
    "- Hanging pages: when a page stops answering, a bar lets you stop it or load it again.\n"
    "- Settings safety: PEROW keeps a last good copy of your settings and uses it if the settings file is missing or damaged.\n"
    "- Workspaces: keep your tabs in groups with their own names and colours, and switch between them with Ctrl+Alt+Page Up or Page Down.\n"
    "- PDF tools: mark, write, comment, draw, add a picture or sign a PDF in a tab, then save it with your entries. PEROW asks before unsaved entries are lost.\n"
    "- Quieter when idle: the browser wakes your computer far less often when you are not using it.\n"
    "- Sleeping tabs: a tab that is asleep now really frees its memory.\n"
    "- Low memory: when your computer runs short of memory, PEROW puts idle tabs to sleep.\n"
    "- Battery saving: on battery, moving pages are drawn at 60 pictures a second. The switch is in Settings and is on by default.\n"
    "\n"
    "Fixed\n"
    "- Menus: pointing at an entry with an arrow opens its choices on GNOME. It closed the whole menu before.\n"
    "- Certificate errors: PEROW no longer offers to open the page without encryption afterwards.\n"
    "- Forget this site: it now also removes the website from the lists in Settings.\n"
    "- Certificate page and side panel: the certificate page works in Tor tabs, and you can bookmark PEROW pages in the side panel.\n"
    "- Start page: a long tile name now takes two lines before it is cut.\n"
    "- Full screen: the hint about how to leave it goes away when you leave.\n"
    "- Tabs: restored tabs show their titles before they load, and a closed start page tab can be reopened.\n"
    "- Help: searching for \"cut\" or \"crop\" finds the screenshot of a part.\n"
    "- Your settings: they are no longer overwritten when the file could not be read.\n"
    "- Save all data: the copy you saved before is kept until the new one is complete.\n"
    "- Unsaved PDF entries: PEROW now asks about them also before a go:// or goudp:// address, and before you switch tab isolation, Tor or site mode. With Tor for the whole browser it asks again about a PDF you changed after saving.\n"
    "- Restore bar: after a crash it no longer offers tabs that are already open.\n";

// A release id as it is kept in config.ini: digits, dots and hyphens, at most 32 characters. Empty is allowed ("none").
inline bool valid_release_id(const std::string& id) {
    return id.size() <= 32 && id.find_first_not_of("0123456789.-") == std::string::npos;
}

}  // namespace horeyeus
