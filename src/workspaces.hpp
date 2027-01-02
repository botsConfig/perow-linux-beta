// Data model for workspaces (named sets of tabs in one window): pure C++, no GTK, builds on every system.
//
// Rules
//  - There is always at least one workspace and at most kMax. Ids are positive and never reused within one instance.
//  - The name "" is the built-in name Main; the UI translates it.
//  - A tab that was never assigned belongs to the current workspace (of()); tabs() counts assigned tabs only.
//  - `used` grows each time a workspace is made current; previous() picks the one used last.
//
// Persistence: names may hold any bytes, so they are hex-coded ("-" = empty). Tab ids change between runs, so the text
// stores the tab's position in the saved session (serialize_by_position() / parse_by_position()).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace horeyeus::workspaces {

constexpr size_t kMax = 12;
constexpr size_t kNameChars = 40;
constexpr int kColours = 5;

struct Workspace {
    int id = 0;
    std::string name;       // "" = the built-in name Main, translated by the UI
    int colour = 0;
    uint64_t selected = 0;  // tab shown last here, 0 none
    int64_t used = 0;       // counter, 0 never
};

// A name as typed, safe to keep: control characters and line breaks become a space, invalid UTF-8 is dropped, the ends
// are trimmed and at most kNameChars characters stay. Markup stays as typed (the UI escapes it).
inline std::string clean_name(const std::string& in) {
    std::string out;
    size_t chars = 0;
    for (size_t i = 0; i < in.size() && chars < kNameChars;) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        const size_t n = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        if (n == 0 || i + n > in.size()) { ++i; continue; }
        uint32_t cp = n == 1 ? c : c & (0x7Fu >> n);
        size_t k = 1;
        for (; k < n; ++k) {
            const unsigned char t = static_cast<unsigned char>(in[i + k]);
            if ((t & 0xC0) != 0x80) break;
            cp = (cp << 6) | (t & 0x3Fu);
        }
        // Broken off, overlong, a surrogate or past the last code point: drop the first byte and look again.
        if (k < n || (n == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) || (n == 4 && (cp < 0x10000 || cp > 0x10FFFF))) {
            ++i;
            continue;
        }
        const bool blank = cp <= 0x20 || (cp >= 0x7F && cp <= 0x9F) || cp == 0x2028 || cp == 0x2029;
        if (!blank) out.append(in, i, n);
        else if (!out.empty()) out.push_back(' ');
        if (!blank || !out.empty()) ++chars;
        i += n;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// The tab to show when a workspace is opened: the index of `selected` among its tabs, else the first.
inline size_t tab_to_select(const std::vector<uint64_t>& tabs_of_ws, uint64_t selected) {
    for (size_t i = 0; i < tabs_of_ws.size(); ++i)
        if (tabs_of_ws[i] == selected) return i;
    return 0;
}

class Workspaces {
public:
    Workspaces() { list_.push_back(Workspace{1, "", 0, 0, 0}); }

    const std::vector<Workspace>& list() const { return list_; }
    size_t count() const { return list_.size(); }
    int current() const { return current_; }
    const Workspace* find(int id) const {
        const size_t i = index_of(id);
        return i < list_.size() ? &list_[i] : nullptr;
    }
    // count() for an unknown id.
    size_t index_of(int id) const {
        size_t i = 0;
        while (i < list_.size() && list_[i].id != id) ++i;
        return i;
    }
    bool can_add() const { return list_.size() < kMax; }

    // The new id, or 0 when full. The current workspace does not change.
    int add(const std::string& name) {
        if (!can_add()) return 0;
        size_t uses[kColours] = {};
        for (const Workspace& w : list_) ++uses[w.colour];
        const int colour = static_cast<int>(std::min_element(uses, uses + kColours) - uses);
        list_.push_back(Workspace{next_id_, clean_name(name), colour, 0, 0});
        return next_id_++;
    }

    // The number for a new "Workspace n": the smallest from 2 on that no name ends in.
    int next_number() const {
        for (int n = 2;; ++n) {
            const std::string end = " " + std::to_string(n);
            const bool taken = std::any_of(list_.begin(), list_.end(), [&](const Workspace& w) {
                return w.name.size() >= end.size() && w.name.compare(w.name.size() - end.size(), end.size(), end) == 0;
            });
            if (!taken) return n;
        }
    }

    bool rename(int id, const std::string& name) {
        Workspace* w = edit(id);
        const std::string clean = clean_name(name);
        if (!w || clean.empty()) return false;
        w->name = clean;
        return true;
    }

    bool set_colour(int id, int colour) {
        Workspace* w = edit(id);
        if (!w) return false;
        w->colour = known_colour(colour);
        return true;
    }

    // Move or forget its tabs first; any that are left go to the first remaining workspace.
    bool remove(int id) {
        const size_t i = index_of(id);
        if (list_.size() < 2 || i >= list_.size()) return false;
        const int back = id == current_ ? previous(id) : 0;
        list_.erase(list_.begin() + static_cast<std::ptrdiff_t>(i));
        for (auto& t : tab_ws_)
            if (t.second == id) t.second = list_.front().id;
        if (back) set_current(back);
        return true;
    }

    // Undo of the removal of an empty workspace: same id, same place.
    bool put_back(const Workspace& workspace, size_t index) {
        if (!can_add() || workspace.id < 1 || workspace.id >= next_id_ || find(workspace.id)) return false;
        Workspace w = workspace;
        w.name = clean_name(w.name);
        w.colour = known_colour(w.colour);
        w.selected = 0;
        list_.insert(list_.begin() + static_cast<std::ptrdiff_t>(std::min(index, list_.size())), w);
        return true;
    }

    void set_current(int id) {
        Workspace* w = edit(id);
        if (!w) return;
        current_ = id;
        w->used = ++clock_;
    }

    int of(uint64_t tab) const {
        const auto it = tab_ws_.find(tab);
        return it == tab_ws_.end() ? current_ : it->second;
    }
    void assign(uint64_t tab, int id) {
        if (tab && find(id)) tab_ws_[tab] = id;
    }
    void forget(uint64_t tab) {
        tab_ws_.erase(tab);
        for (Workspace& w : list_)
            if (w.selected == tab) w.selected = 0;
    }
    void set_selected(int id, uint64_t tab) {
        if (Workspace* w = edit(id)) w->selected = tab;
    }
    size_t tabs(int id) const {
        return static_cast<size_t>(std::count_if(tab_ws_.begin(), tab_ws_.end(), [id](const auto& t) { return t.second == id; }));
    }

    // The workspace used last other than `id`, one with tabs before an empty one; 0 when there is no other.
    int previous(int id) const {
        const Workspace* best = nullptr;
        bool best_has = false;
        for (const Workspace& w : list_) {
            if (w.id == id) continue;
            const bool has = tabs(w.id) > 0;
            if (!best || (has && !best_has) || (has == best_has && w.used > best->used)) {
                best = &w;
                best_has = has;
            }
        }
        return best ? best->id : 0;
    }

    // `delta` places from the current one in list order, wrapping around.
    int neighbour(int delta) const {
        const long long n = static_cast<long long>(list_.size());
        const long long at = (static_cast<long long>(index_of(current_)) + delta % n + n) % n;
        return list_[static_cast<size_t>(at)].id;
    }

    // Place of the workspace's block in the tab strip: the current one first, then list order. Unknown: behind all.
    size_t rank(int id) const { return id == current_ ? 0 : 1 + index_of(id); }

    // `order` is the saved session's tabs; a tab's position in it stands for the tab.
    std::string serialize_by_position(const std::vector<uint64_t>& order) const {
        std::string out = std::string(kHeader) + "\n" + std::to_string(order.size()) + "\n" + std::to_string(list_.size()) + "\n";
        for (const Workspace& w : list_) {
            const auto at = std::find(order.begin(), order.end(), w.selected);
            const long long pos = w.selected && at != order.end() ? static_cast<long long>(at - order.begin()) : -1;
            out += (w.name.empty() ? std::string("-") : hex_encode(w.name)) + " " + std::to_string(w.colour) + " " +
                   std::to_string(pos) + "\n";
        }
        out += std::to_string(index_of(current_)) + "\n";
        for (size_t i = 0; i < order.size(); ++i) out += std::to_string(i) + " " + std::to_string(index_of(of(order[i]))) + "\n";
        return out;
    }

    // Stored position p is attached to new_order[p]; 0 there is a tab that did not open. Damaged text gives one default
    // workspace that holds every tab.
    static Workspaces parse_by_position(const std::string& text, const std::vector<uint64_t>& new_order) {
        Workspaces out;
        if (out.read(text, new_order)) return out;
        Workspaces fallback;
        for (const uint64_t t : new_order) fallback.assign(t, 1);
        return fallback;
    }

private:
    static constexpr const char* kHeader = "WS1";
    static constexpr size_t kMaxText = 256 * 1024;

    std::vector<Workspace> list_;
    std::unordered_map<uint64_t, int> tab_ws_;
    int current_ = 1;
    int next_id_ = 2;
    int64_t clock_ = 0;

    Workspace* edit(int id) {
        const size_t i = index_of(id);
        return i < list_.size() ? &list_[i] : nullptr;
    }
    static int known_colour(int colour) { return colour >= 0 && colour < kColours ? colour : 0; }

    static std::string hex_encode(const std::string& s) {
        static const char* digits = "0123456789abcdef";
        std::string out;
        for (const unsigned char c : s) {
            out.push_back(digits[c >> 4]);
            out.push_back(digits[c & 15]);
        }
        return out;
    }
    static int hex_val(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    }
    static bool hex_decode(const std::string& in, std::string& out) {
        if (in.empty() || in.size() % 2) return false;
        for (size_t i = 0; i < in.size(); i += 2) {
            const int hi = hex_val(in[i]), lo = hex_val(in[i + 1]);
            if (hi < 0 || lo < 0) return false;
            out.push_back(static_cast<char>(hi * 16 + lo));
        }
        return true;
    }
    // A whole field of decimal digits; large values stop at kMaxText, which no valid count or position reaches.
    static bool number(const std::string& s, size_t& out) {
        if (s.empty()) return false;
        out = 0;
        for (const char c : s) {
            if (c < '0' || c > '9') return false;
            out = std::min(kMaxText, out * 10 + static_cast<size_t>(c - '0'));
        }
        return true;
    }

    // Fills a default instance from the text; false when anything is wrong with it.
    bool read(const std::string& text, const std::vector<uint64_t>& order) {
        if (text.size() > kMaxText) return false;
        size_t start = 0;
        // Every line ends in a newline, so a file that was cut off is noticed.
        const auto line = [&](std::string& out) {
            const size_t nl = text.find('\n', start);
            if (nl == std::string::npos) return false;
            out = text.substr(start, nl - start);
            start = nl + 1;
            if (!out.empty() && out.back() == '\r') out.pop_back();
            return true;
        };
        std::string l;
        size_t tabs = 0, n = 0;
        if (!line(l) || l != kHeader) return false;
        if (!line(l) || !number(l, tabs) || tabs != order.size()) return false;
        if (!line(l) || !number(l, n) || n < 1 || n > kMax) return false;
        list_.clear();
        for (size_t i = 0; i < n; ++i) {
            if (!line(l)) return false;
            const size_t a = l.find(' '), b = a == std::string::npos ? a : l.find(' ', a + 1);
            if (b == std::string::npos) return false;
            const std::string hex = l.substr(0, a), colour = l.substr(a + 1, b - a - 1), selected = l.substr(b + 1);
            std::string name;
            if (hex != "-" && !hex_decode(hex, name)) return false;
            size_t c = 0, pos = 0;
            const bool negative = !colour.empty() && colour[0] == '-';
            if (!number(colour.substr(negative ? 1 : 0), c)) return false;
            Workspace w{static_cast<int>(i) + 1, clean_name(name), negative ? 0 : known_colour(static_cast<int>(c)), 0, 0};
            if (selected != "-1") {
                if (!number(selected, pos) || pos >= tabs) return false;
                w.selected = order[pos];
            }
            list_.push_back(std::move(w));
        }
        next_id_ = static_cast<int>(n) + 1;
        size_t current = 0;
        if (!line(l) || !number(l, current) || current >= n) return false;
        std::vector<bool> seen(tabs, false);
        for (size_t i = 0; i < tabs; ++i) {
            if (!line(l)) return false;
            const size_t a = l.find(' ');
            size_t pos = 0, ws = 0;
            if (a == std::string::npos || !number(l.substr(0, a), pos) || !number(l.substr(a + 1), ws)) return false;
            if (pos >= tabs || seen[pos] || ws >= n) return false;
            seen[pos] = true;
            assign(order[pos], static_cast<int>(ws) + 1);
        }
        if (start != text.size()) return false;
        set_current(static_cast<int>(current) + 1);
        return true;
    }
};

}  // namespace horeyeus::workspaces
