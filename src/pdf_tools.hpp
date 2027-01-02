#pragma once
// The tools of the engine's PDF viewer in a tab: the script that runs inside the viewer, what it reports, what of that
// means "not saved", the file name to save under and the texts. Pure, no GTK, unit-tested.
//
// A PDF tab is a small document of the engine with one frame, webkit-pdfjs-viewer://pdfjs/web/viewer.html. The script
// runs there at document start, in the viewer's own world. The token keeps everybody else out, in both directions.

#include "page_question.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace horeyeus::pdf_tools {

inline constexpr char kPrefix[] = "pdf-state:";
inline constexpr std::size_t kMaxMessage = 160;

// The tools of the viewer, as script, command and message name them.
inline constexpr const char* kTools[] = {"mark", "text", "comment", "draw", "picture", "sign", "save"};

inline bool known_tool(std::string_view name) {
    for (const char* tool : kTools)
        if (name == tool) return true;
    return false;
}
inline bool good_token(const std::string& token) {
    return !token.empty() && token.find_first_not_of("0123456789abcdef") == std::string::npos;
}

// ==================== THE SCRIPT ====================
// For every frame, at document start. Empty for a token that is not [0-9a-f]+.
inline std::string script(const std::string& token, bool private_tab) {
    if (!good_token(token)) return {};
    std::string js = "(function(){if(location.protocol!=='webkit-pdfjs-viewer:')return;\n"
                     "var token='" + token + "',priv=" + (private_tab ? "true" : "false") + ";";
    js += R"JS(
try{
var P={};
try{var old=JSON.parse(localStorage.getItem('pdfjs.preferences'));if(old&&typeof old==='object'&&!Array.isArray(old))P=old;}catch(e){}
P.enableSignatureEditor=true;P.enableComment=true;P.enableHighlightFloatingButton=true;
if(priv)P.enableScripting=false;else delete P.enableScripting;
try{localStorage.setItem('pdfjs.preferences',JSON.stringify(P));}catch(e){}
if(window.parent!==window.top||window===window.top)return;
var handler=window.webkit.messageHandlers.horeyeus;
function send(word){try{handler.postMessage('pdf-state:'+token+':'+word);}catch(e){}}
var ids={mark:'editorHighlightButton',text:'editorFreeTextButton',comment:'editorCommentButton',draw:'editorInkButton',
picture:'editorStampButton',sign:'editorSignatureButton'};
var doc=null,last='clean',savedHash,failed=false,saving=0,timer=0;
function app(){return window.PDFViewerApplication;}
function hashOf(){try{return doc.annotationStorage.serializable.hash;}catch(e){return undefined;}}
function writing(){
  var all=document.querySelectorAll('.freeTextEditor .internal');
  for(var i=0;i<all.length;i++){var c=all[i].getAttribute('contenteditable');
    if((c==='true'||c==='')&&String(all[i].textContent).trim())return true;}
  var field=document.querySelector('#commentManagerDialog[open] textarea');
  return !!(field&&String(field.value).trim());
}
function look(){
  try{
    if(!doc||saving)return;
    var A=app(),s=doc.annotationStorage,word;
    if(failed||A._annotationStorageModified===true||writing()||(savedHash!==undefined&&hashOf()!==savedHash))word='changed';
    else word=s.size>0?'saved':'clean';
    if(word!==last){last=word;send(word);}
  }catch(e){}
}
function bad(){failed=true;last='failed';send('failed');look();}
function wrap(obj,name){
  var old=obj[name];
  obj[name]=function(){try{if(typeof old==='function')return old.apply(this,arguments);}finally{look();}};
}
function start(d){
  doc=d;savedHash=undefined;failed=false;saving=0;last='clean';
  var list=[];
  function shown(id){var b=document.getElementById(id);
    return !!b&&!b.hasAttribute('hidden')&&!(b.parentElement&&b.parentElement.hasAttribute('hidden'));}
  for(var name in ids)if(shown(ids[name]))list.push(name);
  if(document.getElementById('downloadButton'))list.push('save');
  send('tools:'+list.join(','));
  var s=d.annotationStorage;
  wrap(s,'onSetModified');wrap(s,'onResetModified');
  var save=d.saveDocument;
  d.saveDocument=function(){
    var hash=hashOf(),result;
    saving++;
    try{result=save.apply(this,arguments);}catch(e){saving--;if(d===doc)bad();throw e;}
    return result.then(function(data){if(d===doc){saving--;savedHash=hash;failed=false;look();}return data;},
      function(error){if(d===doc){saving--;bad();}throw error;});
  };
  look();
}
var ticks=0,poll=setInterval(function(){
  try{
    if(++ticks>3000)clearInterval(poll);
    var A=app(),d=A&&A.pdfDocument;
    // The viewer sets its own callbacks a little after the document; wrapping earlier would be overwritten.
    if(d&&d!==doc&&typeof d.annotationStorage.onSetModified==='function')start(d);
  }catch(e){}
},200);
function later(){try{clearTimeout(timer);timer=setTimeout(look,150);}catch(e){}}
['input','keyup','pointerup','paste'].forEach(function(type){document.addEventListener(type,later,true);});
function press(id){
  var b=document.getElementById(id);
  if(b&&!b.classList.contains('toggled')&&b.getAttribute('aria-expanded')!=='true')b.click();
}
function download(){var b=document.getElementById('downloadButton');if(b)b.click();}
function save_file(){
  var A=app(),mode=A&&A.pdfViewer?A.pdfViewer.annotationEditorMode:0;
  if(!(mode>0)){download();return;}
  var done=false,wait=0;
  function go(){if(done)return;done=true;clearTimeout(wait);
    try{A.eventBus.off('annotationeditormodechanged',ended);}catch(e){}
    download();}
  function ended(ev){if(ev&&ev.mode===0)go();}
  A.eventBus.on('annotationeditormodechanged',ended);
  wait=setTimeout(go,500);
  A.eventBus.dispatch('switchannotationeditormode',{source:window,mode:0});
}
window.addEventListener('message',function(e){
  try{
    var data=e.data;
    if(e.source!==window.parent||!data||typeof data!=='object'||data.perowPdf!==token)return;
    e.stopImmediatePropagation();
    if(data.tool==='save')save_file();
    else if(Object.prototype.hasOwnProperty.call(ids,data.tool))press(ids[data.tool]);
  }catch(x){}
},true);
}catch(e){}
})();)JS";
    return js;
}

// For the top document of a PDF tab. Empty for an unknown tool or a bad token.
inline std::string command_js(const std::string& token, const std::string& tool) {
    if (!good_token(token) || !known_tool(tool)) return {};
    return "(function(){try{document.querySelector('iframe').contentWindow.postMessage({perowPdf:'" + token + "',tool:'" +
           tool + "'},'webkit-pdfjs-viewer://pdfjs');}catch(e){}})();";
}

// ==================== MESSAGES ====================
enum class Word { None, Tools, Changed, Saved, Clean, Failed };
struct Message {
    Word word = Word::None;
    std::vector<std::string> tools;
};

// Anything but "pdf-state:<token>:<known word>" of at most kMaxMessage bytes is Word::None.
inline Message read_message(const std::string& msg, const std::string& token) {
    Message out;
    if (token.empty() || msg.size() > kMaxMessage) return out;
    const std::string head = kPrefix + token + ":";
    if (msg.rfind(head, 0) != 0) return out;
    const std::string word = msg.substr(head.size());
    if (word == "changed") out.word = Word::Changed;
    else if (word == "saved") out.word = Word::Saved;
    else if (word == "clean") out.word = Word::Clean;
    else if (word == "failed") out.word = Word::Failed;
    else if (word.rfind("tools:", 0) == 0) {
        out.word = Word::Tools;
        for (std::size_t from = 6; from < word.size();) {
            std::size_t end = word.find(',', from);
            if (end == std::string::npos) end = word.size();
            const std::string name = word.substr(from, end - from);
            bool seen = false;
            for (const std::string& have : out.tools) seen = seen || have == name;
            if (!seen && known_tool(name)) out.tools.push_back(name);
            from = end + 1;
        }
    }
    return out;
}

// ==================== ONE TAB ====================
// The browser's side. "saved" from the viewer only says that it handed the data over; the entries count as saved when
// the download of them has finished as well. In doubt they stay unsaved: a question too many loses nothing.
class State {
public:
    std::vector<std::string> tools;  // of the Tools message

    void on_word(Word word) {
        switch (word) {
            case Word::Changed:
                unsaved_ = entries_ = changed_ = true;
                finished_ok_ = false;
                break;
            case Word::Saved:
                entries_ = true;
                changed_ = failed_ = false;
                if (!saving_ && finished_ok_) unsaved_ = false;  // the download was quicker than this message
                break;
            case Word::Clean:
                unsaved_ = entries_ = changed_ = failed_ = false;
                break;
            case Word::Failed:
                failed_ = true;
                finished_ok_ = false;
                break;
            case Word::Tools:
            case Word::None:
                break;
        }
    }
    void save_started() {
        saving_ = true;
        finished_ok_ = false;
    }
    // True when the file that was written counts: it arrived and the viewer did not fail to put the entries in.
    // (After a failure the viewer downloads the file without them.)
    bool save_finished(bool ok) {
        const bool counted = ok && !failed_;
        saving_ = failed_ = false;
        finished_ok_ = counted;
        if (counted && !changed_) unsaved_ = false;
        return counted;
    }
    void reset() { *this = State(); }
    bool unsaved() const { return unsaved_; }
    bool has_entries() const { return entries_; }  // something is on the PDF since it was opened

private:
    bool unsaved_ = false, entries_ = false;
    bool changed_ = false;  // "changed" after the last "saved"
    bool saving_ = false, failed_ = false, finished_ok_ = false;
};

// ==================== NAMES ====================
inline constexpr std::size_t kMaxFileName = 200;  // bytes
inline constexpr std::size_t kMaxShortName = 48;  // characters

namespace detail {
inline std::string lower(std::string text) {
    for (char& c : text)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text;
}
inline bool valid_utf8(const std::string& text) {
    for (std::size_t i = 0; i < text.size();)
        if (page_question::detail::next_point(text, i) < 0) return false;
    return true;
}
inline std::string percent_decoded(const std::string& text) {
    auto hex = [](char c) {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    };
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size() && hex(text[i + 1]) >= 0 && hex(text[i + 2]) >= 0) {
            out += static_cast<char>(hex(text[i + 1]) * 16 + hex(text[i + 2]));
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}
inline std::string last_of_address(const std::string& address) {
    if (lower(address.substr(0, 5)) == "data:") return {};
    std::string path = address.substr(0, address.find_first_of("?#"));
    const std::size_t mark = path.find("://");
    if (mark != std::string::npos) {  // the host is not a file name
        const std::size_t slash = path.find('/', mark + 3);
        path = slash == std::string::npos ? std::string() : path.substr(slash);
    }
    const std::string last = path.substr(path.find_last_of('/') + 1);
    const std::string decoded = percent_decoded(last);
    return valid_utf8(decoded) ? decoded : last;
}
inline std::string trimmed(const std::string& text) {
    const std::size_t first = text.find_first_not_of(". ");
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(". ") - first + 1);
}
// Where "(edited)", "(edited)-1" or "(edited) (1)" at the end of the stem begins; npos when the stem has none.
inline std::size_t edited_mark(const std::string& stem) {
    const std::size_t at = stem.rfind("(edited)");
    if (at == std::string::npos) return std::string::npos;
    std::string rest = stem.substr(at + 8);
    if (!rest.empty()) {
        std::size_t from = 0, to = rest.size();
        if (rest[0] == '-') from = 1;
        else if (rest.size() > 3 && rest.compare(0, 2, " (") == 0 && rest.back() == ')') from = 2, --to;
        else return std::string::npos;
        if (from >= to || rest.substr(from, to - from).find_first_not_of("0123456789") != std::string::npos)
            return std::string::npos;
    }
    return at > 0 && stem[at - 1] == ' ' ? at - 1 : at;
}
inline void cut_bytes(std::string& text, std::size_t most) {
    if (text.size() <= most) return;
    while (most > 0 && (static_cast<unsigned char>(text[most]) & 0xC0) == 0x80) --most;
    text.resize(most);
}
}  // namespace detail

// The name to save under. `offered_name` (from the server's answer) wins over the address; both are from outside.
inline std::string file_name(const std::string& address, const std::string& offered_name, bool edited) {
    std::string name = offered_name.empty() ? detail::last_of_address(address) : offered_name;
    name = name.substr(name.find_last_of("/\\") + 1);  // npos + 1 is 0
    std::string kept;  // without control characters; clean() would make a space of a line break
    for (const char c : name)
        if (static_cast<unsigned char>(c) >= 0x20) kept += c;
    name = page_question::clean(kept, false, false, kept.size());  // C1 and direction characters, broken UTF-8
    for (char& c : name)
        if (std::string_view("<>:\"|?*").find(c) != std::string_view::npos) c = '_';

    std::string ending = ".pdf";
    const std::size_t last = name.find_last_not_of(". ");
    name.resize(last == std::string::npos ? 0 : last + 1);
    if (name.size() >= 4 && detail::lower(name.substr(name.size() - 4)) == ".pdf") {
        ending = name.substr(name.size() - 4);
        name.resize(name.size() - 4);
    }
    std::string stem = detail::trimmed(name), mark;
    if (stem.empty()) stem = "document";
    const std::size_t at = detail::edited_mark(stem);
    if (at != std::string::npos) {
        mark = stem.substr(at);
        stem.resize(at);
        detail::cut_bytes(mark, 40);
    } else if (edited) {
        mark = " (edited)";
    }
    detail::cut_bytes(stem, kMaxFileName - ending.size() - mark.size());
    while (!stem.empty() && (stem.back() == ' ' || stem.back() == '.')) stem.pop_back();
    return stem + mark + ending;
}

// For a button or a sentence: at most kMaxShortName characters, cut in the middle, the ending stays.
inline std::string short_file_name(const std::string& name) {
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < name.size(); ++i)
        if ((static_cast<unsigned char>(name[i]) & 0xC0) != 0x80) starts.push_back(i);
    const std::size_t count = starts.size();
    if (count <= kMaxShortName) return name;
    const std::size_t dot = name.rfind('.');
    std::size_t ending = 0;  // characters
    if (dot != std::string::npos)
        for (std::size_t i = count; i-- > 0 && count - i <= 10;)
            if (starts[i] == dot) { ending = count - i; break; }
    const std::size_t keep = kMaxShortName - 1 - ending, head = (keep + 1) / 2, tail = keep - head;
    return name.substr(0, starts[head]) + "\xE2\x80\xA6" + name.substr(starts[count - ending - tail]);
}

// The address the viewer downloads the file from.
inline bool is_viewer_blob(const std::string& address) { return address.rfind("blob:webkit-pdfjs-viewer:", 0) == 0; }

// ==================== TEXTS ====================
// All in English, for ui_i18n::say(). A file name is only ever in the middle of a sentence.
struct MenuRow {
    const char* tool;
    const char* label;
    const char* icon;  // a name of gtk_icons.hpp
};
inline const std::vector<MenuRow>& menu_rows() {
    static const std::vector<MenuRow> rows = {
        {"mark", "Mark text", "marker"},    {"text", "Write on the page", "text"},
        {"comment", "Comment", "comment"},  {"sign", "Sign", "pen"},
        {"save", "Save with my entries", "download"},
    };
    return rows;
}
inline const char* sign_notice() {
    return "This puts your signature on the page as a picture. It is not a digital certificate signature.";
}
inline const char* question_title() { return "Save your entries?"; }
inline std::string question_text(const std::string& name) { return "Your entries in \"" + name + "\" are not saved."; }
inline const char* cancel_button() { return "Cancel"; }
inline const char* close_button() { return "Close without saving"; }
inline const char* leave_button() { return "Leave without saving"; }
inline const char* save_button() { return "Save"; }
inline const char* saving_button() { return "Saving\xE2\x80\xA6"; }
inline const char* retry_button() { return "Try again"; }
inline const char* failed_text() { return "The file could not be saved. The tab stays open."; }
inline const char* list_words() { return "entries not saved"; }
inline const char* list_note() { return "Entries in PDFs are saved only one by one."; }
inline std::string saved_text(const std::string& file) { return "Saved as " + file + "."; }

}  // namespace horeyeus::pdf_tools
