#pragma once
// Which beta this build is, and what is new in it. This is the one place to edit for a release: the three values below
// change together with the top block of docs/BETA_RELEASES.md, and a test fails when the two differ.

#include <string>

namespace horeyeus {

// "2.11.0-1". Empty means "not a beta build": no beta line and no "What is new" anywhere.
inline constexpr const char* kBetaRelease = "2.11.0-1";
// The day of the release, YYYY-MM-DD.
inline constexpr const char* kBetaDate = "2027-01-01";
// The notes of this release as plain text, in the form of docs/BETA_RELEASES.md: a line with the name of the group
// ("New", "Easier to use", "Fixed"), then one line "- Title: sentence." per entry.
inline constexpr const char* kReleaseNotes =
    "New\n"
    "- Side panel: keep bookmarks, history or your reading list open beside the page, with a search. Open it with the new button in the toolbar.\n"
    "- Downloads at a glance: the download button opens a small list where you can pause, resume and open files. A new download shows it for a moment; you can turn that off in Settings.\n"
    "- Look into a link first: Alt+click a link and its page opens in a card over the one you are reading. Close it with Esc, or keep it as a tab.\n"
    "- What is playing: a button in the toolbar shows which tabs make sound, and pauses or mutes them. A video can go on playing in a corner while you use other tabs.\n"
    "- Tools beside selected text: copy it, search for it, highlight it or share it. Sums and measures are worked out at once.\n"
    "- Sign in with one click: click the name or password field and choose a saved login. Websites get nothing before you choose.\n"
    "- A clearer address bar: suggestions show the icon, title and address of each page, and the last line searches with another search engine.\n"
    "- A start page for your day: date and time, a to-do list, new articles from the websites you follow and, if you like, what to read next.\n"
    "\n"
    "Fixed\n"
    "- Smoother: PEROW now draws as often as your monitor can show, for example 240 times a second instead of 60.\n"
    "- Everyday use: both halves of the split screen start at the same size, the address bar no longer suggests things that have nothing to do with what you typed, and bookmarklets with a name line are accepted.\n"
    "- Questions and messages: the question how a website should open, and the message that you are offline, go away together with their tab.\n";

// A release id as it is kept in config.ini: digits, dots and hyphens, at most 32 characters. Empty is allowed ("none").
inline bool valid_release_id(const std::string& id) {
    return id.size() <= 32 && id.find_first_not_of("0123456789.-") == std::string::npos;
}

}  // namespace horeyeus
