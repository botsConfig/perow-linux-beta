#pragma once
// The rules of the link preview (a link's page in a card over the present one), without GTK (by roman a. s. arco).
// gtk_peek.hpp draws the card.

#include "page_question.hpp"
#include "peek_api.hpp"

#include <cstddef>
#include <string>

namespace horeyeus::peek {

// The card: free rim above and below, and the smallest page area it is offered in.
constexpr int kEdge = 24;
constexpr int kMinWidth = 500, kMinHeight = 350;
constexpr std::size_t kMaxTitle = 300, kMaxAddress = 1000;  // characters shown

// A click or Enter on a link with Alt alone, by the user. Lock keys do not count.
inline bool wants(bool link_clicked, bool user_gesture, unsigned button, unsigned modifiers) {
    constexpr unsigned kShift = 1u << 0, kControl = 1u << 2, kAlt = 1u << 3;  // GdkModifierType
    constexpr unsigned kOthers = (1u << 26) | (1u << 27) | (1u << 28);        // Super, Hyper, Meta
    return link_clicked && user_gesture && button == 1 && (modifiers & (kShift | kControl | kAlt | kOthers)) == kAlt;
}

// ==================== THE ADDRESS ====================
struct Address {
    std::string host;  // with the port; empty when the address is not a website's
    std::string full;  // what is shown: host first, without the scheme
    bool not_secure = false;
};

// `uri` is the address the engine committed to, never words of the page.
inline Address address_of(const std::string& uri) {
    Address a;
    const std::string text = page_question::clean(uri, false, false, uri.size());
    const std::size_t mark = text.find("://");
    std::string scheme = mark == std::string::npos ? std::string() : text.substr(0, mark);
    for (char& c : scheme)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (scheme != "http" && scheme != "https") {
        a.full = page_question::clean(text, false, true, kMaxAddress);
        return a;
    }
    a.not_secure = scheme == "http";
    const std::size_t end = text.find_first_of("/?#\\", mark + 3);
    a.host = text.substr(mark + 3, end == std::string::npos ? std::string::npos : end - mark - 3);
    const std::size_t at = a.host.rfind('@');  // a user name in front can look like a host
    if (at != std::string::npos) a.host.erase(0, at + 1);
    for (char& c : a.host)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    constexpr std::size_t kLongest = page_question::kMaxHost + 6;  // and ":65535"
    if (a.host.size() > kLongest) {  // the end names the website
        std::size_t from = a.host.size() - kLongest;
        while (from < a.host.size() && (static_cast<unsigned char>(a.host[from]) & 0xc0) == 0x80) ++from;
        a.host = "\xE2\x80\xA6" + a.host.substr(from);
    }
    std::string rest = end == std::string::npos ? std::string() : text.substr(end);
    if (rest == "/") rest.clear();
    a.full = page_question::clean(a.host + rest, false, true, kMaxAddress);
    return a;
}

// http and https only, in a page area with room for the card.
inline bool offered(const std::string& url, const Place& place) {
    return !address_of(url).host.empty() && !place.goudp_tab && !place.app_window && !place.split_open &&
           place.width >= kMinWidth && place.height >= kMinHeight;
}

// A shortcut while the card is open: closing the tab closes the card; anything else makes a tab of it first.
inline Next for_action(const std::string& action) { return action == "close_tab" ? Next::Close : Next::AsTab; }

// Ctrl+Enter on the card's line (GDK key values and modifier bits).
inline bool line_key(unsigned keyval, unsigned state) {
    const bool enter = keyval == 0xff0d || keyval == 0xff8d || keyval == 0xfe34;
    return enter && (state & 0x0du) == 0x04u;
}

// Tab or Shift+Tab, without Ctrl or Alt: the key that takes the keyboard from one control to the next.
inline bool tab_key(unsigned keyval, unsigned state) {
    return (keyval == 0xff09 || keyval == 0xfe20) && (state & 0x0cu) == 0;
}

// ==================== ESCAPE ====================
// "field" when what has the keyboard in the page is a text field or a list: Escape is then its own.
inline const char* field_js() {
    return "(function(){var e=document.activeElement;while(e){if(e.shadowRoot&&e.shadowRoot.activeElement){e=e.shadowRoot.activeElement;continue;}"
           "if(e.tagName==='IFRAME'){var d=null;try{d=e.contentDocument&&e.contentDocument.activeElement;}catch(x){}if(d){e=d;continue;}}break;}"
           "return e&&(e.isContentEditable||e.tagName==='TEXTAREA'||e.tagName==='SELECT'||e.tagName==='INPUT'&&"
           "!/^(button|submit|reset|checkbox|radio|range|color|file|image)$/.test(e.type))?'field':'';})()";
}

// ==================== THE CARD'S LINE ====================
struct Line {
    std::string title;    // plain text, never markup; empty while `waiting`
    std::string address;  // the second line
    std::string host;
    bool waiting = false;        // loading and no title yet
    bool host_as_title = false;  // loaded without a title: the host stands in its place
    bool not_secure = false;
};

inline Line line_of(const std::string& title, const std::string& uri, bool loading) {
    const Address a = address_of(uri);
    Line line;
    line.host = a.host;
    line.not_secure = a.not_secure;
    line.address = a.full;
    line.title = page_question::clean(title, false, true, kMaxTitle);
    if (line.title.find_first_not_of(' ') != std::string::npos) return line;
    line.title.clear();
    if (loading) {
        line.waiting = true;
    } else {
        line.host_as_title = !a.host.empty();
        line.title = a.host.empty() ? a.full : a.host;
        line.address.clear();
    }
    return line;
}

// ==================== SIZE ====================
// The margin left and right of the card in a page area `width` wide.
inline int side_margin(int width) {
    if (width < 700) return 16;
    return width > 1184 ? (width - 1120) / 2 : 32;
}

}  // namespace horeyeus::peek
