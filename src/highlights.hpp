#pragma once
// Highlights and notes on web pages (by roman a. s. arco): the file they are kept in, the key of a web page and the
// scripts that read a selection and colour the stored passages. No UI and no browser calls here.
//
// The file highlights.tsv is one line per highlight. Nothing is held in memory: every change reads the file again under
// a folder lock, changes one entry by its id and writes the whole file new, so two windows do not lose entries. A line
// that cannot be read is written back as it is. A file that cannot be read at all is never written.

#include "highlights_api.hpp"

#include "builtin_extra_pages.hpp"  // extra_json_string
#include "copy_address.hpp"
#include "passkeys.hpp"  // sanitize_utf8, utf8_length, utf8_truncate
#include "platform.hpp"
#include "save_later.hpp"
#include "site_prefs.hpp"  // SitePrefs::host_of

#include <charconv>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace horeyeus::highlights {

// ==================== LIMITS AND TEXTS ====================
inline constexpr size_t kMaxText = 2000, kMaxNote = 1000, kMaxContext = 32;  // characters
inline constexpr size_t kMaxPerPage = 200, kMaxAll = 5000;
inline constexpr size_t kMaxUrl = 4096, kMaxTitle = 300;  // bytes
inline constexpr std::uintmax_t kMaxFileBytes = 256u * 1024u * 1024u;

inline constexpr const char* kUnreadableMessage = "Your highlights could not be read. Nothing was changed.";
inline constexpr const char* kSaveFailedMessage = "Could not save. Try again.";

inline bool is_color(const std::string& c) { return c == "yellow" || c == "green" || c == "blue" || c == "pink"; }

// ==================== THE ADDRESS ====================
// http and https only (goudp, files and built-in pages are not offered), without the "#" part, a user name and password
// and tracking tags.
inline std::string page_key(const std::string& url) {
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return "";
    if (url.size() > kMaxUrl) return "";
    for (unsigned char c : url)
        if (c <= 0x20 || c == 0x7f) return "";
    const std::string out = copy_address::clean(url.substr(0, url.find('#'))).text;
    const size_t host = out.find("://") + 3;
    if (host >= out.size() || out[host] == '/' || out[host] == '?') return "";
    return out;
}

namespace detail {

inline size_t file_loads = 0, file_saves = 0;  // how often highlights.tsv was read and written, for the tests

// ==================== TEXT ====================
// The characters JavaScript's \s matches, and the ASCII control characters: the scripts flatten the page's text the same way.
inline bool is_space(uint32_t c) {
    return c <= 0x20 || c == 0x7f || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 ||
           c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
}

// Valid UTF-8 in one line: every run of spaces and line breaks is one space.
inline std::string one_line(const std::string& raw) {
    const std::string s = passkeys::sanitize_utf8(raw);
    std::string out;
    out.reserve(s.size());
    bool space = false;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        uint32_t cp = c < 0x80 ? c : c & (0x3F >> (len - 1));
        for (size_t k = 1; k < len; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        if (is_space(cp)) {
            if (!space) out.push_back(' ');
            space = true;
        } else {
            out.append(s, i, len);
            space = false;
        }
        i += len;
    }
    return out;
}

inline std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(' ');
    return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(' ') - a + 1);
}

// The first `n` characters.
inline std::string head_chars(const std::string& s, size_t n) {
    size_t i = 0;
    for (size_t seen = 0; i < s.size(); ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80 && seen++ == n) break;
    return s.substr(0, i);
}

// The last `n` characters.
inline std::string tail_chars(const std::string& s, size_t n) {
    const size_t all = passkeys::utf8_length(s);
    return all <= n ? s : s.substr(head_chars(s, all - n).size());
}

// A note keeps its lines.
inline std::string clean_note(const std::string& raw) {
    const std::string s = passkeys::sanitize_utf8(raw);
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == '\r') {
            if (i + 1 >= s.size() || s[i + 1] != '\n') out.push_back('\n');
        } else if ((c >= 0x20 && c != 0x7f) || c == '\n' || c == '\t') {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

inline std::string limit_note() { return "A note can hold " + std::to_string(kMaxNote) + " characters at most."; }

// ==================== ONE LINE OF THE FILE ====================
inline std::string escape_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\t') out += "\\t";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    return out;
}

inline std::string unescape_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 >= s.size()) { out.push_back(s[i]); continue; }
        const char c = s[++i];
        out.push_back(c == 't' ? '\t' : c == 'n' ? '\n' : c == 'r' ? '\r' : c);
    }
    return out;
}

// id, time, colour, missing, address, title, text, before, after, note
inline std::string write_line(const Mark& m) {
    std::string out = escape_field(m.id) + '\t' + std::to_string(m.at) + '\t' + escape_field(m.color) + '\t' + (m.missing ? "1" : "0");
    for (const std::string* f : {&m.url, &m.title, &m.text, &m.before, &m.after, &m.note}) out += '\t' + escape_field(*f);
    return out;
}

inline std::optional<Mark> parse_line(const std::string& line) {
    std::vector<std::string> f;
    for (size_t start = 0;;) {
        const size_t tab = line.find('\t', start);
        f.push_back(unescape_field(line.substr(start, tab == std::string::npos ? tab : tab - start)));
        if (tab == std::string::npos) break;
        start = tab + 1;
    }
    if (f.size() != 10 || f[0].empty() || f[4].empty() || f[6].empty()) return std::nullopt;
    Mark m;
    const char* end = f[1].data() + f[1].size();
    const auto r = std::from_chars(f[1].data(), end, m.at);
    if (r.ec != std::errc() || r.ptr != end) return std::nullopt;
    m.id = f[0];
    m.color = is_color(f[2]) ? f[2] : "yellow";
    m.missing = f[3] == "1";
    m.url = f[4];
    m.title = f[5];
    m.text = f[6];
    m.before = f[7];
    m.after = f[8];
    m.note = f[9];
    return m;
}

// ==================== THE FILE ====================
struct Line {
    std::optional<Mark> mark;
    std::string raw;  // a line that cannot be read, kept as it is
};

inline std::filesystem::path file_of(const std::string& data_dir) { return std::filesystem::path(data_dir) / "highlights.tsv"; }
inline std::string store_of(const std::string& data_dir) { return "highlights:" + data_dir; }  // in save_later

// False when the file exists but cannot be read. A missing file is an empty list.
inline bool load(const std::string& data_dir, std::vector<Line>& out) {
    out.clear();
    if (data_dir.empty()) return true;
    const std::filesystem::path file = file_of(data_dir);
    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::status(file, ec);
    if (st.type() == std::filesystem::file_type::not_found) return true;
    if (ec || st.type() != std::filesystem::file_type::regular) return false;
    const std::uintmax_t size = std::filesystem::file_size(file, ec);
    if (ec || size > kMaxFileBytes) return false;
    ++file_loads;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        Line l;
        l.mark = parse_line(line);
        if (!l.mark) l.raw = line;
        out.push_back(std::move(l));
    }
    if (platform::read_failed(in, file)) { out.clear(); return false; }
    return true;
}

inline bool save(const std::string& data_dir, const std::vector<Line>& lines) {
    ++file_saves;
    std::string out;
    for (const Line& l : lines) out += (l.mark ? write_line(*l.mark) : l.raw) + '\n';
    return platform::write_private_file(file_of(data_dir), out, true);
}

// The queue has no caller to tell, so a failed read or write there is told through save_later. A direct call
// answers its caller itself.
inline bool stored(const std::string& data_dir, bool ok) {
    if (ok) save_later::note_success(store_of(data_dir));
    else if (save_later::in_queue()) save_later::note_failure(store_of(data_dir));
    return ok;
}

// A write that waited for another window has nobody to answer: what it was refused for goes to the window.
// kSaveFailedMessage has its own message (stored above).
template <class Op>
auto telling(Op op, bool tell = true) {
    return [op, tell]() mutable -> std::optional<std::string> {
        std::optional<std::string> done = op();
        if (tell && done && *done != kSaveFailedMessage) save_later::tell_result(*done);
        return done;
    };
}

inline std::string new_id() {
    unsigned char bytes[8] = {};
    if (!platform::secure_random_bytes(bytes, sizeof bytes)) {
        const std::string t = UserConfig::new_bridge_token();
        return t.substr(0, 16);
    }
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (unsigned char b : bytes) { out.push_back(hex[b >> 4]); out.push_back(hex[b & 15]); }
    return out;
}

}  // namespace detail

// ==================== THE LIST ====================
inline std::vector<Mark> read(const std::string& data_dir) {
    std::vector<detail::Line> lines;
    std::vector<Mark> out;
    if (!detail::load(data_dir, lines)) return out;
    for (auto& l : lines)
        if (l.mark) out.push_back(std::move(*l.mark));
    return out;
}

inline bool readable(const std::string& data_dir) {
    std::vector<detail::Line> lines;
    return detail::load(data_dir, lines);
}

// An empty id and time are filled in. A mark whose id is already stored takes its place.
inline std::string add(const std::string& data_dir, Mark mark) {
    mark.url = page_key(mark.url);
    if (mark.url.empty()) return "Highlights are not kept for this page.";
    mark.text = detail::trimmed(detail::one_line(mark.text));
    if (mark.text.empty()) return "Select some text first.";
    if (passkeys::utf8_length(mark.text) > kMaxText)
        return "Not highlighted: one highlight can hold " + std::to_string(kMaxText) + " characters at most.";
    mark.note = detail::clean_note(mark.note);
    if (passkeys::utf8_length(mark.note) > kMaxNote) return detail::limit_note();
    mark.before = detail::tail_chars(detail::one_line(mark.before), kMaxContext);
    mark.after = detail::head_chars(detail::one_line(mark.after), kMaxContext);
    mark.title = passkeys::utf8_truncate(detail::trimmed(detail::one_line(mark.title)), kMaxTitle);
    if (!is_color(mark.color)) mark.color = "yellow";
    if (mark.at <= 0) mark.at = static_cast<int64_t>(std::time(nullptr));
    if (mark.id.empty()) mark.id = detail::new_id();

    if (data_dir.empty()) return kSaveFailedMessage;
    std::error_code ec;
    std::filesystem::create_directories(data_dir, ec);
    // While another window holds the folder the checks are made and the mark is written later.
    return save_later::write<std::string>(detail::store_of(data_dir), "", detail::telling([data_dir, mark]() -> std::optional<std::string> {
        const platform::FolderLock lock(data_dir);
        std::vector<detail::Line> lines;
        if (!detail::load(data_dir, lines)) { detail::stored(data_dir, false); return kUnreadableMessage; }
        size_t all = 0, here = 0;
        detail::Line* same = nullptr;
        for (auto& l : lines) {
            if (!l.mark) continue;
            if (l.mark->id == mark.id) { same = &l; continue; }
            ++all;
            if (l.mark->url == mark.url) ++here;
        }
        if (here >= kMaxPerPage)
            return "This page has " + std::to_string(kMaxPerPage) + " highlights, the most one page can have.";
        if (all >= kMaxAll)
            return "You have " + std::to_string(kMaxAll) + " highlights, the most PEROW keeps. Delete some to add more.";
        if (save_later::must_wait(lock)) return std::nullopt;
        if (same) same->mark = mark;
        else lines.push_back({mark, std::string()});
        return detail::stored(data_dir, detail::save(data_dir, lines)) ? std::string() : std::string(kSaveFailedMessage);
    }), std::string());
}

// what: "note", "color" or "missing" ("1" = not found on the page).
inline std::string change(const std::string& data_dir, const std::string& id, const std::string& what, const std::string& value) {
    const std::string gone = "This highlight is not there any more.";
    if (data_dir.empty()) return gone;
    if (what == "note") {
        if (passkeys::utf8_length(detail::clean_note(value)) > kMaxNote) return detail::limit_note();
    } else if (what == "color") {
        if (!is_color(value)) return "That colour is not offered.";
    } else if (what != "missing") {
        return "That cannot be changed.";
    }
    return save_later::write<std::string>(detail::store_of(data_dir), "",
        detail::telling([data_dir, id, what, value, gone]() -> std::optional<std::string> {
            const platform::FolderLock lock(data_dir);
            std::vector<detail::Line> lines;
            if (!detail::load(data_dir, lines)) { detail::stored(data_dir, false); return kUnreadableMessage; }
            for (auto& l : lines) {
                if (!l.mark || l.mark->id != id) continue;
                Mark& m = *l.mark;
                if (what == "note") {
                    const std::string note = detail::clean_note(value);
                    if (note == m.note) return std::string();
                    m.note = note;
                } else if (what == "color") {
                    if (value == m.color) return std::string();
                    m.color = value;
                } else {
                    if ((value == "1") == m.missing) return std::string();
                    m.missing = value == "1";
                }
                if (save_later::must_wait(lock)) return std::nullopt;
                return detail::stored(data_dir, detail::save(data_dir, lines)) ? std::string() : std::string(kSaveFailedMessage);
            }
            return gone;
        }, what != "missing"), std::string());
}

// Stores for each of `seen` whether its text was not found on the page (its id is in `missing`): one read and one write
// for all of them. A highlight that is gone by now stays gone. False when the file could not be read or written.
inline bool set_missing(const std::string& data_dir, const std::vector<Mark>& seen, const std::set<std::string>& missing) {
    std::map<std::string, bool> turned;  // id -> the new state
    for (const Mark& m : seen) {
        const bool gone = missing.count(m.id) != 0;
        if (gone != m.missing) turned[m.id] = gone;
    }
    if (turned.empty() || data_dir.empty()) return true;
    return save_later::write<bool>(detail::store_of(data_dir), "", [data_dir, turned]() -> std::optional<bool> {
        const platform::FolderLock lock(data_dir);
        std::vector<detail::Line> lines;
        if (!detail::load(data_dir, lines)) return detail::stored(data_dir, false);
        bool differs = false;
        for (auto& l : lines) {
            if (!l.mark) continue;
            const auto it = turned.find(l.mark->id);
            if (it == turned.end() || it->second == l.mark->missing) continue;
            l.mark->missing = it->second;
            differs = true;
        }
        if (!differs) return true;
        if (save_later::must_wait(lock)) return std::nullopt;
        return detail::stored(data_dir, detail::save(data_dir, lines));
    }, true);
}

// True when something was deleted. "*" empties the file, lines that cannot be read included.
inline bool remove(const std::string& data_dir, const std::string& id) {
    if (data_dir.empty()) return false;
    return save_later::write<bool>(detail::store_of(data_dir), "", [data_dir, id]() -> std::optional<bool> {
        const platform::FolderLock lock(data_dir);
        std::vector<detail::Line> lines, keep;
        if (!detail::load(data_dir, lines)) return detail::stored(data_dir, false);
        if (id != "*")
            for (auto& l : lines)
                if (!l.mark || l.mark->id != id) keep.push_back(l);
        if (keep.size() == lines.size()) return false;
        if (save_later::must_wait(lock)) return std::nullopt;
        return detail::stored(data_dir, detail::save(data_dir, keep));
    }, true, nullptr, true);
}

// The highlights of the site and its subdomains; returns how many went (0 when that happens later).
inline size_t forget_host(const std::string& data_dir, const std::string& host) {
    std::string site = SitePrefs::host_of(host);
    if (site.empty()) site = SitePrefs::host_of("https://" + host);
    if (site.empty() || data_dir.empty()) return 0;
    return save_later::write<size_t>(detail::store_of(data_dir), "", [data_dir, site]() -> std::optional<size_t> {
        const platform::FolderLock lock(data_dir);
        std::vector<detail::Line> lines, keep;
        if (!detail::load(data_dir, lines)) { detail::stored(data_dir, false); return size_t{0}; }
        const std::string suffix = "." + site;
        for (auto& l : lines) {
            const std::string h = l.mark ? SitePrefs::host_of(l.mark->url) : std::string();
            const bool sub = h.size() > suffix.size() && h.compare(h.size() - suffix.size(), suffix.size(), suffix) == 0;
            if (h != site && !sub) keep.push_back(l);
        }
        const size_t gone = lines.size() - keep.size();
        if (!gone) return size_t{0};
        if (save_later::must_wait(lock)) return std::nullopt;
        return detail::stored(data_dir, detail::save(data_dir, keep)) ? gone : size_t{0};
    }, 0, nullptr, true);
}

// ==================== SCRIPTS ====================
// Both run in a script world of their own. They read the page's text the same way, so that what one stores the other
// finds: the text nodes of the body in one string, every run of spaces as one space, a space between blocks. At most
// 2 MB of text and 200 ms; hlText().cut says that the page was not read to its end.
namespace detail {

inline const char* text_script() {
    return R"JS(
var hlSpace=/[\s\x00-\x1f\x7f]/;
function hlFlat(d,sp){var t=d.replace(/[\s\x00-\x1f\x7f]+/g,' ');return sp&&t.charAt(0)===' '?t.slice(1):t;}
function hlText(){
var block=/^(ADDRESS|ARTICLE|ASIDE|BLOCKQUOTE|BODY|CAPTION|DD|DETAILS|DIV|DL|DT|FIGCAPTION|FIGURE|FOOTER|FORM|H[1-6]|HEADER|HR|LI|MAIN|NAV|OL|P|PRE|SECTION|SUMMARY|TABLE|TD|TH|TR|UL)$/;
var skip=/^(SCRIPT|STYLE|NOSCRIPT|TEMPLATE|TEXTAREA|SELECT)$/;
var out={s:'',seg:[],cut:false},parts=[],len=0,sp=true,last=null,t0=Date.now(),seen=0,n;
if(!document.body)return out;
var w=document.createTreeWalker(document.body,5,{acceptNode:function(x){return x.nodeType===1&&skip.test(x.nodeName.toUpperCase())?2:1;}});
function gap(){if(!sp){parts.push(' ');len++;sp=true;}}
while((n=w.nextNode())){
if(len>2000000||(++seen%200===0&&Date.now()-t0>200)){out.cut=true;break;}
if(n.nodeType===1){if(n.nodeName==='BR')gap();continue;}
var b=n.parentNode;while(b&&b!==document.body&&!block.test(b.nodeName))b=b.parentNode;
if(b!==last){gap();last=b;}
var t=hlFlat(n.data,sp);if(!t)continue;
out.seg.push({n:n,s:len,e:len+t.length,sp:sp});parts.push(t);len+=t.length;sp=t.charAt(t.length-1)===' ';}
out.s=parts.join('');return out;}
)JS";
}

}  // namespace detail

// {"text":..,"before":..,"after":..} of the selection; all empty when nothing is selected.
inline std::string selection_script() {
    return std::string("(function(){") + detail::text_script() + R"JS(
var none=JSON.stringify({text:'',before:'',after:''}),sel=window.getSelection();
if(!sel||!sel.rangeCount||sel.isCollapsed)return none;
var r=sel.getRangeAt(0),S=hlText(),a=-1,b=-1;
for(var i=0;i<S.seg.length;i++){var g=S.seg[i];if(!r.intersectsNode(g.n))continue;
var lo=g.n===r.startContainer?r.startOffset:0,hi=g.n===r.endContainer?r.endOffset:g.n.data.length;
if(hi<=lo)continue;
var x=g.s+hlFlat(g.n.data.slice(0,lo),g.sp).length,y=g.s+hlFlat(g.n.data.slice(0,hi),g.sp).length;
if(y<=x)continue;if(a<0)a=x;b=y;}
if(a<0)return none;
while(a<b&&S.s.charAt(a)===' ')a++;while(b>a&&S.s.charAt(b-1)===' ')b--;
var p=Math.max(0,a-32),c=S.s.charCodeAt(p);if(c>=0xDC00&&c<=0xDFFF)p++;
var q=Math.min(S.s.length,b+32);c=S.s.charCodeAt(q-1);if(c>=0xD800&&c<=0xDBFF)q--;
return JSON.stringify({text:S.s.slice(a,Math.min(b,a+4002)),before:S.s.slice(p,a),after:S.s.slice(b,q)});})();)JS";
}

// Colours the given highlights (those of this page; an empty list takes the colour away), scrolls to `scroll_to_id`
// and returns the ids whose text is not on the page. A note never enters the page, only that there is one.
inline std::string show_script(const std::vector<Mark>& marks, const std::string& scroll_to_id) {
    std::string list;
    for (const Mark& m : marks) {
        if (!list.empty()) list += ",";
        list += "{i:" + extra_json_string(m.id) + ",t:" + extra_json_string(m.text) + ",b:" + extra_json_string(m.before) +
                ",a:" + extra_json_string(m.after) + ",c:\"" + (is_color(m.color) ? m.color : std::string("yellow")) +
                "\",n:" + (m.note.empty() ? "0" : "1") + "}";
    }
    return std::string("(function(){") + detail::text_script() + "var M=[" + list + "],GO=" + extra_json_string(scroll_to_id) + ";" + R"JS(
if(!window.CSS||!CSS.highlights||!window.Highlight)return '[]';
var S=M.length?hlText():{s:'',seg:[],cut:false},miss=[],sets={yellow:[],green:[],blue:[],pink:[],note:[]},go=null;
function seg(p){var lo=0,hi=S.seg.length-1;while(lo<hi){var m=(lo+hi+1)>>1;if(S.seg[m].s<=p)lo=m;else hi=m-1;}return S.seg[lo];}
function raw(g,k){var d=g.n.data,c=0,sp=g.sp;for(var i=0;i<d.length;i++){var w=hlSpace.test(d.charAt(i));if(w&&sp)continue;
if(c===k)return i;c++;sp=w;}return d.length;}
function range(p,q){var a=seg(p),b=seg(q-1),r=document.createRange();
r.setStart(a.n,raw(a,p-a.s));r.setEnd(b.n,Math.min(b.n.data.length,raw(b,q-1-b.s)+1));return r;}
M.forEach(function(m){var best=null,rank=-1,p=m.t?S.s.indexOf(m.t):-1,tries=0;
for(;p>=0&&tries<500;p=S.s.indexOf(m.t,p+1),tries++){
var q=p+m.t.length,x=0,y=0;
while(x<m.b.length&&x<p&&S.s.charAt(p-1-x)===m.b.charAt(m.b.length-1-x))x++;
while(y<m.a.length&&S.s.charAt(q+y)===m.a.charAt(y))y++;
var score=(x+y)*2;if(score+1<=rank)continue;
var r=range(p,q);if(r.getClientRects().length)score++;
if(score>rank){rank=score;best=r;}}
if(!best){if(!S.cut)miss.push(m.i);return;}
sets[m.c].push(best);if(m.n)sets.note.push(best);if(m.i===GO)go=best;});
Object.keys(sets).forEach(function(k){var name='perow-'+k;
if(!sets[k].length){CSS.highlights['delete'](name);return;}
var h=new Highlight();sets[k].forEach(function(r){h.add(r);});CSS.highlights.set(name,h);});
if(go&&go.startContainer.parentElement){go.startContainer.parentElement.scrollIntoView({block:'center',inline:'nearest'});
var box=go.getBoundingClientRect();if(box.height)window.scrollBy(0,box.top+box.height/2-window.innerHeight/2);}
return JSON.stringify(miss);})();)JS";
}

inline std::string style_sheet() {
    return "::highlight(perow-yellow){background-color:#FFE066;color:#1B1B1F}"
           "::highlight(perow-green){background-color:#A8E6A1;color:#1B1B1F}"
           "::highlight(perow-blue){background-color:#A9D3FF;color:#1B1B1F}"
           "::highlight(perow-pink){background-color:#FFB8D2;color:#1B1B1F}"
           "::highlight(perow-note){text-decoration:underline}";
}

}  // namespace horeyeus::highlights
