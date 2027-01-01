#pragma once
// Sign in with a saved password on a port whose page engine is driven through the DevTools protocol (by roman a. s.
// arco): the two scripts of a tab, what the protocol's answers say and small rules of the list. Pure logic, no browser
// calls. The scripts are the ones of sign_in.hpp and save_login.hpp; each runs in a script world of its own, where the
// page's scripts can neither see nor call it, and talks through a binding that exists in that world only.

#include "save_login.hpp"
#include "sign_in.hpp"

#include <cstddef>
#include <string>

namespace horeyeus::sign_in_port {

inline constexpr const char* kWatchBinding = "perowSignInOut";  // in sign_in::kWorld
inline constexpr const char* kOfferBinding = "perowVaultOut";   // in kVaultWorld
inline constexpr const char* kVaultWorld = "horeyeus_vault";    // the save listener and every fill

// The watcher of the main frame. On top of "field" and "seen" it says, once after a "field", that the person went on
// with the page: "tab" (with Tab) or "gone" (a key or a click). The host sees neither inside the engine.
inline std::string watch_script() {
    return std::string("if(window.top===window){(function(){var armed=false,out=function(w){"
                       "if(w==='field')armed=true;window.") + kWatchBinding + "(w);};"
           "window.webkit={messageHandlers:{perowSignIn:{postMessage:out}}};"
           "addEventListener('mousedown',function(e){if(e.isTrusted&&armed){armed=false;out('gone');}},true);"
           "addEventListener('keydown',function(e){var k=e.key;if(!e.isTrusted||!armed||k==='Shift'||k==='Control'||"
           "k==='Alt'||k==='Meta'||k==='AltGraph')return;armed=false;out(k==='Tab'&&!e.ctrlKey&&!e.altKey?'tab':'gone');},true);"
           "})();" + sign_in::watch_script() + ";}";
}

// The save listener of the main frame. The engine has no signal that holds a sent form, so the scan runs in the page's
// own task when the form goes: after a submit nothing cancelled, or as a POST starts (form.submit() fires no event).
// The answer holds the password: it goes to the host through the binding and nowhere else, once per action.
inline std::string offer_script() {
    return std::string("if(window.top===window){") + save_login::listen_script() + ";(function(){function send(){var j=" +
           save_login::scan_script() + ";if(!j)return;window." + kOfferBinding + "(j);"
           "var s=window.perowSignIn;if(s){s.form=null;s.sent=0;s.acted=0;}}"
           "addEventListener('submit',function(e){if(e.isTrusted)setTimeout(function(){if(!e.defaultPrevented)send();},0);},true);"
           "if(window.navigation)navigation.addEventListener('navigate',function(e){if(e.formData&&!e.defaultPrevented)send();});"
           "})();}";
}

// ==================== ANSWERS OF THE PROTOCOL ====================
struct Binding {
    std::string name, payload;  // a payload can hold a password: wipe it
};
// The parameters of "Runtime.bindingCalled".
inline bool parse_binding(const std::string& json, Binding& out) {
    passkeys::Json j;
    struct Wipe { passkeys::Json& j; ~Wipe() { save_login::wipe_scan(j); } } wipe{j};
    if (json.size() > 2 * save_login::kMaxScanBytes || !passkeys::json_parse(json, j, 4) || !j.is_object()) return false;
    const passkeys::Json* name = j.find("name");
    const passkeys::Json* payload = j.find("payload");
    if (!name || !name->is_string() || !payload || !payload->is_string()) return false;
    out.name = name->string;
    out.payload = payload->string;
    return true;
}

// The id of the main frame in the answer of "Page.getFrameTree", "" when there is none.
inline std::string main_frame_id(const std::string& json) {
    passkeys::Json j;
    if (!passkeys::json_parse(json, j, 128) || !j.is_object()) return {};
    const passkeys::Json* tree = j.find("frameTree");
    const passkeys::Json* frame = tree && tree->is_object() ? tree->find("frame") : nullptr;
    const passkeys::Json* id = frame && frame->is_object() ? frame->find("id") : nullptr;
    return id && id->is_string() ? id->string : std::string();
}

// "executionContextId" of the answer of "Page.createIsolatedWorld", 0 when there is none.
inline int context_id(const std::string& json) {
    passkeys::Json j;
    if (!passkeys::json_parse(json, j, 4) || !j.is_object()) return 0;
    const passkeys::Json* id = j.find("executionContextId");
    if (!id || id->type != passkeys::Json::Type::Number || id->number < 1 || id->number > 2147483647.0) return 0;
    return static_cast<int>(id->number);
}

// The string a script returned, from the answer of "Runtime.evaluate"; "" for anything else.
inline std::string evaluate_string(const std::string& json) {
    passkeys::Json j;
    if (!passkeys::json_parse(json, j, 8) || !j.is_object() || j.find("exceptionDetails")) return {};
    const passkeys::Json* result = j.find("result");
    const passkeys::Json* value = result && result->is_object() ? result->find("value") : nullptr;
    return value && value->is_string() ? value->string : std::string();
}

// ==================== THE LIST ====================
// A row is chosen only by a key that went down in front of it: `repeat` is the engine's word that the key was down
// already, so a held Enter chooses nothing.
inline bool press_arms(bool repeat, bool on_action) { return on_action && !repeat; }

// Up, Down and Tab: the next of `n` stops. `at` == n means nothing has the keyboard yet.
inline size_t next_stop(size_t at, size_t n, bool back) {
    if (n == 0) return 0;
    if (at >= n) return back ? n - 1 : 0;
    return (at + (back ? n - 1 : 1)) % n;
}

// A name wider than `max_width` is cut in the middle. `width` measures a string.
template <class Width>
std::wstring cut_middle(const std::wstring& text, int max_width, Width width) {
    if (width(text) <= max_width) return text;
    const std::wstring dots(1, static_cast<wchar_t>(0x2026));
    const auto low = [&text](size_t i) { return i < text.size() && text[i] >= 0xDC00 && text[i] <= 0xDFFF; };
    for (size_t keep = text.size(); keep > 0;) {
        --keep;
        size_t head = (keep + 1) / 2, tail = text.size() - keep / 2;
        if (low(head)) --head;  // never half of a surrogate pair
        if (low(tail)) ++tail;
        const std::wstring cut = text.substr(0, head) + dots + text.substr(tail);
        if (width(cut) <= max_width) return cut;
    }
    return dots;
}

}  // namespace horeyeus::sign_in_port
