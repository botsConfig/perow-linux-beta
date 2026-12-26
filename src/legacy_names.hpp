// The names earlier releases used (the product was renamed twice) and how their addresses are carried forward.
// Standard library only, so every part of the program can include it.
#pragma once

#include <cctype>
#include <cstddef>
#include <string>

namespace horeyeus {

// ==================== INTERNAL ADDRESS SCHEME ====================
// Only kScheme is ever registered with a web view, so only a document of that scheme can hold the bridge privilege.
// An address with an older scheme is rewritten before it is loaded; stored files are not rewritten in bulk.
inline constexpr const char* kScheme = "perow://";
inline constexpr const char* kLegacyScheme = "prowseir://";
inline constexpr const char* kLegacySchemes[] = {"horeyeus://", kLegacyScheme};

// An address of an older internal scheme (in any letter case) in the current one; anything else unchanged.
inline std::string migrate_legacy_scheme(std::string v) {
    for (const char* old : kLegacySchemes) {
        const std::size_t n = std::char_traits<char>::length(old);
        if (v.size() < n) continue;
        std::size_t i = 0;
        while (i < n && std::tolower(static_cast<unsigned char>(v[i])) == old[i]) ++i;
        if (i == n) return kScheme + v.substr(n);
    }
    return v;
}

inline bool has_legacy_scheme(const std::string& v) { return migrate_legacy_scheme(v) != v; }

}  // namespace horeyeus
