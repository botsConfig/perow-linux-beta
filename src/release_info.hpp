#pragma once
// Which beta this build is, and what is new in it. This is the one place to edit for a release: the three values below
// change together with the top block of docs/BETA_RELEASES.md, and a test fails when the two differ.

#include <string>

namespace horeyeus {

// "2.9.0-1". Empty means "not a beta build": no beta line and no "What is new" anywhere.
inline constexpr const char* kBetaRelease = "2.9.0-1";
// The day of the release, YYYY-MM-DD.
inline constexpr const char* kBetaDate = "2026-12-31";
// The notes of this release as plain text, in the form of docs/BETA_RELEASES.md: a line with the name of the group
// ("New", "Easier to use", "Fixed"), then one line "- Title: sentence." per entry.
inline constexpr const char* kReleaseNotes =
    "New\n"
    "- Secure connections only: a switch in Settings under Privacy and security. PEROW opens websites with https and asks before it opens one without protection. You can allow a website once or always.\n"
    "- PEROW offers to save your passwords: after you sign in, a bar offers \"Save\" and \"Never for this site\", or \"Update\" when a password has changed. It asks only when the form belongs to the page itself, never in isolated or Tor tabs.\n"
    "- More say about your privacy: PEROW tells websites not to sell or share your data, can hide cookie banners, and can switch the blocking off for a single website that needs it.\n"
    "- Camera, microphone and screen in use: a bar shows which website is using them, with Pause and Stop. \"Block\" in Page info ends it at once.\n"
    "- Highlights: mark text on a page with Ctrl+Alt+G, add a note and a colour, and find everything again on one page. The marks are still there after a restart.\n"
    "- Reading aids for websites: stronger contrast, more space, underlined links, a clear keyboard frame, less motion and a reading line. Single websites can be left alone.\n"
    "- Video and pictures: fill the tab with a video (Ctrl+Alt+V), repeat it or save a picture of it. \"Pictures on this page\" saves the ones you tick.\n"
    "- Find with a list: Ctrl+Alt+J shows every match with its sentence. Click one to jump there.\n"
    "\n"
    "Fixed\n"
    "- Privacy and permissions: \"Block\" now really blocks messages, also after a one-time \"Allow\" and in other windows. \"Strict third-party tracker blocking\" works on Linux now, pop-ups always show their present address, and \"Not secure\" is red.\n"
    "- Settings, languages and safety: a change in one window counts in all of them. German, Spanish, French, Russian and Chinese now cover menus, bars, messages and pages. Your settings survive a power cut, and PEROW no longer closes at the start when the accessibility service of the system does not answer.\n";

// A release id as it is kept in config.ini: digits, dots and hyphens, at most 32 characters. Empty is allowed ("none").
inline bool valid_release_id(const std::string& id) {
    return id.size() <= 32 && id.find_first_not_of("0123456789.-") == std::string::npos;
}

}  // namespace horeyeus
