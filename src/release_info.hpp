#pragma once
// Which beta this build is, and what is new in it. This is the one place to edit for a release: the three values below
// change together with the top block of docs/BETA_RELEASES.md, and a test fails when the two differ.

#include <string>

namespace horeyeus {

// "2.10.0-1". Empty means "not a beta build": no beta line and no "What is new" anywhere.
inline constexpr const char* kBetaRelease = "2.10.0-1";
// The day of the release, YYYY-MM-DD.
inline constexpr const char* kBetaDate = "2026-12-31";
// The notes of this release as plain text, in the form of docs/BETA_RELEASES.md: a line with the name of the group
// ("New", "Easier to use", "Fixed"), then one line "- Title: sentence." per entry.
inline constexpr const char* kReleaseNotes =
    "New\n"
    "- Profiles: keep work and private life apart. Every profile has its own bookmarks, history, sign-ins and settings, and its name stands in the window. Open Profiles in the menu.\n"
    "- Pause downloads: stop a download and continue it later, also after a restart. PEROW notices when the file on the server has changed.\n"
    "- News feeds: follow websites without an account. PEROW lists their new articles on one page and offers to add the feed of the page you are on.\n"
    "- Bookmark tags: give bookmarks words such as #recipes and find them by these words, on the Bookmarks page and in the address bar.\n"
    "- Tidy up your history: select many pages and delete them together, or delete every visit to one website. Shift+Delete removes a suggestion from the address bar.\n"
    "- Search in one place: type @history, @bookmarks or @tabs in the address bar and search only there.\n"
    "- Tabs that reload by themselves: every 30 seconds or up to an hour, and never while you are typing. You can also jump to the top or the end of a page.\n"
    "- Your own scripts: add small programs that change websites, and bookmarklets. They stay off until you turn them on, and never run in Tor or isolated tabs.\n"
    "- Websites as apps: give a website its own window and its own entry in the program menu. If it leads you to another website, PEROW shows its address.\n"
    "\n"
    "Fixed\n"
    "- Privacy and safety: websites can no longer read the name of your PEROW account, and no website can open PEROW's own pages. Deleted history leaves nothing behind.\n"
    "- Everyday use: sending a form without a text field no longer closes PEROW. After Ctrl+T you can type an address at once. PEROW asks its questions in your language.\n";

// A release id as it is kept in config.ini: digits, dots and hyphens, at most 32 characters. Empty is allowed ("none").
inline bool valid_release_id(const std::string& id) {
    return id.size() <= 32 && id.find_first_not_of("0123456789.-") == std::string::npos;
}

}  // namespace horeyeus
