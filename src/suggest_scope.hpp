#pragma once

// The address bar looks in one place only ("@history ", "@bookmarks ", "@tabs "), and Shift+Delete forgets the
// highlighted suggestion. The browser shows what this returns and removes what it names.

#include "history_keep.hpp"
#include "history_suggest.hpp"
#include "save_later.hpp"
#include "search_keywords.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace horeyeus::suggest_scope {

// ==================== THE SCOPES ====================
enum class Scope { History, Bookmarks, Tabs };
inline constexpr size_t kMaxRows = 12;
inline constexpr size_t kMaxOfferRows = 8;  // the offers and the normal suggestions together

struct Info {
    Scope scope;
    const char* word;     // what is typed, never translated
    const char* icon;
    const char* only;     // right-hand text of the offer
    const char* nothing;  // the one row when nothing matches
};

inline const Info& info(Scope s) {
    static const Info all[] = {
        {Scope::History, "@history", "clock", "Only history", "Nothing found in history"},
        {Scope::Bookmarks, "@bookmarks", "star", "Only bookmarks", "Nothing found in bookmarks"},
        {Scope::Tabs, "@tabs", "layout-grid", "Only open tabs", "Nothing found in open tabs"}};
    return all[static_cast<int>(s)];
}

struct Query {
    Scope scope = Scope::History;
    std::string rest;  // what is looked for, trimmed
};

// A search keyword of the user with the same name wins over the scope.
inline bool user_keyword(const std::string& keywords_setting, const std::string& word) {
    for (const SearchKeyword& k : parse_keywords(keywords_setting))
        if (suggest_ascii_lower(k.key) == word) return true;
    return false;
}

// "@history rust" -> History, "rust". The word needs a space behind it. Leading spaces do not count, so that a
// pasted " @history ..." is not sent to the search engine either.
inline std::optional<Query> recognise(const std::string& typed, const std::string& keywords_setting) {
    const size_t at = typed.find_first_not_of(" \t");
    if (at == std::string::npos || typed[at] != '@') return std::nullopt;  // every other text stops here
    for (const Scope s : {Scope::History, Scope::Bookmarks, Scope::Tabs}) {
        const std::string word = info(s).word;
        const size_t end = at + word.size();
        if (typed.size() <= end || typed[end] != ' ' || suggest_ascii_lower(typed.substr(at, word.size())) != word) continue;
        if (user_keyword(keywords_setting, word)) return std::nullopt;
        const size_t a = typed.find_first_not_of(" \t", end), b = typed.find_last_not_of(" \t");
        return Query{s, a == std::string::npos ? std::string() : typed.substr(a, b - a + 1)};
    }
    return std::nullopt;
}

// The scopes offered while "@", "@h", "@history" are typed.
inline std::vector<Scope> offers(const std::string& typed, const std::string& keywords_setting) {
    std::vector<Scope> out;
    const size_t at = typed.find_first_not_of(" \t");
    if (at == std::string::npos || typed[at] != '@' || typed.size() - at > 10) return out;
    const std::string t = suggest_ascii_lower(typed.substr(at));
    for (const Scope s : {Scope::History, Scope::Bookmarks, Scope::Tabs}) {
        const std::string word = info(s).word;
        if (word.compare(0, t.size(), t) == 0 && !user_keyword(keywords_setting, word)) out.push_back(s);
    }
    return out;
}

// ==================== ROWS ====================
enum class RowType { Normal, OfferHistory, OfferBookmarks, OfferTabs, Tab, Nothing };

inline std::optional<Scope> offered(RowType t) {
    if (t == RowType::OfferHistory) return Scope::History;
    if (t == RowType::OfferBookmarks) return Scope::Bookmarks;
    if (t == RowType::OfferTabs) return Scope::Tabs;
    return std::nullopt;
}

struct List {
    std::vector<Suggestion> rows;
    std::vector<RowType> types;  // one per row
};

// The offers first, then the normal suggestions without the recommended searches. nullopt: nothing to offer.
inline std::optional<List> with_offers(const std::string& typed, const std::string& keywords_setting,
                                       const std::vector<Suggestion>& normal) {
    const std::vector<Scope> found = offers(typed, keywords_setting);
    if (found.empty()) return std::nullopt;
    List out;
    for (const Scope s : found) {
        out.rows.push_back(Suggestion{SuggestKind::Recommended, info(s).word, std::string(info(s).word) + " "});
        out.types.push_back(s == Scope::History ? RowType::OfferHistory
                            : s == Scope::Bookmarks ? RowType::OfferBookmarks
                                                    : RowType::OfferTabs);
    }
    for (const Suggestion& r : normal) {
        if (out.rows.size() >= kMaxOfferRows) break;
        if (r.kind == SuggestKind::Recommended) continue;
        out.rows.push_back(r);
        out.types.push_back(RowType::Normal);
    }
    return out;
}

struct OpenTab {
    std::string url;
    std::string title;
    bool hidden = false;  // the current tab, a Tor tab or an isolated tab: never listed
};

namespace detail {

struct Hit {
    int rank = 0;
    Suggestion row;
};

// Best rank first, then past searches before pages; the order they came in (newest first) decides the rest.
inline std::vector<Suggestion> best(std::vector<Hit>& hits, bool everything) {
    if (!everything)
        std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) {
            if (a.rank != b.rank) return a.rank > b.rank;
            return static_cast<int>(a.row.kind) < static_cast<int>(b.row.kind);
        });
    std::vector<Suggestion> out;
    for (size_t i = 0; i < hits.size() && i < kMaxRows; ++i) out.push_back(std::move(hits[i].row));
    return out;
}

inline std::string clipped(const std::string& s, size_t max = 300) {
    if (s.size() <= max) return s;
    size_t n = max;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;  // never half a letter
    return s.substr(0, n);
}

}  // namespace detail

// Pages and past searches of the whole history, one row for each, as the normal suggestions fold them. One pass
// that looks closer only at what matches, because it runs on every key press on top of the normal suggestions.
inline std::vector<Suggestion> history_matches(const std::vector<std::string>& history, const std::string& rest) {
    const std::string t = suggest_normalize(rest);
    if (t.size() > 256) return {};
    const std::string u = suggest_url_key(t);
    struct Page {
        size_t hit = 0;
        std::unordered_map<std::string, size_t> spellings;
        size_t shown = 0;  // visits of the spelling shown
    };
    std::vector<detail::Hit> hits;
    std::unordered_map<std::string, Page> pages;
    std::unordered_set<std::string> searches;
    for (size_t i = history.size(); i-- > 0;) {
        const std::string& url = history[i];
        if (!is_history_web_url(url) || url.size() > 2048) continue;
        const std::string q = url.find('?') == std::string::npos ? std::string() : search_query_from_url(url);
        if (!q.empty()) {
            const std::string key = suggest_ascii_lower(q);
            const int rank = t.empty() ? 1 : suggest_rank(key, t);
            if (rank > 0 && searches.insert(key).second) hits.push_back({rank, Suggestion{SuggestKind::Past, q, q}});
            continue;
        }
        const int rank = t.empty() ? 1 : suggest_rank(suggest_url_key(url), u);
        if (rank == 0) continue;
        const auto [it, fresh] = pages.try_emplace(history_dedupe_key(url));
        Page& p = it->second;
        if (fresh) {
            p.hit = hits.size();
            hits.push_back({rank, Suggestion{SuggestKind::Page, url, url}});
        }
        const size_t visits = ++p.spellings[url];
        // shown as the spelling visited most; the newest one was counted first and keeps a tie
        if (visits > p.shown) {
            p.shown = visits;
            hits[p.hit].row.label = hits[p.hit].row.value = url;
        }
    }
    return detail::best(hits, t.empty());
}

// Every bookmark, newest saved first.
inline std::vector<Suggestion> bookmark_matches(const std::vector<SuggestBookmark>& bookmarks, const std::string& rest) {
    const std::string t = suggest_normalize(rest);
    if (t.size() > 256) return {};
    const std::string u = suggest_url_key(t);
    std::vector<detail::Hit> hits;
    std::unordered_set<std::string> seen;
    for (size_t i = bookmarks.size(); i-- > 0;) {
        const SuggestBookmark& b = bookmarks[i];
        if (!is_history_web_url(b.url) || b.url.size() > 2048 || !seen.insert(b.url).second) continue;
        const std::string title = detail::clipped(b.title.empty() ? b.url : b.title, 512);
        const int rank = t.empty() ? 1 : std::max(suggest_rank(suggest_ascii_lower(title), t), suggest_rank(suggest_url_key(b.url), u));
        if (rank > 0) hits.push_back({rank, Suggestion{SuggestKind::Bookmark, title, b.url}});
    }
    return detail::best(hits, t.empty());
}

inline std::vector<Suggestion> tab_matches(const std::vector<OpenTab>& tabs, const std::string& rest) {
    const std::string t = suggest_normalize(rest);
    if (t.size() > 256) return {};
    const std::string u = suggest_url_key(t);
    std::vector<detail::Hit> hits;
    std::unordered_set<std::string> seen;
    for (size_t i = tabs.size(); i-- > 0;) {
        const OpenTab& tab = tabs[i];
        if (tab.hidden || tab.url.empty() || !seen.insert(tab.url).second) continue;
        const std::string title = detail::clipped(tab.title.empty() ? tab.url : tab.title);
        const int rank = t.empty() ? 1 : std::max(suggest_rank(suggest_ascii_lower(title), t), suggest_rank(suggest_url_key(tab.url), u));
        if (rank > 0) hits.push_back({rank, Suggestion{SuggestKind::Page, title, tab.url}});
    }
    return detail::best(hits, t.empty());
}

// The list of a scope: up to 12 matches, or the one row that says that there is none.
inline List rows_for(const Query& q, const std::vector<std::string>& history, const std::vector<SuggestBookmark>& bookmarks,
                     const std::vector<OpenTab>& tabs) {
    List out;
    out.rows = q.scope == Scope::History     ? history_matches(history, q.rest)
               : q.scope == Scope::Bookmarks ? bookmark_matches(bookmarks, q.rest)
                                             : tab_matches(tabs, q.rest);
    out.types.assign(out.rows.size(), q.scope == Scope::Tabs ? RowType::Tab : RowType::Normal);
    if (out.rows.empty()) {
        out.rows.push_back(Suggestion{SuggestKind::Recommended, info(q.scope).nothing, ""});
        out.types.push_back(RowType::Nothing);
    }
    return out;
}

// ==================== FORGETTING ONE SUGGESTION ====================
enum class Forget { Visit, Search, Bookmark, Tab, NotStored };

inline Forget may_forget(SuggestKind kind, bool switch_to_tab) {
    if (switch_to_tab) return Forget::Tab;
    if (kind == SuggestKind::Page) return Forget::Visit;
    if (kind == SuggestKind::Past) return Forget::Search;
    return kind == SuggestKind::Bookmark ? Forget::Bookmark : Forget::NotStored;
}

// Why the row stays; nullptr when it may be removed.
inline const char* refusal(Forget f) {
    if (f == Forget::Bookmark) return "This is a bookmark. Delete it in Bookmarks.";
    if (f == Forget::Tab) return "This tab is open. Close it first.";
    if (f == Forget::NotStored) return "This is only a suggestion. It is not stored.";
    return nullptr;
}

// The addresses behind one row, each once: every spelling of the page, or every visit of the search.
inline std::vector<std::string> visits_to_forget(const std::vector<std::string>& history, Forget what, const std::string& value) {
    std::vector<std::string> out;
    if (what != Forget::Visit && what != Forget::Search) return out;
    const std::string wanted = what == Forget::Visit ? history_dedupe_key(value) : suggest_ascii_lower(value);
    if (wanted.empty()) return out;
    std::unordered_set<std::string> seen;
    for (const std::string& url : history) {
        if (seen.count(url)) continue;
        const std::string q = search_query_from_url(url);
        const bool hit = what == Forget::Search ? !q.empty() && suggest_ascii_lower(q) == wanted
                                                : url == value || (q.empty() && is_history_web_url(url) && history_dedupe_key(url) == wanted);
        if (hit) { seen.insert(url); out.push_back(url); }
    }
    return out;
}

// This window's history and the file's, which also holds what another window visited.
inline std::vector<std::string> known_visits(const std::vector<std::string>& history, const std::filesystem::path& saved_dir) {
    std::vector<std::string> out = history;
    if (!saved_dir.empty())
        for (auto& e : history_keep::read(saved_dir)) out.push_back(std::move(e.url));
    return out;
}

// Takes all of the addresses out of the file in one write. PrivacyManager::remove_history_entry, which also drops them
// from this window's memory, then finds nothing left to write: 500 addresses do not rewrite the file 500 times.
inline void drop_from_file(const std::filesystem::path& saved_dir, const std::vector<std::string>& urls) {
    if (saved_dir.empty() || urls.empty()) return;
    const std::unordered_set<std::string> gone(urls.begin(), urls.end());
    history_keep::rewrite(saved_dir, [gone](std::vector<history_keep::Entry> entries) {
        return history_keep::without(std::move(entries), [&](const history_keep::Entry& e) { return gone.count(e.url) > 0; });
    }, true);
}

// True when one of the addresses is still in the file and no write is waiting for another window: the removal failed.
inline bool still_stored(const std::filesystem::path& saved_dir, const std::vector<std::string>& urls) {
    if (saved_dir.empty() || urls.empty() || save_later::waiting(history_keep::store_of(saved_dir))) return false;
    const std::unordered_set<std::string> gone(urls.begin(), urls.end());
    for (const auto& e : history_keep::read(saved_dir))
        if (gone.count(e.url)) return true;
    return false;
}

}  // namespace horeyeus::suggest_scope
