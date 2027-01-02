#pragma once
// The rule of the address bar on macOS: which address it takes while the shown tab loads or changes its address. As on
// Linux the bar always says where the page is, unless the user has typed something into it. Pure logic, no system headers,
// so the unit tests run it on every system.

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::mac_address {

// "scheme://host[:port]" of an address; empty when it names no such place (about:, data:, blob:, plain text).
inline std::string origin_prefix(const std::string& address) {
    const std::string::size_type at = address.find("://");
    if (at == std::string::npos || at == 0) return std::string();
    for (std::string::size_type i = 0; i < at; ++i) {  // only a scheme may stand before it
        const char c = address[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.'))
            return std::string();
    }
    return address.substr(0, address.find_first_of("/?#", at + 3));
}

// May the bar, which reads `shown`, take `now`?
//   typed     - the user has changed the bar's text and is still in the field: it stays.
//   committed - the page of `now` is the one on screen, or the browser chose the address itself. Otherwise a page is only
//               being loaded, or changes its own address: then `now` must be of the site the bar already names, so that a
//               page that is still on screen can never stand under another site's address.
inline bool bar_takes(const std::string& now, const std::string& shown, bool typed, bool committed) {
    if (typed || now.empty() || now == shown) return false;
    if (committed) return true;
    const std::string origin = origin_prefix(now);
    return !origin.empty() && origin == origin_prefix(shown);
}

// Return in the address field opens what the field reads. An input method that composes a word keeps its Return, and
// Return with a modifier is a shortcut of its own.
inline bool enter_opens(bool in_field, bool composing, bool modified) { return in_field && !composing && !modified; }

// What a key does to the open list of suggestions. `code` is macOS's virtual key. Return is not here: enter_opens() says
// when it opens, and SuggestChoice::opens() what. Escape without a list belongs to the field.
enum class ListKey { None, Next, Previous, Close };
inline ListKey list_key(unsigned short code, bool open, bool composing, bool modified) {
    if (!open || composing || modified) return ListKey::None;
    if (code == 125) return ListKey::Next;      // Down
    if (code == 126) return ListKey::Previous;  // Up
    if (code == 53) return ListKey::Close;      // Escape
    return ListKey::None;
}

// The rows of the open list and the one the keys are on. The browser keeps this itself and shows its own list, so what
// Return opens never depends on what a control of the system does first.
struct SuggestChoice {
    std::vector<std::string> rows;
    std::string typed;  // the text the rows were found for
    int row = -1;       // the chosen row; -1: none, the field reads the typed text

    bool open() const { return !rows.empty(); }
    // New rows for `text`: none is chosen.
    void show(std::vector<std::string> found, const std::string& text) {
        rows = std::move(found);
        typed = text;
        row = -1;
    }
    void close() {
        rows.clear();
        typed.clear();
        row = -1;
    }
    // Down (+1) and Up (-1), as in the Linux list: Down runs through the rows and starts again at the first; Up walks back,
    // from the first row into the typed text and from there to the last row. Returns what the field reads now.
    std::string move(int by) {
        const int count = static_cast<int>(rows.size());
        if (count == 0) return typed;
        if (by > 0) row = (row + 1) % count;
        else row = row < 0 ? count - 1 : row - 1;
        return row < 0 ? typed : rows[static_cast<size_t>(row)];
    }
    // The address of row `at`; empty when there is no such row.
    std::string at(int index) const {
        return index >= 0 && static_cast<size_t>(index) < rows.size() ? rows[static_cast<size_t>(index)] : std::string();
    }
    // Return: exactly the chosen row, without one what the field reads.
    std::string opens(const std::string& field) const {
        const std::string chosen = at(row);
        return chosen.empty() ? field : chosen;
    }
};

}  // namespace horeyeus::mac_address
