#pragma once
// Highlights on web pages, the Linux side (by roman a. s. arco): the check of what a page answers, the colours of a
// view, colouring after a load, and Undo and export of the page perow://highlights/. Whatever a web page answers is
// untrusted. The scripts run in a script world of their own, and the address always comes from the view. All calls run
// on the GTK main thread.

#include "highlights_api.hpp"
#include "passkeys.hpp"  // the small JSON reader; it leaves only valid UTF-8 in the strings it reads
#include "platform.hpp"

#include <cstddef>
#include <ctime>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#if defined(__linux__)
#include "app_alive.hpp"
#include "gtk_committed_uri.hpp"
#include "gtk_webkit_abi.hpp"

#include <dlfcn.h>
#endif

namespace horeyeus::gtk_highlights {

constexpr size_t kMaxText = 2000;         // characters of one highlight
constexpr size_t kContext = 32;           // characters kept before and after it
constexpr size_t kMaxTitle = 300;         // characters of a page title
constexpr size_t kMaxAnswer = 64 * 1024;  // bytes of a page's answer

constexpr const char* kSelectFirst = "Select some text first.";
constexpr const char* kTooLong = "Not highlighted: one highlight can hold 2000 characters at most.";
constexpr const char* kNotSaved = "Could not save. Try again.";
constexpr const char* kTextGone = "This text is not on the page any more.";
constexpr const char* kPrivateTab = "Highlights are not kept in isolated or Tor tabs.";

// ==================== WHAT A PAGE ANSWERS ====================
// Why nothing can be highlighted in a tab, "" when it can.
inline std::string refusal(bool private_tab, bool web_page) {
    if (private_tab) return kPrivateTab;
    return web_page ? std::string() : std::string("Highlights work on websites only.");
}

// One line of valid UTF-8 text: every run of white space (what \s means to a page script) and of ASCII control
// characters becomes one space, as the page's scripts read the text.
inline std::string one_line(const std::string& in) {
    std::string out;
    for (size_t i = 0; i < in.size();) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        const size_t len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (i + len > in.size()) break;
        unsigned cp = len == 1 ? c : c & (0xFFu >> (len + 1));
        for (size_t k = 1; k < len; ++k) cp = (cp << 6) | (static_cast<unsigned char>(in[i + k]) & 0x3Fu);
        const bool space = cp <= 0x20 || cp == 0x7F || cp == 0xA0 || cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200A) ||
                           cp == 0x2028 || cp == 0x2029 || cp == 0x202F || cp == 0x205F || cp == 0x3000 || cp == 0xFEFF;
        if (space) {
            if (out.empty() || out.back() != ' ') out.push_back(' ');
        } else {
            out.append(in, i, len);
        }
        i += len;
    }
    return out;
}

inline size_t characters(const std::string& s) {
    size_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

inline std::string first_characters(const std::string& s, size_t n) {
    size_t i = 0;
    for (size_t seen = 0; i < s.size(); ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80 && seen++ == n) break;
    return s.substr(0, i);
}

inline std::string last_characters(const std::string& s, size_t n) {
    size_t i = s.size();
    for (size_t seen = 0; i > 0 && seen < n;)
        if ((static_cast<unsigned char>(s[--i]) & 0xC0) != 0x80) ++seen;
    return s.substr(i);
}

struct Selection { std::string text, before, after; };

// Reads the answer of highlights::selection_script(). "" and `out` filled, or the words for the user.
inline std::string check_answer(const std::string& json, Selection& out) {
    if (json.size() > kMaxAnswer) return kTooLong;
    passkeys::Json answer;
    if (!passkeys::json_parse(json, answer, 4) || !answer.is_object()) return kSelectFirst;
    Selection s;
    s.text = one_line(answer.get_string("text"));
    s.before = one_line(answer.get_string("before"));
    s.after = one_line(answer.get_string("after"));
    // Spaces at the ends of the selection belong to what surrounds it.
    if (!s.text.empty() && s.text.front() == ' ') {
        s.text.erase(0, 1);
        if (s.before.empty() || s.before.back() != ' ') s.before.push_back(' ');
    }
    if (!s.text.empty() && s.text.back() == ' ') {
        s.text.pop_back();
        if (s.after.empty() || s.after.front() != ' ') s.after.insert(0, 1, ' ');
    }
    if (s.text.empty()) return kSelectFirst;
    if (characters(s.text) > kMaxText) return kTooLong;
    s.before = last_characters(s.before, kContext);
    s.after = first_characters(s.after, kContext);
    // A page script that cuts the surroundings can cut a character in half; the half is not kept.
    const std::string broken = "\xEF\xBF\xBD";
    while (s.before.compare(0, broken.size(), broken) == 0) s.before.erase(0, broken.size());
    while (s.after.size() >= broken.size() && s.after.compare(s.after.size() - broken.size(), broken.size(), broken) == 0)
        s.after.erase(s.after.size() - broken.size());
    out = std::move(s);
    return std::string();
}

// The id of a new highlight, made before it is stored so that "Add a note" opens exactly this entry; "" when the system
// gives no random bytes (the store then makes one).
inline std::string new_id() {
    unsigned char bytes[8] = {};
    if (!platform::secure_random_bytes(bytes, sizeof bytes)) return std::string();
    static const char* const hex = "0123456789abcdef";
    std::string out;
    for (const unsigned char b : bytes) { out.push_back(hex[b >> 4]); out.push_back(hex[b & 15]); }
    return out;
}

// Reads the answer of highlights::show_script(): a JSON list of the ids that are not on the page.
inline bool missing_ids(const std::string& json, std::set<std::string>& out) {
    passkeys::Json list;
    if (json.size() > kMaxAnswer || !passkeys::json_parse(json, list, 4) || !list.is_array()) return false;
    for (const auto& id : list.items)
        if (id.is_string()) out.insert(id.string);
    return true;
}

// ==================== THE STORE, AS THE BROWSER USES IT ====================
// The highlights of the page with this key. Every finished load asks, so the parsed list is kept until the file is
// another one. A stored address is the page's key already (highlights::add).
inline std::vector<highlights::Mark> marks_of(const std::string& data_dir, const std::string& key) {
    static struct { std::string dir; platform::FileStamp stamp; std::vector<highlights::Mark> marks; bool filled = false; } kept;
    std::vector<highlights::Mark> out;
    if (key.empty() || data_dir.empty()) return out;
    const platform::FileStamp stamp = platform::file_stamp(highlights::detail::file_of(data_dir));  // before the read
    if (!kept.filled || kept.dir != data_dir || !(kept.stamp == stamp)) {
        std::vector<highlights::detail::Line> lines;
        kept.filled = highlights::detail::load(data_dir, lines);  // unreadable: read again next time
        kept.dir = data_dir;
        kept.stamp = stamp;
        kept.marks.clear();
        for (auto& l : lines)
            if (l.mark) kept.marks.push_back(std::move(*l.mark));
    }
    for (const auto& m : kept.marks)
        if (m.url == key) out.push_back(m);
    return out;
}

// The address "Show on the page" opens; "" when the highlight is gone or its address is not one to keep.
inline std::string url_of(const std::string& data_dir, const std::string& id) {
    for (const auto& m : highlights::read(data_dir))
        if (m.id == id) return highlights::page_key(m.url).empty() ? std::string() : m.url;
    return std::string();
}

// The last deleted highlight, for Undo: one at a time, in memory only.
inline std::optional<highlights::Mark>& removed() {
    static std::optional<highlights::Mark> mark;
    return mark;
}

inline bool remove_one(const std::string& data_dir, const std::string& id) {
    for (const auto& m : highlights::read(data_dir)) {
        if (m.id != id) continue;
        if (!highlights::remove(data_dir, id)) return false;
        removed() = m;
        return true;
    }
    return false;
}

// Stores the deleted highlight again, with its id, date, note and colour. "" or a message for the user.
inline std::string undo(const std::string& data_dir, const std::string& id) {
    if (!removed() || removed()->id != id) return kNotSaved;
    const std::string problem = highlights::add(data_dir, *removed());
    if (problem.empty()) removed().reset();
    return problem;
}

// Writes the Markdown file into the exports folder and returns its name; "" when that failed.
inline std::string export_file(const std::string& data_dir) {
    if (!highlights::readable(data_dir)) return std::string();
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::path(data_dir) / "exports";
    std::filesystem::create_directories(dir, ec);
    std::filesystem::permissions(dir, std::filesystem::perms::owner_all, ec);
    const std::string name = "highlights-" + std::to_string(static_cast<long long>(std::time(nullptr))) + ".md";
    return platform::write_private_file(dir / name, highlights::markdown(highlights::read(data_dir))) ? name : std::string();
}

#if defined(__linux__)
// ==================== THE VIEW ====================
constexpr const char* kWorld = "perow-highlights";
constexpr unsigned kLateTextMs = 1500;  // the second colouring, for pages that build their text late

using Still = std::function<bool()>;  // true while the tab still shows the view
using Say = std::function<void(const std::string&)>;

// A page that loaded and may have highlights: not the browser's own error page under a failed address.
inline bool web_page(WebKitWebView* view) {
    return !g_object_get_data(view, "pw-error-page") && !highlights::page_key(committed_uri(view)).empty();
}

// Of the page shown, never of the one that is loading: a highlight is stored and painted where it belongs.
inline std::string key_of(WebKitWebView* view) { return highlights::page_key(committed_uri(view)); }

// Runs a script in the highlights' own world, where the page's scripts cannot change what it uses.
inline void run(WebKitWebView* view, const std::string& js, std::function<void(bool has, std::string)> done) {
    struct Ctx { std::shared_ptr<std::atomic<bool>> alive; std::function<void(bool, std::string)> done; };
    auto* ctx = new Ctx{app_alive_flag(), std::move(done)};
    webkit_web_view_evaluate_javascript(
        view, js.c_str(), -1, kWorld, nullptr, nullptr,
        +[](GObject* source, GAsyncResult* result, gpointer data) {
            std::unique_ptr<Ctx> c(static_cast<Ctx*>(data));
            GError* error = nullptr;
            JSCValue* value = webkit_web_view_evaluate_javascript_finish(reinterpret_cast<WebKitWebView*>(source), result, &error);
            if (error) g_error_free(error);
            bool has = false;
            std::string text;
            if (value && !jsc_value_is_null(value) && !jsc_value_is_undefined(value)) {
                if (gchar* s = jsc_value_to_string(value)) { text = s; g_free(s); has = true; }
            }
            if (value) g_object_unref(value);
            if (!c->alive || !c->alive->load()) return;
            c->done(has, std::move(text));
        },
        ctx);
}

// Adds the highlight colours to a view's content manager, once. Only this sheet is added, none is removed.
inline void add_style(WebKitUserContentManager* manager) {
    using New = void* (*)(const char*, int, int, const char* const*, const char* const*);
    using Add = void (*)(WebKitUserContentManager*, void*);
    using Unref = void (*)(void*);
    static const auto make = reinterpret_cast<New>(dlsym(RTLD_DEFAULT, "webkit_user_style_sheet_new"));
    static const auto add = reinterpret_cast<Add>(dlsym(RTLD_DEFAULT, "webkit_user_content_manager_add_style_sheet"));
    static const auto unref = reinterpret_cast<Unref>(dlsym(RTLD_DEFAULT, "webkit_user_style_sheet_unref"));
    if (!manager || !make || !add || !unref || g_object_get_data(manager, "pw-highlight-style")) return;
    const std::string css = highlights::style_sheet();
    void* sheet = make(css.c_str(), 1 /* top frame */, 0 /* user level */, nullptr, nullptr);
    if (!sheet) return;
    add(manager, sheet);
    unref(sheet);
    g_object_set_data(manager, "pw-highlight-style", manager);
}

// "Show on the page": the highlight the next finished load of this view scrolls to.
inline void show_later(WebKitWebView* view, const std::string& id) {
    g_object_set_data_full(view, "pw-highlight-show", new std::string(id), +[](gpointer p) { delete static_cast<std::string*>(p); });
}

inline std::string take_show(WebKitWebView* view) {
    const auto* id = static_cast<const std::string*>(g_object_get_data(view, "pw-highlight-show"));
    const std::string out = id ? *id : std::string();
    g_object_set_data_full(view, "pw-highlight-show", nullptr, nullptr);
    return out;
}

struct Painting {
    WebKitWebView* view;
    WebKitUserContentManager* manager;
    std::string data_dir, key;
    std::string scroll_to;  // "" when there is nothing (more) to scroll to
    std::function<bool()> remember;  // asked after still(): may "not found" be stored (not in the simple reader)
    Still still;
    Say say;
};

// One colouring. The first one asks for a second; only the second stores what was not found.
inline void paint(const std::shared_ptr<Painting>& p, bool last) {
    if (!p->still() || key_of(p->view) != p->key) return;
    const std::vector<highlights::Mark> marks = marks_of(p->data_dir, p->key);
    bool listed = false;
    for (const auto& m : marks) listed = listed || m.id == p->scroll_to;
    if (!p->scroll_to.empty() && !listed) {
        p->say(kTextGone);
        p->scroll_to.clear();
    }
    if (marks.empty()) return;
    add_style(p->manager);
    run(p->view, highlights::show_script(marks, p->scroll_to), [p, marks, last](bool has, std::string answer) {
        if (!p->still() || key_of(p->view) != p->key) return;
        std::set<std::string> missing;
        const bool read = has && missing_ids(answer, missing);
        if (!last) {
            if (read && !missing.count(p->scroll_to)) p->scroll_to.clear();  // scrolled: not a second time
            g_object_ref(p->view);
            auto* next = new std::shared_ptr<Painting>(p);
            g_timeout_add(kLateTextMs, +[](gpointer data) -> gboolean {
                std::unique_ptr<std::shared_ptr<Painting>> again(static_cast<std::shared_ptr<Painting>*>(data));
                WebKitWebView* view = (*again)->view;
                if (app_alive_flag() && app_alive_flag()->load()) paint(*again, true);
                g_object_unref(view);
                return 0;
            }, next);
            return;
        }
        if (!read) return;
        if (!p->scroll_to.empty() && missing.count(p->scroll_to)) p->say(kTextGone);
        if (!p->remember()) return;
        highlights::set_missing(p->data_dir, marks, missing);
    });
}

// Colours the stored highlights of the page the view shows. The caller has checked the tab (no isolated, no Tor).
inline void colour_page(WebKitWebView* view, WebKitUserContentManager* manager, const std::string& data_dir,
                        const std::string& scroll_to, std::function<bool()> remember, Still still, Say say) {
    paint(std::make_shared<Painting>(Painting{view, manager, data_dir, key_of(view), scroll_to, std::move(remember),
                                              std::move(still), std::move(say)}),
          false);
}

// Stores what is selected in the view. added(id) is called when it is stored.
inline void add_selection(WebKitWebView* view, const std::string& data_dir, Still still, Say say,
                          std::function<void(const std::string& id)> added) {
    const std::string key = key_of(view);
    run(view, highlights::selection_script(), [view, data_dir, key, still, say, added](bool has, std::string answer) {
        if (!still() || key_of(view) != key) return;
        Selection s;
        const std::string refused = has ? check_answer(answer, s) : std::string(kSelectFirst);
        if (!refused.empty()) { say(refused); return; }
        highlights::Mark mark;
        mark.id = new_id();
        mark.url = key;
        const char* title = webkit_web_view_get_title(view);
        mark.title = first_characters(one_line(passkeys::sanitize_utf8(title ? title : "")), kMaxTitle);
        mark.text = s.text;
        mark.before = s.before;
        mark.after = s.after;
        mark.color = "yellow";
        mark.at = static_cast<int64_t>(std::time(nullptr));
        const std::string problem = highlights::add(data_dir, mark);
        if (!problem.empty()) { say(problem); return; }
        added(mark.id);
    });
}
#endif

}  // namespace horeyeus::gtk_highlights
