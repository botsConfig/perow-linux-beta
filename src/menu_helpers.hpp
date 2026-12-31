#pragma once
// The fields of one three-dots menu row, packed into MenuEntry::label (no GTK).

#include <cstddef>
#include <string>

namespace horeyeus {

// Menu entry fields travel inside MenuEntry::label (the header is shared and stays untouched):
// "label \x1f shortcut-or-value \x1f icon \x1f kind", kind = "" plain row, "s" on/off switch, "c" check mark.
inline std::string menu_entry(const std::string& label, const std::string& key = "", const char* icon = "", const char* kind = "") {
    return label + '\x1f' + key + '\x1f' + icon + '\x1f' + kind;
}

struct MenuParts { std::string label, key, icon, kind; };

inline MenuParts menu_parts(const std::string& enc) {
    MenuParts p;
    std::string* fields[4] = {&p.label, &p.key, &p.icon, &p.kind};
    size_t start = 0;
    for (int i = 0; i < 4; ++i) {
        const size_t sep = (i == 3) ? std::string::npos : enc.find('\x1f', start);
        *fields[i] = enc.substr(start, sep == std::string::npos ? std::string::npos : sep - start);
        if (sep == std::string::npos) break;
        start = sep + 1;
    }
    return p;
}

}  // namespace horeyeus
