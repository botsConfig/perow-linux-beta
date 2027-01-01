#pragma once
// Tools at the selected text, the part without a window: what is read from the page, when a bar is offered and which
// buttons it has. The page's answer is untrusted; nothing here leaves the computer. Include selection_bar_api.hpp.
#include "selection_bar_api.hpp"
#include "passkeys.hpp"  // json_parse
#include "quick_answers.hpp"
#include "site_modes.hpp"  // host_of_url
#include "ui_life.hpp"     // clean_selection

#include <cmath>
#include <locale>
#include <sstream>

namespace horeyeus::selection_bar {

inline constexpr size_t kMaxReadChars = 100000;       // the script sends no more of a selection
inline constexpr size_t kMaxJsonBytes = 700 * 1024;   // enough for that many characters, however they are escaped
inline constexpr size_t kSearchChars = 200;           // longer: no Search
inline constexpr size_t kLinkChars = 2000;            // longer: no link to the text
inline constexpr size_t kShownChars = 40;             // of the selection or a result, in a label or a tooltip

// Answers {"text":"...","field":false,"cut":false}. A selection or focus in a field or an editable element gives field=true and no
// text, so that nothing typed (a password) is ever read. With the focus in a frame the main page's selection is old.
inline std::string read_script() {
    return "(function(){try{var d=document,a=d.activeElement;"
           "while(a&&a.shadowRoot&&a.shadowRoot.activeElement)a=a.shadowRoot.activeElement;"
           "function ed(e){for(;e;e=e.parentNode||e.host){if(e.nodeType===1){var t=e.tagName;"
           "if(t==='INPUT'||t==='TEXTAREA'||t==='SELECT'||e.isContentEditable)return true;}}return false;}"
           "var s=window.getSelection(),g=a?a.tagName:'';"
           "var f=g==='INPUT'||g==='TEXTAREA'||g==='SELECT'||!!(a&&a.isContentEditable)||d.designMode==='on'||"
           "!!(s&&(ed(s.anchorNode)||ed(s.focusNode)));"
           "var t=f||!s||g==='IFRAME'||g==='FRAME'?'':String(s),m=" + std::to_string(kMaxReadChars) + ";"
           "return JSON.stringify({text:t.slice(0,m),field:f,cut:t.length>m});}catch(_){return ''}})()";
}

// Anything that is not the script's object gives ok=false. Control characters other than line breaks and tabs go.
inline Read parse(const std::string& json) {
    Read out;
    if (json.size() > kMaxJsonBytes) return out;
    passkeys::Json root;
    if (!passkeys::json_parse(json, root, 4)) return out;
    const passkeys::Json* text = root.find("text");
    const passkeys::Json* field = root.find("field");
    if (!text || !text->is_string() || !field || !field->is_bool()) return out;
    out.ok = true;
    out.field = field->boolean;
    const passkeys::Json* cut = root.find("cut");
    out.cut = cut && cut->is_bool() && cut->boolean;
    for (const char c : text->string) {
        const auto b = static_cast<unsigned char>(c);
        if ((b < 0x20 && c != '\n' && c != '\t') || b == 0x7f) continue;
        out.text.push_back(c);
    }
    return out;
}

// One line of at most kShownChars characters, the last one an ellipsis when something is left out.
inline std::string shown(const std::string& text) {
    const std::string line = ui_life::clean_selection(text, kShownChars + 1);
    if (quick_answers::detail::char_count(line) <= kShownChars) return line;
    return ui_life::clean_selection(line, kShownChars - 1) + "\xE2\x80\xA6";
}

namespace detail {

// A bare measure and what it is turned into. `symbols` count as written; `words` in any case. `spaced`: the symbol only
// counts with a space before it ("5G", "1st" and "5m" are no measures).
struct Measure {
    const char* symbols;
    const char* words;
    const char* from;
    const char* to;
    bool spaced;
};

inline constexpr Measure kMeasures[] = {
    {"mm", "millimeter|millimeters|millimetre|millimetres", "mm", "in", false},
    {"cm", "centimeter|centimeters|centimetre|centimetres", "cm", "in", false},
    {"m", "", "m", "ft", true},
    {"", "meter|meters|metre|metres", "m", "ft", false},
    {"km", "kilometer|kilometers|kilometre|kilometres", "km", "mi", false},
    {"in", "", "in", "cm", true},
    {"", "inch|inches", "in", "cm", false},
    {"ft", "foot|feet", "ft", "m", false},
    {"yd", "yard|yards|yds", "yd", "m", false},
    {"mi", "mile|miles", "mi", "km", false},
    {"nmi", "nautical mile|nautical miles", "nmi", "km", false},
    {"g", "", "g", "oz", true},
    {"", "gram|grams|gramme|grammes", "g", "oz", false},
    {"kg", "kgs|kilo|kilos|kilogram|kilograms", "kg", "lb", false},
    {"", "tonne|tonnes", "t", "lb", false},
    {"oz", "ounce|ounces", "oz", "g", false},
    {"lb", "lbs|pound|pounds", "lb", "kg", false},
    {"st", "", "st", "kg", true},
    {"", "stone|stones", "st", "kg", false},
    {"\xC2\xB0" "C|\xE2\x84\x83", "celsius|centigrade", "c", "f", false},
    {"C", "", "c", "f", true},
    {"\xC2\xB0" "F|\xE2\x84\x89", "fahrenheit", "f", "c", false},
    {"F", "", "f", "c", true},
    {"", "kelvin|kelvins", "kelvin", "c", false},
    {"mL|ml", "milliliter|milliliters|millilitre|millilitres", "ml", "fl oz", false},
    {"cL|cl", "centiliter|centiliters|centilitre|centilitres", "cl", "fl oz", false},
    {"dL|dl", "deciliter|deciliters|decilitre|decilitres", "dl", "fl oz", false},
    {"L|l", "liter|liters|litre|litres", "l", "gal", false},
    {"tsp", "teaspoon|teaspoons", "tsp", "ml", false},
    {"tbsp", "tablespoon|tablespoons", "tbsp", "ml", false},
    {"fl oz", "floz|fluid ounce|fluid ounces", "fl oz", "ml", false},
    {"", "cup|cups", "cup", "ml", false},
    {"", "pint|pints", "pint", "l", false},
    {"qt", "quart|quarts", "qt", "l", false},
    {"gal", "gallon|gallons", "gal", "l", false},
    {"km/h|kmh|kph|kmph", "", "km/h", "mph", false},
    {"mph", "", "mph", "km/h", false},
    {"kn|kt|kts", "knot|knots", "kn", "km/h", false},
    {"m/s", "", "m/s", "km/h", false},
    {"ft/s", "", "ft/s", "m/s", false},
};

inline bool one_of(const std::string& list, const std::string& word) {
    if (word.empty()) return false;
    return ("|" + list + "|").find("|" + word + "|") != std::string::npos;
}

// The conversion of "12 miles" as quick_answers asks for it ("12 mi in km"), or "".
inline std::string measure_question(const std::string& s) {
    size_t at = !s.empty() && s[0] == '-' ? 1 : 0;
    const size_t first = at;
    while (at < s.size() && (quick_answers::detail::is_digit(s[at]) || s[at] == '.' || s[at] == ',')) ++at;
    if (at == first) return "";
    const std::string number = s.substr(0, at);
    const bool spaced = at < s.size() && s[at] == ' ';
    const std::string unit = s.substr(at + (spaced ? 1 : 0));
    if (unit.find('|') != std::string::npos) return "";
    const std::string lower = quick_answers::detail::lower(unit);
    for (const Measure& m : kMeasures)
        if (((spaced || !m.spaced) && one_of(m.symbols, unit)) || one_of(m.words, lower))
            return number + " " + m.from + " in " + m.to;
    return "";
}

// Three significant digits, whole numbers from 100 on.
inline std::string rounded(const std::string& number) {
    std::istringstream in(number);
    in.imbue(std::locale::classic());
    double v = 0;
    if (!(in >> v) || !std::isfinite(v)) return number;
    const double a = std::fabs(v);
    if (a >= 100) return quick_answers::detail::format(std::round(v));
    if (a == 0) return "0";
    const double scale = std::pow(10.0, 2 - std::floor(std::log10(a)));
    return quick_answers::detail::format(std::round(v * scale) / scale);
}

}  // namespace detail

// The result shown for a selected sum or measure ("12", "19.3 km"), or "".
inline std::string result_of(const std::string& line) {
    if (line.size() > quick_answers::detail::kMaxChars * 4 ||
        quick_answers::detail::char_count(line) > quick_answers::detail::kMaxChars) return "";
    std::string s = quick_answers::detail::clean(line);
    for (size_t p; (p = s.find("\xE2\x88\x92")) != std::string::npos;) s.replace(p, 3, "-");  // the minus sign
    while (!s.empty() && std::string(".,;:!? ").find(s.back()) != std::string::npos) s.pop_back();
    const std::string question = detail::measure_question(s);
    const auto a = quick_answers::answer(question.empty() ? s : question);
    if (!a) return "";
    const size_t eq = a->label.rfind(" = ");
    const std::string tail = eq == std::string::npos ? a->value : a->label.substr(eq + 3);
    if (tail == a->value) return a->value;  // a sum or a percentage
    const size_t space = tail.find(' ');     // a conversion: "19.312128 km"
    if (space == std::string::npos) return tail;
    return detail::rounded(tail.substr(0, space)) + tail.substr(space);
}

// The host as the list of websites keeps it; "" for perow, go, goudp and file pages.
inline std::string site_of(const std::string& url) {
    return UserConfig::sanitize_selection_bar_never_sites(site_modes::host_of_url(url));
}

// Whether a selection on this page may get a bar at all; only then is the page asked.
inline bool offered(const UserConfig& cfg, const Place& place) {
    if (!cfg.selection_bar || place.goudp_tab || place.app_window || place.full_screen) return false;
    const std::string host = site_of(place.url);
    return !host.empty() && ("," + cfg.selection_bar_never_sites + ",").find("," + host + ",") == std::string::npos;
}

// The buttons from left to right, then the entries behind "More" (Never, Off). Empty: no bar.
inline std::vector<Button> buttons(const UserConfig& cfg, const Place& place, const Read& read) {
    std::vector<Button> out;
    if (!read.ok || read.field || !offered(cfg, place)) return out;
    const std::string line = ui_life::clean_selection(read.text, kMaxReadChars);
    // A cut selection counts as longer than every limit: nothing is made from the part that was read.
    const size_t chars = read.cut ? kMaxReadChars + 1 : quick_answers::detail::char_count(line);
    if (chars - static_cast<size_t>(std::count(line.begin(), line.end(), ' ')) < 2) return out;
    const std::string result = read.cut ? std::string() : result_of(line);
    if (!result.empty()) out.push_back({Do::Result, shown(result), result});
    out.push_back({Do::Copy, "Copy", read.cut ? "page" : ""});  // "page": the engine copies the whole selection itself
    if (chars <= kSearchChars) out.push_back({Do::Search, "Search", line});
    // A private tab keeps nothing and hands out no address.
    if (!place.is_private) {
        out.push_back({Do::Highlight, "Highlight", ""});
        if (chars <= kLinkChars) out.push_back({Do::Link, "Copy link to selected text", ""});
        out.push_back({Do::Never, "Not on this website", site_of(place.url)});
    }
    out.push_back({Do::Off, "Never show this bar", ""});
    return out;
}

}  // namespace horeyeus::selection_bar
