#pragma once
// The pages of the three-dot menu (by roman a. s. arco): which entry stands on which page, in which order, under which
// group title, with its label, icon, key and condition, and the keyboard rules of the menu. Pure: no GTK.
//
// The program binds an action to each id. Labels are the English texts: pass them through ui_i18n::say(). An entry
// marked dynamic takes its label (and for some, the number of rows) from the program; the label here is the default.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace horeyeus::menu_pages {

// ---- facts about the window, as bits ----
enum Flag : uint32_t {
    kAppWindow        = 1u << 0,   // the window of a website app
    kAppLinksStay     = 1u << 1,   // an app window that refuses web links
    kPasswordManager  = 1u << 2,   // the password manager is on
    kToolbarHidesNav  = 1u << 3,   // minimal toolbar or narrow window: Forward, Home, Command bar are not in it
    kHomeButtonOff    = 1u << 4,   // the Home button of the toolbar is off
    kVimMode          = 1u << 5,
    kAppAddable       = 1u << 6,   // this website can be made an app
    kPlayingNoRoom    = 1u << 7,   // something plays and the toolbar has no room for its button
    kPdfInFront       = 1u << 8,   // the tab shows a PDF with tools
    kAutoplaySite     = 1u << 9,   // a website in a standard tab, Tor off
    kAutofillReady    = 1u << 10,  // autofill on, with an address, and the page is a website
    kPreviousSession  = 1u << 11,  // an autosaved session exists
    kDevBeta          = 1u << 12,
    kHasDevices       = 1u << 13,  // "Your devices" has an action
};

// Shown when every bit of `all` is set, no bit of `none`, and (if `any` is not 0) at least one bit of `any`.
struct Cond {
    uint32_t all = 0, none = 0, any = 0;
    bool holds(uint32_t f) const { return (f & all) == all && (f & none) == 0 && (any == 0 || (f & any) != 0); }
};

enum class Page { First, Tabs, Tools, Library, Privacy, Appearance, Help };
// Tile: the 2-column block. Zoom: one row with the three zoom buttons (kZoomParts). Submenu: opens `opens`.
// Check: a row with a tick (one per installed reskin).
enum class Kind { Row, Tile, Switch, Check, Zoom, Submenu };

struct Entry {
    const char* id;
    Page page;
    const char* group;      // group title, "" for none; on the first page "" too (the gaps come from `block`)
    const char* label;
    const char* icon;       // a name of gtk_icons.hpp, "" for none
    const char* action;     // keymap action whose first combination is the key text, "" for none
    const char* fixed_key;  // a key that is not in the keymap
    Kind kind = Kind::Row;
    Cond cond = {};
    bool dynamic = false;
    int block = 0;          // first page: 0 tiles, 1 rows, 2 submenus and Settings; a gap stands between blocks
    Page opens = Page::First;
};

inline const std::vector<Entry>& entries() {
    using P = Page;
    using K = Kind;
    constexpr Cond always{};
    constexpr Cond not_app{0, kAppWindow, 0};
    constexpr Cond not_stays{0, kAppLinksStay, 0};
    constexpr Cond pm{kPasswordManager, 0, 0};
    static const char* const here = "This page";
    static const char* const share = "Save and share";
    static const char* const fill = "Fill and copy";
    static const std::vector<Entry> all = {
        // ---- first page ----
        {"bookmarks", P::First, "", "Bookmarks", "bookmark", "bookmarks_page", "", K::Tile},
        {"history", P::First, "", "History", "clock", "history", "", K::Tile},
        {"downloads", P::First, "", "Downloads", "download", "downloads", "", K::Tile},
        {"passwords", P::First, "", "Passwords", "key", "", "", K::Tile, pm},
        {"reading_list", P::First, "", "Reading list", "book-open", "reading_list", "", K::Tile},
        {"notes", P::First, "", "Notes", "file-text", "notes", "", K::Tile},

        {"new_tab", P::First, "", "New tab", "plus", "new_tab", "", K::Row, always, false, 1},
        {"isolated_tab", P::First, "", "Isolated tab", "shield", "new_iso_tab", "", K::Row, not_app, false, 1},
        {"tor_tab", P::First, "", "Tor tab", "globe", "new_tor_tab", "", K::Row, not_app, false, 1},
        {"zoom", P::First, "", "Zoom", "zoom-in", "", "", K::Zoom, always, false, 1},
        {"find", P::First, "", "Find in page", "search", "find", "", K::Row, always, false, 1},

        {"sub_tabs", P::First, "", "Tabs and windows", "layout-grid", "", "", K::Submenu, always, false, 2, P::Tabs},
        {"sub_tools", P::First, "", "Page tools", "file-text", "", "", K::Submenu, always, false, 2, P::Tools},
        {"sub_library", P::First, "", "Library", "book-open", "", "", K::Submenu, always, false, 2, P::Library},
        {"sub_privacy", P::First, "", "Privacy", "shield", "", "", K::Submenu, always, false, 2, P::Privacy},
        {"sub_appearance", P::First, "", "Appearance", "sun", "", "", K::Submenu, always, false, 2, P::Appearance},
        {"sub_help", P::First, "", "Help", "circle-help", "", "", K::Submenu, always, false, 2, P::Help},
        {"settings", P::First, "", "Settings", "sliders", "settings", "", K::Row, always, false, 2},

        // ---- Tabs and windows ----
        {"new_window", P::Tabs, "", "New window", "plus", "new_window", ""},
        {"profiles", P::Tabs, "", "Profiles", "user", "", "", K::Row, always, true},
        {"reopen_tab", P::Tabs, "", "Reopen closed tab", "rotate-cw", "reopen_tab", "", K::Row, not_app},
        {"reopen_window", P::Tabs, "", "Reopen closed window", "rotate-cw", "reopen_window", "", K::Row, not_app},
        {"recently_closed", P::Tabs, "", "Recently closed", "clock", "recently_closed", ""},
        {"tab_switcher", P::Tabs, "", "Tab switcher", "layout-grid", "tab_switcher", ""},
        {"all_tabs", P::Tabs, "", "All open tabs", "layout-grid", "tabs_page", "", K::Row, not_app},
        {"your_devices", P::Tabs, "", "Your devices", "devices", "", "", K::Row, {kHasDevices, 0, 0}},
        {"duplicate_tab", P::Tabs, "", "Duplicate tab", "copy", "duplicate_tab", "", K::Row, not_stays},
        {"new_workspace", P::Tabs, "", "New workspace", "layers", "", "", K::Row, not_app},
        {"make_app", P::Tabs, "", "Make this website an app", "globe", "", "", K::Row, {kAppAddable, 0, 0}},
        {"split", P::Tabs, "", "Split screen", "layout-grid", "split", "", K::Switch},
        {"mute", P::Tabs, "", "Mute tab", "volume-x", "mute", "", K::Switch},
        {"playing", P::Tabs, "", "What is playing", "music", "", "", K::Row, {kPlayingNoRoom, 0, 0}},
        {"close_tab", P::Tabs, "", "Close tab", "x", "close_tab", ""},
        {"saved_sessions", P::Tabs, "", "Saved sessions", "layers", "", ""},
        {"restore_session", P::Tabs, "", "Restore previous session", "undo", "", "", K::Row, {kPreviousSession, kAppWindow, 0}},

        // ---- Page tools ----
        {"forward", P::Tools, here, "Forward", "arrow-right", "forward", "", K::Row, {kToolbarHidesNav, 0, 0}},
        {"home", P::Tools, here, "Home", "house", "home", "", K::Row, {0, 0, kToolbarHidesNav | kHomeButtonOff}},
        {"command_bar", P::Tools, here, "Command bar", "terminal", "", "", K::Switch, {kToolbarHidesNav | kVimMode, 0, 0}},
        {"bookmark_page", P::Tools, here, "Bookmark this page", "bookmark", "bookmark", "", K::Row, always, true},
        {"save_reading_list", P::Tools, here, "Save to reading list", "list-plus", "read_later", ""},
        {"stay_signed_in", P::Tools, here, "Stay signed in", "lock", "", "", K::Switch, always, true},
        {"reader", P::Tools, here, "Reader mode", "book-open", "reader", "", K::Switch},
        {"quick_find", P::Tools, here, "Quick find", "search", "palette", ""},
        {"fullscreen", P::Tools, here, "Full screen", "frame", "", "F11"},
        {"zoom_text_only", P::Tools, here, "Zoom text only", "text", "", "", K::Switch},
        {"page_info", P::Tools, here, "Page info", "shield", "page_info", "", K::Row, not_app},
        {"view_source", P::Tools, here, "View page source", "code", "view_source", "", K::Row, not_app},
        {"autoplay", P::Tools, here, "Block autoplay on this site", "play", "", "", K::Row, {kAutoplaySite, 0, 0}, true},
        {"hide_element", P::Tools, here, "Hide an element on this page", "x", "hide_element", ""},

        {"print", P::Tools, share, "Print or save as PDF", "printer", "print", ""},
        {"save_page", P::Tools, share, "Save page as\xE2\x80\xA6", "download", "save_page", ""},
        {"save_pdf", P::Tools, share, "Save as PDF\xE2\x80\xA6", "file-text", "save_pdf", ""},
        {"pdf_tools", P::Tools, share, "PDF tools", "marker", "", "", K::Row, {kPdfInFront, 0, 0}, true},
        {"screenshot_full", P::Tools, share, "Screenshot of the whole page", "camera", "screenshot_full", ""},
        {"screenshot_part", P::Tools, share, "Screenshot of a part", "part", "screenshot_part", ""},
        {"save_offline", P::Tools, share, "Save page for offline reading", "book-open", "", ""},
        {"share_page", P::Tools, share, "Share page\xE2\x80\xA6", "share", "", ""},

        {"fill_password", P::Tools, fill, "Fill password on this page", "key", "", "", K::Row, pm, true},
        {"fill_address", P::Tools, fill, "Fill address form", "file-text", "", "", K::Row, {kAutofillReady, 0, 0}},
        {"copy_text_link", P::Tools, fill, "Copy link to selected text", "copy", "copy_text_link", ""},
        {"print_selection", P::Tools, fill, "Print selection", "printer", "print_selection", ""},
        {"copy_markdown", P::Tools, fill, "Copy page as Markdown", "copy", "copy_markdown", ""},
        {"add_search_keyword", P::Tools, fill, "Add search keyword from the focused search box", "search", "add_search_keyword", ""},

        // ---- Library ----
        {"feeds", P::Library, "", "Feeds", "file-text", "", ""},
        {"ai", P::Library, "", "PEROW AI", "sparkles", "ai_panel", ""},
        {"passkeys", P::Library, "", "Passkeys", "key", "", ""},
        {"extensions", P::Library, "", "Extensions", "layout-grid", "", ""},  // a tile without the password manager
        {"market", P::Library, "", "Extensions and themes market", "puzzle", "", ""},
        {"forum", P::Library, "", "Forum", "comment", "", ""},
        {"open_file", P::Library, "", "Open file\xE2\x80\xA6", "file-text", "open_file", ""},
        {"account", P::Library, "", "Account (sign in)", "user", "", "", K::Row, always, true},

        // ---- Privacy ----
        {"privacy_panel", P::Privacy, "", "Privacy panel", "shield", "", "", K::Switch},
        {"tor_whole", P::Privacy, "", "Tor for the whole browser", "globe", "", "", K::Switch, not_app},
        {"isolate_tabs", P::Privacy, "", "Isolate every new tab", "shield", "", "", K::Switch},
        {"js_blocker", P::Privacy, "", "JavaScript blocker", "terminal", "", "", K::Switch},
        {"site_modes", P::Privacy, "", "Site modes (isolated, Tor, standard)\xE2\x80\xA6", "layers", "", ""},
        {"site_settings", P::Privacy, "", "Site settings (zoom, permissions, user agent)", "sliders", "", ""},
        {"cookies", P::Privacy, "", "Cookie manager", "lock", "", ""},
        {"privacy_report", P::Privacy, "", "Privacy report", "file-text", "", ""},
        {"forget_site", P::Privacy, "", "Forget this site (open a site first)", "trash", "", "", K::Row, always, true},
        {"clear_data", P::Privacy, "", "Delete browsing data\xE2\x80\xA6", "trash", "clear_data", ""},

        // ---- Appearance ----
        {"side_panel", P::Appearance, "", "Side panel", "panel", "", "", K::Switch, not_app},
        {"themes", P::Appearance, "", "Themes and corners", "contrast", "", ""},
        {"toolbar_buttons", P::Appearance, "", "Toolbar buttons", "panel", "", ""},  // opens Settings at #toolbar
        {"reskin", P::Appearance, "", "", "cover", "", "", K::Check, always, true},  // one row per installed reskin
        {"choose_reskins", P::Appearance, "", "Choose reskins\xE2\x80\xA6", "cover", "", ""},
        {"interface_size", P::Appearance, "", "Interface size", "zoom-in", "", ""},  // the percentage stands where a key would
        {"language", P::Appearance, "", "Language", "globe", "", ""},
        {"dev_beta", P::Appearance, "", "Developer beta layouts", "warning", "", "", K::Switch, {kDevBeta, 0, 0}},

        // ---- Help ----
        {"shortcuts", P::Help, "", "Keyboard shortcuts", "keyboard", "", ""},
        {"onboarding", P::Help, "", "Set up PEROW", "sliders", "", ""},
        {"updates", P::Help, "", "Check for updates", "rotate-cw", "", ""},
        {"documentation", P::Help, "", "Documentation", "circle-help", "", "", K::Row, not_stays},
        {"contact", P::Help, "", "Contact and support", "comment", "", "", K::Row, not_stays},
        {"devtools", P::Help, "", "Developer tools", "terminal", "devtools", ""},
        {"config", P::Help, "", "View or edit config", "sliders", "", ""},
        {"pext", P::Help, "", "Extensions (.pext)", "puzzle", "", ""},
        {"about", P::Help, "", "About PEROW", "circle-help", "", "", K::Row, always, true},
    };
    return all;
}

// The buttons of the "zoom" row, left to right: minus, the number (reset), plus.
struct ZoomPart { const char* id; const char* label; const char* icon; const char* action; };
inline constexpr ZoomPart kZoomParts[3] = {
    {"zoom_out", "Zoom out", "minus", "zoom_out"},
    {"zoom_reset", "Reset zoom", "", "zoom_reset"},
    {"zoom_in", "Zoom in", "plus", "zoom_in"},
};

inline const Entry* find(const std::string& id) {
    for (const Entry& e : entries())
        if (id == e.id) return &e;
    return nullptr;
}

// The visible entries of a page, in order; tiles come first. Without the password manager, Extensions leaves the
// Library and takes the tile of Passwords (its kind is then to be read as Tile: see is_tile).
inline std::vector<const Entry*> layout(Page page, uint32_t flags) {
    const bool pm = (flags & kPasswordManager) != 0;
    std::vector<const Entry*> out;
    for (const Entry& e : entries()) {
        if (!pm && std::string(e.id) == "extensions") continue;
        if (e.page != page) continue;
        if (!pm && std::string(e.id) == "passwords") { out.push_back(find("extensions")); continue; }
        if (e.cond.holds(flags)) out.push_back(&e);
    }
    return out;
}
inline bool is_tile(const Entry& e, uint32_t flags) {
    return e.kind == Kind::Tile || (!(flags & kPasswordManager) && std::string(e.id) == "extensions");
}

// The title of a submenu page is the label of the row that opens it; "" for the first page.
inline const Entry* opener(Page page) {
    for (const Entry& e : entries())
        if (e.kind == Kind::Submenu && e.opens == page) return &e;
    return nullptr;
}
inline const char* page_title(Page page) { const Entry* e = opener(page); return e ? e->label : ""; }

// ---- the header of the first page ----
inline constexpr const char* kBackName = "Back to the menu";
inline constexpr const char* kWorkspaceCaption = "Workspace";
inline constexpr const char* kAllWorkspaces = "All workspaces";
inline constexpr std::size_t kMaxDots = 6;
inline bool has_header(std::size_t workspaces) { return workspaces >= 2; }

// ---- keyboard ----
// The focusable things of a page in one list: first `tiles` tiles in 2 columns, then rows; `count` in all. On a
// submenu page the way back is index 0 and `tiles` is 0.
enum class Key { Up, Down, Left, Right, Enter, Escape };
enum class Act { None, Focus, Activate, Open, Back, Close };
struct Step { Act act; int index; };

inline int next_focus(int i, int tiles, int count, Key key) {
    if (count <= 0) return -1;
    if (i < 0 || i >= count) return 0;
    const bool tile = i < tiles;
    switch (key) {
    case Key::Left:  return tile && i % 2 == 1 ? i - 1 : i;
    case Key::Right: return tile && i % 2 == 0 && i + 1 < tiles ? i + 1 : i;
    case Key::Up:
        if (tile) return i >= 2 ? i - 2 : count - 1;
        if (tiles > 0 && i == tiles) return (tiles - 1) / 2 * 2;
        return i > 0 ? i - 1 : count - 1;
    case Key::Down:
        if (!tile) return (i + 1) % count;
        if (i + 2 < tiles) return i + 2;
        if (i / 2 < (tiles - 1) / 2) return tiles - 1;  // a last row with one tile
        return tiles < count ? tiles : i % 2;
    default: return i;
    }
}

// What a key does with the focus on index i. `on_submenu`: that row opens a submenu.
inline Step on_key(Key key, int i, int tiles, int count, bool in_submenu, bool on_submenu) {
    if (key == Key::Escape) return {in_submenu ? Act::Back : Act::Close, i};
    if (key == Key::Enter) {
        if (in_submenu && i == 0) return {Act::Back, i};
        return {on_submenu ? Act::Open : Act::Activate, i};
    }
    if (key == Key::Right && on_submenu) return {Act::Open, i};
    if (key == Key::Left && in_submenu) return {Act::Back, i};
    const int next = next_focus(i, tiles, count, key);
    return {next == i ? Act::None : Act::Focus, next};
}

// Where the focus goes after Back: the row of `ids` (the first page as shown) that opened `left`.
inline int back_focus(const std::vector<const Entry*>& first_page, Page left) {
    for (std::size_t i = 0; i < first_page.size(); ++i)
        if (first_page[i]->kind == Kind::Submenu && first_page[i]->opens == left) return static_cast<int>(i);
    return 0;
}

// The first code point of a UTF-8 text, in lower case (Latin, Latin-1, Greek, Cyrillic); 0 for "".
inline uint32_t fold_cp(uint32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    if (c >= 0x391 && c <= 0x3AB && c != 0x3A2) return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    return c;
}
inline uint32_t first_letter(const std::string& s) {
    if (s.empty()) return 0;
    const auto b = static_cast<unsigned char>(s[0]);
    const int more = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : b >= 0xC0 ? 1 : 0;
    uint32_t c = more ? b & (0x3Fu >> more) : b;
    for (int k = 1; k <= more && static_cast<std::size_t>(k) < s.size(); ++k)
        c = (c << 6) | (static_cast<unsigned char>(s[static_cast<std::size_t>(k)]) & 0x3Fu);
    return fold_cp(c);
}

// The next entry after `current` whose shown label begins with the typed letter, around the end; -1 if there is none.
// `labels` are the texts as shown (translated); give "" for an item that letters do not reach.
inline int jump_to_letter(const std::vector<std::string>& labels, int current, uint32_t typed) {
    const int n = static_cast<int>(labels.size());
    if (n == 0 || typed <= 0x20) return -1;
    const int from = current >= 0 && current < n ? current : -1;
    for (int k = 1; k <= n; ++k) {
        const int i = (from + k) % n;
        if (first_letter(labels[static_cast<std::size_t>(i)]) == fold_cp(typed)) return i;
    }
    return -1;
}

}  // namespace horeyeus::menu_pages
