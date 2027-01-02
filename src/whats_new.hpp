#pragma once
// "What is new": the notes of this beta (release_info.hpp) as the card on the About page and the card on the start page
// after an update. Strings only: nothing here reads a file, saves a setting or uses the network.

#include "config.hpp"
#include "keybinds.hpp"
#include "page_art.hpp"
#include "release_info.hpp"
#include "text_util.hpp"

#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::whats_new {

struct Note {
    std::string title, sentence;
};
struct NoteGroup {
    std::string name;
    std::vector<Note> entries;
};

constexpr size_t kShownEntries = 14;  // the About page keeps the rest behind "Show all"
constexpr size_t kHomeEntries = 3;    // titles named on the start page

namespace detail {

inline std::string esc(const std::string& s) { return escape_html(s); }

inline std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

}  // namespace detail

// A line "- Title: sentence." is an entry, any other line with text names the group of the entries after it. The first
// colon followed by a space separates title and sentence (the colon of an address is not followed by one); without it
// the whole line is the title. Markdown backquotes are removed. Groups without entries are left out. The sentence is shown
// on its own line, so it begins with a capital (ASCII); a command in backquotes or a quote in front stays as written.
inline std::vector<NoteGroup> parse_notes(const std::string& text) {
    std::vector<NoteGroup> groups;
    std::istringstream in(text);
    std::string heading = "New";
    bool open = false;  // the last group belongs to `heading`
    for (std::string raw; std::getline(in, raw);) {
        std::string line;
        for (const char c : raw)
            if (c != '`') line += c;
        line = detail::trimmed(line);
        if (line.empty()) continue;
        if (line.compare(0, 2, "- ") != 0) {
            heading = line;
            open = false;
            continue;
        }
        const std::string entry = detail::trimmed(line.substr(2));
        if (entry.empty()) continue;
        if (!open) {
            groups.push_back({heading, {}});
            open = true;
        }
        const size_t colon = entry.find(": ");
        if (colon == std::string::npos) {
            groups.back().entries.push_back({entry, ""});
            continue;
        }
        std::string sentence = detail::trimmed(entry.substr(colon + 2));
        const size_t written = raw.find(": "), at = written == std::string::npos ? written : raw.find_first_not_of(" \t", written + 2);
        const bool command = at != std::string::npos && raw[at] == '`';
        if (!command && !sentence.empty() && sentence[0] >= 'a' && sentence[0] <= 'z') sentence[0] = static_cast<char>(sentence[0] - 'a' + 'A');
        groups.back().entries.push_back({detail::trimmed(entry.substr(0, colon)), sentence});
    }
    return groups;
}

// The notes without the entries of these titles: what a release brought to another system only.
inline std::string without_entries(const std::string& notes, const std::vector<std::string>& titles) {
    std::istringstream in(notes);
    std::string out;
    for (std::string line; std::getline(in, line);) {
        bool drop = false;
        for (const std::string& title : titles) drop = drop || line.rfind("- " + title + ":", 0) == 0;
        if (!drop) out += line + "\n";
    }
    return out;
}

// The entries of this release that promise something the Windows build does not have.
inline std::vector<std::string> missing_on_windows() {
    // The address bar's list there shows no icons or "Search with" line, and there is no offline message (half of what
    // "Questions and messages" says).
    std::vector<std::string> titles = {"A clearer address bar", "Questions and messages"};
    // The list of tabs that make sound and the corner video: there once the build has the corner's action.
    if (!keybinds::find_action("video_corner")) titles.push_back("What is playing");
    return titles;
}

// What the cards of this build say.
// The notes as macOS has them: its address bar list is the system's plain one, there is no offline message, and the
// frame rate fix belongs to the Linux engine. Alt is the Option key there.
inline std::string notes_for_mac(const std::string& notes) {
    std::string out = without_entries(notes, {"A clearer address bar", "Questions and messages", "Smoother"});
    for (size_t at = out.find("Alt+click"); at != std::string::npos; at = out.find("Alt+click", at)) out.replace(at, 9, "Option+click");
    return out;
}
inline std::string notes_here() {
#if defined(_WIN32)
    return without_entries(kReleaseNotes, missing_on_windows());
#elif defined(__APPLE__)
    return notes_for_mac(kReleaseNotes);
#else
    return kReleaseNotes;
#endif
}

// "2026-12-27" -> "27 December 2026"; "" for anything that is not a date.
inline std::string date_text(const std::string& iso) {
    if (iso.size() != 10 || iso[4] != '-' || iso[7] != '-') return "";
    for (const size_t i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (iso[i] < '0' || iso[i] > '9') return "";
    auto two = [&](size_t at) { return (iso[at] - '0') * 10 + (iso[at + 1] - '0'); };
    const int year = two(0) * 100 + two(2), month = two(5), day = two(8);
    static const char* const kMonths[] = {"January", "February", "March", "April", "May", "June",
                                          "July", "August", "September", "October", "November", "December"};
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (year < 1 || month < 1 || month > 12) return "";
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (day < 1 || day > kDays[month - 1] + (month == 2 && leap ? 1 : 0)) return "";
    return std::to_string(day) + " " + kMonths[month - 1] + " " + std::to_string(year);
}

// "Beta release 2.6.4-2, 27 December 2026", without the date when it is unknown; "" when this is not a beta build.
inline std::string release_line(const std::string& id = kBetaRelease, const std::string& date = kBetaDate) {
    if (id.empty()) return "";
    const std::string day = date_text(date);
    return "Beta release " + id + (day.empty() ? "" : ", " + day);
}

// True when the release `id` has not been seen yet; `seen` is what config.ini keeps.
inline bool should_announce(const std::string& id, const std::string& seen) { return !id.empty() && id != seen; }
inline bool should_announce(const UserConfig& cfg) { return should_announce(kBetaRelease, cfg.release_seen); }

// The About page card for the release `id` with these notes; "" without an id or without entries.
inline std::string about_card_for(const std::string& id, const std::string& notes, bool beta = true) {
    const std::vector<NoteGroup> groups = parse_notes(notes);
    if (id.empty() || groups.empty()) return "";
    size_t total = 0;
    for (const NoteGroup& g : groups) total += g.entries.size();
    std::ostringstream out;
    out << "<style>.wn-list{list-style:none;margin:0;padding:0;gap:12px 24px;grid-template-columns:repeat(2,minmax(0,1fr))}"
        << "@media(max-width:600px){.wn-list{grid-template-columns:minmax(0,1fr)}}</style>"
        << "<section class=\"card\" id=\"whats-new\"><h2>What is new in " << (beta ? "beta " : "") << detail::esc(beta ? id : id.substr(0, id.find('-'))) << "</h2>";
    size_t at = 0;
    for (const NoteGroup& g : groups) {
        const char* group_hidden = at >= kShownEntries ? " hidden" : "";  // nothing of the group is in the first part
        out << "<h3 class=\"muted\" style=\"margin:16px 0 8px\"" << group_hidden << ">" << detail::esc(g.name)
            << "</h3><ul class=\"grid-2 wn-list\"" << group_hidden << ">";
        for (const Note& n : g.entries) {
            out << "<li";
            if (at == kShownEntries) out << " tabindex=\"-1\"";  // "Show all" puts the focus here
            if (at >= kShownEntries) out << " hidden";
            out << "><span class=\"row-title\">" << detail::esc(n.title) << "</span>";
            if (!n.sentence.empty()) out << "<span class=\"row-desc\">" << detail::esc(n.sentence) << "</span>";
            out << "</li>";
            ++at;
        }
        out << "</ul>";
    }
    if (total > kShownEntries)
        out << "<button type=\"button\" class=\"btn btn-sm\" id=\"wn-all\" style=\"margin-top:16px\" aria-expanded=\"false\" "
               "onclick=\"wnAll(this)\">Show all "
            << total << "</button>";
    out << "</section>";
    return out.str();
}

inline std::string about_card_html(const UserConfig&) { return about_card_for(kBetaRelease, notes_here(), false); }

// The About page's part of the script: "Show all", and once it has loaded the note that this release was seen.
inline std::string about_script(const UserConfig& cfg) {
    std::string out =
        "function wnAll(b){const c=document.getElementById('whats-new'),f=c.querySelector('li[hidden]');"
        "c.querySelectorAll('[hidden]').forEach(function(x){x.hidden=false;});b.remove();if(f)f.focus();}";
    if (should_announce(cfg))
        out += "window.addEventListener('load',function(){post('cfg_release_seen:" + std::string(kBetaRelease) + "');});";
    return out;
}

// The start page card for the release `id`; it has the look of the other start page cards. "Hide this card" saves the
// release as seen, removes the card and moves the focus to the search field.
inline std::string home_card_for(const std::string& id, const std::string& notes, bool beta = true) {
    if (id.empty()) return "";
    const std::string safe = detail::esc(id);
    std::ostringstream out;
    out << "<details class=\"card\" id=\"home-news\" open><summary>PEROW was updated</summary>"
        << "<div class=\"row\" style=\"flex-wrap:wrap\"><span class=\"row-ico\" aria-hidden=\"true\">" << art::icon("wand")
        << "</span><div class=\"grow\"><span class=\"row-title\">You now have " << (beta ? "beta " : "") << (beta ? safe : detail::esc(id.substr(0, id.find('-')))) << ".</span>";
    size_t named = 0;
    for (const NoteGroup& g : parse_notes(notes))
        for (const Note& n : g.entries)
            if (named < kHomeEntries) {
                out << "<span class=\"row-desc\">" << detail::esc(n.title) << "</span>";
                ++named;
            }
    out << "</div><div class=\"row-ctl\"><a class=\"btn btn-primary\" href=\"perow://about/#whats-new\">See what is new</a>"
           "</div></div><div class=\"row\"><span class=\"row-desc\">You can read it again on the About page.</span>"
           "<button type=\"button\" class=\"btn btn-ghost btn-sm\" id=\"news-hide\" onclick=\"post('cfg_release_seen:"
        << safe
        << "');this.closest('details').remove();const q=document.getElementById('q');if(q)q.focus();\">Hide this card</button>"
           "</div></details>";
    return out.str();
}

// "" when the card is not due.
inline std::string home_card_html(const UserConfig& cfg) {
    return should_announce(cfg) ? home_card_for(kBetaRelease, notes_here(), false) : std::string();
}

// For a profile from before the new look, asked once: the program sets the look or remembers the answer.
inline std::string new_look_card_html() {
    const std::string gone = "this.closest('details').remove();const q=document.getElementById('q');if(q)q.focus();";
    return "<details class=\"card\" id=\"home-look\" open><summary>PEROW has a new look</summary><div class=\"row\" style=\"flex-wrap:wrap\">"
           "<div class=\"grow\"><span class=\"row-desc\">New colours, a calmer tab strip and a shorter toolbar. Your theme and your buttons stayed as they were.</span></div>"
           "<div class=\"row-ctl\"><button type=\"button\" class=\"btn btn-primary\" onclick=\"post('look-new');" + gone + "\">Use the new look</button>"
           "<button type=\"button\" class=\"btn\" onclick=\"post('look-dismiss');" + gone + "\">Keep mine</button></div></div></details>";
}

}  // namespace horeyeus::whats_new
