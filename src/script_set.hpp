#pragma once
// The user scripts a content manager should hold, and a fingerprint of them (by roman a. s. arco): a manager is only
// emptied and filled again when the fingerprint is another one. GUI thread only.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace horeyeus::script_set {

struct Script {
    std::string source;
    bool all_frames = false;          // else the top frame only
    bool at_end = false;              // else at the start of the document
    std::string world;                // empty: the page's own
    std::vector<std::string> allow;   // address patterns; empty: everywhere
    std::vector<std::string> block;
};

// FNV-1a. Every piece goes in behind its length, so that two pieces never run into each other.
inline constexpr std::uint64_t kSeed = 14695981039346656037ull;
inline std::uint64_t mix(std::uint64_t h, std::uint64_t n) {
    for (int i = 0; i < 8; ++i) h = (h ^ ((n >> (8 * i)) & 0xff)) * 1099511628211ull;
    return h;
}
inline std::uint64_t mix(std::uint64_t h, const std::string& text) {
    h = mix(h, static_cast<std::uint64_t>(text.size()));
    for (const char c : text) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

inline std::uint64_t hash_of(const Script& s) {
    std::uint64_t h = mix(kSeed, s.source);
    h = mix(h, static_cast<std::uint64_t>((s.all_frames ? 1 : 0) | (s.at_end ? 2 : 0)));
    h = mix(h, s.world);
    for (const auto* list : {&s.allow, &s.block}) {
        h = mix(h, static_cast<std::uint64_t>(list->size()));
        for (const std::string& pattern : *list) h = mix(h, pattern);
    }
    return h;
}

// A script with its hash, made once and shared by every set that holds it.
struct Entry {
    Script script;
    std::uint64_t hash;
};
using Ref = std::shared_ptr<const Entry>;

inline Ref make(Script s) {
    const std::uint64_t h = hash_of(s);
    return std::make_shared<const Entry>(Entry{std::move(s), h});
}

struct Set {
    std::vector<Ref> scripts;  // in the order in which they are added
    std::string filters;       // what else makes the manager be filled again
};

inline std::uint64_t fingerprint(const Set& set) {
    std::uint64_t h = mix(kSeed, static_cast<std::uint64_t>(set.scripts.size()));
    for (const Ref& r : set.scripts) h = mix(h, r->hash);
    return mix(h, set.filters);
}

// The set being put together right now: a helper that would add its script to a manager itself gives it here instead.
inline Set*& collecting() {
    static Set* set = nullptr;
    return set;
}
inline bool collect(Script s) {
    if (!collecting()) return false;
    collecting()->scripts.push_back(make(std::move(s)));
    return true;
}

}  // namespace horeyeus::script_set
