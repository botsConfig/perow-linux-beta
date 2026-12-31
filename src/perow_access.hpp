// Who may reach perow:// (by roman a. s. arco). Web content never does: not by a link, not as a frame or a part of a
// page, not by a redirect or a new window. The user's own steps and the links of perow:// pages stay. Pure text, no
// browser calls; the Linux side is gtk_perow_access.hpp.
#pragma once

#include "legacy_names.hpp"

#include <cctype>
#include <cstddef>
#include <string>

namespace horeyeus::perow_access {

// Our own pages shown under a web address (load error, http fallback, HTTPS-only) link to perow:// through this
// address: the engine lets only perow:// pages link perow://. It loads nothing by itself.
inline constexpr const char* kPageLink = "perow-nav://";

namespace detail {
inline bool starts(const std::string& s, const char* head) {
    std::size_t i = 0;
    for (; head[i]; ++i)
        if (i >= s.size() || std::tolower(static_cast<unsigned char>(s[i])) != head[i]) return false;
    return true;
}
}  // namespace detail

// An address of the browser's own scheme, by any of its names: an older one is loaded as perow://.
inline bool is_internal(const std::string& url) { return detail::starts(migrate_legacy_scheme(url), "perow:"); }

inline bool is_page_link(const std::string& url) { return detail::starts(url, kPageLink); }

// The perow:// address a link of kPageLink stands for.
inline std::string linked_address(const std::string& url) {
    return is_page_link(url) ? "perow://" + url.substr(std::string(kPageLink).size()) : url;
}

inline std::string without_fragment(const std::string& url) { return url.substr(0, url.find('#')); }

// "settings" of "perow://settings/?tab=privacy"; "" for any other address.
inline std::string host_of(const std::string& url) {
    const std::string u = migrate_legacy_scheme(url);
    if (!detail::starts(u, "perow://")) return "";
    std::string host = u.substr(8, u.find_first_of("/?#", 8) == std::string::npos ? std::string::npos : u.find_first_of("/?#", 8) - 8);
    for (char& c : host) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return host;
}

// Is the request for the page itself? It names the address the view names (the browser's own loads), or the one of the
// load that has just started: after a link the view still names the old page. A frame or a part starts no load.
inline bool is_the_page(const std::string& shown, const std::string& starting, const std::string& request) {
    const std::string bare = without_fragment(request);
    return without_fragment(shown) == bare || starting == bare;
}

struct Asking {
    std::string committed;  // the address of the page the view shows, "" for none
    bool ours;              // that page is one of the browser's own, shown under a web address
    bool main_frame;        // the request is for the page itself, not for a frame or a part of one
    bool by_browser;        // the browser started it: address bar, menu, bookmark, history step, reload ...
};

// May a request for a perow:// address be answered?
inline bool may_answer(const Asking& a) { return a.ours || is_internal(a.committed) || (a.main_frame && a.by_browser); }

// What may be a part of a built-in page: a picture, or an answer to its script. Everything else is a page and is only
// given as the page itself, so no built-in page can stand in a frame.
inline bool may_be_part(const std::string& url) {
    const std::string host = host_of(url);
    if (host == "favicon" || host == "logo" || host == "creator") return true;
    const std::size_t slash = url.find('/', url.find("//") == std::string::npos ? 0 : url.find("//") + 2);
    return slash != std::string::npos && url.compare(slash, 7, "/__api/") == 0;
}

// The committed address as it counts. Only the scheme handler's own answer (status 200) is a perow:// page: an error
// text of the engine under a perow:// address is not.
inline std::string committed_address(const std::string& url, unsigned status) {
    return is_internal(url) && status != 200 ? std::string() : url;
}

// A page the browser wrote itself, shown under the address of a website or a file. `loaded_by_browser`: the browser
// has just loaded such a page into this view. A page from a server always has a status code, so it never counts.
inline bool own_page(const std::string& committed, bool loaded_by_browser, unsigned status) {
    return loaded_by_browser && status == 0 &&
           (detail::starts(committed, "http:") || detail::starts(committed, "https:") || detail::starts(committed, "file:"));
}

// The page of the browser's own with its links to perow:// written so that they still work under a web address.
// Only markup of ours is matched: text from outside is escaped there, so it never holds these.
inline std::string for_web_address(std::string html) {
    for (const char* head : {"href=\"", "href='"}) {  // the second also covers location.href='
        const std::string from = std::string(head) + "perow://", to = std::string(head) + kPageLink;
        for (std::size_t at = html.find(from); at != std::string::npos; at = html.find(from, at + to.size()))
            html.replace(at, from.size(), to);
    }
    return html;
}

}  // namespace horeyeus::perow_access
