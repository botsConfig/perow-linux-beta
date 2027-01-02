#pragma once
// Which beta this build is, and what is new in it. This is the one place to edit for a release: the three values below
// change together with the top block of docs/BETA_RELEASES.md, and a test fails when the two differ.

#include <string>

namespace horeyeus {

// "2.12.0-1". Empty means "not a beta build": no beta line and no "What is new" anywhere.
inline constexpr const char* kBetaRelease = "2.12.0-1";
// The day of the release, YYYY-MM-DD.
inline constexpr const char* kBetaDate = "2027-01-02";
// The notes of this release as plain text, in the form of docs/BETA_RELEASES.md: a line with the name of the group
// ("New", "Easier to use", "Fixed"), then one line "- Title: sentence." per entry.
inline constexpr const char* kReleaseNotes =
    "New\n"
    "- Two new looks: \"Ink Night\" and \"Ink Day\", calm colours with one tinted strip. Choose them in Settings under Appearance. More of the new look follows.\n"
    "\n"
    "Fixed\n"
    "- Menus: pointing at an entry with an arrow opens its choices on GNOME. It closed the whole menu before.\n";

// A release id as it is kept in config.ini: digits, dots and hyphens, at most 32 characters. Empty is allowed ("none").
inline bool valid_release_id(const std::string& id) {
    return id.size() <= 32 && id.find_first_not_of("0123456789.-") == std::string::npos;
}

}  // namespace horeyeus
