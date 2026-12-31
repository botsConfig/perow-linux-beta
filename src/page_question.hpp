#pragma once
// The questions of pages (alert, confirm, prompt, "leave this page?") in PEROW's own box: texts and rules (by roman
// a. s. arco). No GTK here; gtk_page_question.hpp draws the box.
//
//  * The title names who asks: PEROW for its own pages, else the host of the address the view committed to. Never words
//    of the page.
//  * The page's message is shown as plain text, without control and direction characters, and at most 2000 characters.
//  * A website that asks again and again can be told to stop until the next page is loaded.

#include <cstddef>
#include <string>

namespace horeyeus::page_question {

// The numbers of WebKitScriptDialogType.
enum class Kind { Alert = 0, Confirm = 1, Prompt = 2, BeforeUnload = 3 };

constexpr std::size_t kMaxText = 2000;  // characters of a message or a prompt's text
constexpr std::size_t kMaxHost = 253;   // bytes of a host name

// ==================== TEXT OF THE PAGE ====================
namespace detail {

// The next code point of UTF-8 text at `i`, which moves past it. -1 for bytes that are not UTF-8 (one byte is skipped).
inline long next_point(const std::string& s, std::size_t& i) {
    const unsigned char first = static_cast<unsigned char>(s[i++]);
    if (first < 0x80) return first;
    const int more = first >= 0xc2 && first <= 0xdf ? 1 : (first & 0xf0) == 0xe0 ? 2 : first >= 0xf0 && first <= 0xf4 ? 3 : 0;
    if (!more || s.size() - i < static_cast<std::size_t>(more)) return -1;
    long point = first & (0x3f >> more);
    for (int k = 0; k < more; ++k) {
        const unsigned char c = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
        if ((c & 0xc0) != 0x80) return -1;
        point = (point << 6) | (c & 0x3f);
    }
    if ((more == 2 && (point < 0x800 || (point >= 0xd800 && point <= 0xdfff))) || (more == 3 && (point < 0x10000 || point > 0x10ffff)))
        return -1;
    i += static_cast<std::size_t>(more);
    return point;
}

// Characters that change the direction the text around them is read in.
inline bool direction(long p) {
    return p == 0x061c || p == 0x200e || p == 0x200f || (p >= 0x202a && p <= 0x202e) || (p >= 0x2066 && p <= 0x2069);
}

}  // namespace detail

// Text of a page without control and direction characters, at most `limit` characters. With `lines`, line breaks stay
// (every kind as "\n"); without, they become spaces, as tabs do. With `dots`, cut text ends in an ellipsis.
inline std::string clean(const std::string& text, bool lines, bool dots, std::size_t limit = kMaxText) {
    std::string out;
    std::size_t count = 0, last = 0;  // characters taken, and where the last one starts
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t from = i;
        long p = detail::next_point(text, i);
        if (p == '\r' && i < text.size() && text[i] == '\n') continue;
        std::string piece;
        if (p == '\n' || p == '\r' || p == 0x2028 || p == 0x2029) piece = lines ? "\n" : " ";
        else if (p == '\t') piece = " ";
        else if (p < 0x20 || (p >= 0x7f && p <= 0x9f) || detail::direction(p)) continue;
        else piece = text.substr(from, i - from);
        if (count == limit) {
            if (dots && limit) out.replace(last, std::string::npos, "\xE2\x80\xA6");
            return out;
        }
        last = out.size();
        out += piece;
        ++count;
    }
    return out;
}

// ==================== WHO ASKS ====================
inline bool own_page(const std::string& uri) { return uri.rfind("perow://", 0) == 0; }

// The host of an address, in small letters, without user name and port. Empty when the address has none.
inline std::string host_of(const std::string& uri) {
    const std::size_t mark = uri.find("://");
    if (mark == std::string::npos || mark == 0 || uri.rfind("file:", 0) == 0) return {};
    for (std::size_t i = 0; i < mark; ++i) {
        const char c = uri[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.'))
            return {};  // "blob:https://..." and the like
    }
    const std::size_t end = uri.find_first_of("/?#\\", mark + 3);
    std::string host = uri.substr(mark + 3, end == std::string::npos ? std::string::npos : end - mark - 3);
    const std::size_t at = host.rfind('@');
    if (at != std::string::npos) host.erase(0, at + 1);
    const std::size_t close = !host.empty() && host[0] == '[' ? host.find(']') : std::string::npos;
    const std::size_t colon = host.find(':', close == std::string::npos ? 0 : close);
    if (colon != std::string::npos) host.erase(colon);
    host = clean(host, false, false, host.size());
    for (char& c : host)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (host.size() > kMaxHost) {  // the end names the website
        std::size_t from = host.size() - kMaxHost;
        while (from < host.size() && (static_cast<unsigned char>(host[from]) & 0xc0) == 0x80) ++from;
        host = "\xE2\x80\xA6" + host.substr(from);
    }
    return host;
}

// The title of the box, in English, for ui_i18n::say(). `committed` is the address of the page the view shows.
inline std::string title(const std::string& committed) {
    if (own_page(committed)) return "PEROW asks";
    const std::string host = host_of(committed);
    return host.empty() ? "This page says" : host + " says";
}

// ==================== WHAT IS SHOWN ====================
// A page does not choose the words of "leave this page?".
inline const char* leave_words() { return "Leave this page? What you typed there may be lost."; }
inline const char* silence_words() { return "Do not let this page ask again"; }

// The message of the box. For BeforeUnload it is leave_words(), still to be translated; else the page's own text.
inline std::string message(Kind kind, const std::string& text) {
    return kind == Kind::BeforeUnload ? std::string(leave_words()) : clean(text, true, true);
}

inline const char* main_button(Kind kind) { return kind == Kind::BeforeUnload ? "Leave" : "OK"; }
inline const char* other_button(Kind kind) {  // nullptr: there is none
    return kind == Kind::Alert ? nullptr : kind == Kind::BeforeUnload ? "Stay" : "Cancel";
}

// ==================== THE ANSWER ====================
struct Reply {
    bool set_confirmed = false;  // call confirm_set_confirmed with `confirmed`
    bool confirmed = false;      // confirm: yes; beforeunload: leave
    bool set_text = false;       // call prompt_set_text; without it the page gets null
};

inline Reply reply(Kind kind, bool main_pressed) {
    Reply r;
    r.set_confirmed = kind == Kind::Confirm || kind == Kind::BeforeUnload;
    r.confirmed = r.set_confirmed && main_pressed;
    r.set_text = kind == Kind::Prompt && main_pressed;
    return r;
}

// A page told to stop asking: no to everything, and it can be left.
inline Reply silenced(Kind kind) { return reply(kind, kind == Kind::BeforeUnload); }

// The questions of one view since its last page load.
struct Repeat {
    int asked = 0;
    bool silent = false;

    struct Ask {
        bool answer_now;  // no box: answer with silenced()
        bool offer;       // the box has the tick box "Do not let this page ask again"
    };
    Ask ask(bool website) {
        if (silent) return {true, false};
        if (asked < 2) ++asked;
        return {false, website && asked >= 2};
    }
    void silence() { silent = true; }
    void new_load() { asked = 0; silent = false; }
};

// ==================== KEYBOARD ====================
constexpr long long kKeyGraceUs = 300 * 1000;  // a key that was on its way when the box appeared presses nothing

enum class Focus {
    Elsewhere,  // address bar, another page, ...
    Page,       // the page that asks
    Entry,      // the text field of the box
    Tick,       // its tick box
    Button,     // one of its buttons
};

enum class Key {
    NotMine,   // the window's shortcuts go on
    ToWidget,  // the widget of the box gets it, no shortcut of the window
    Swallow,
    Cancel,
    Main,      // the main button
    Press,     // the button that has the focus
    Next,      // the next stop inside the box
    Previous,
};

// `keyval` is the GDK key value.
inline Key key(unsigned keyval, bool ctrl_or_alt, bool shift, Focus focus, long long age_us) {
    if (focus == Focus::Elsewhere || ctrl_or_alt) return Key::NotMine;
    const bool fresh = age_us < kKeyGraceUs;
    if (keyval == 0xff1b) return fresh ? Key::Swallow : Key::Cancel;  // Escape
    if (keyval == 0xff0d || keyval == 0xff8d || keyval == 0xfe34) {   // Return, keypad Enter, ISO Enter
        if (fresh) return Key::Swallow;
        return focus == Focus::Button ? Key::Press : Key::Main;
    }
    if ((keyval == 0x20 || keyval == 0xff80) && (focus == Focus::Button || focus == Focus::Tick)) {  // Space
        if (fresh) return Key::Swallow;
        return focus == Focus::Button ? Key::Press : Key::ToWidget;
    }
    if (focus == Focus::Page) return Key::NotMine;
    if (keyval == 0xff09 || keyval == 0xfe20) return shift || keyval == 0xfe20 ? Key::Previous : Key::Next;  // Tab
    if (keyval >= 0xffbe && keyval <= 0xffe0) return Key::NotMine;  // F1 ... F35
    return Key::ToWidget;
}

}  // namespace horeyeus::page_question
