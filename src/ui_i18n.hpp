#pragma once
// PEROW built-in page languages (by roman a. s. arco).
// Translates only the browser's own perow:// pages from static dictionaries (ui_i18n_data.hpp,
// generated data; its generator is not in this repository). Web pages are never touched and nothing is sent anywhere.
// English is the default: with ui_language=en a page is served unchanged (settings adds a picker).

#include "config.hpp"
#include "ui_i18n_data.hpp"
#include "ui_i18n_fr_extra.hpp"
#include "ui_i18n_more_de.hpp"
#include "ui_i18n_more_es.hpp"
#include "ui_i18n_more_fr.hpp"
#include "ui_i18n_more_ru.hpp"
#include "ui_i18n_more_zh.hpp"

#include <filesystem>
#include <fstream>
#include <string>

namespace horeyeus::ui_i18n {

// ==================== LANGUAGE LOOKUP AND TRANSLATION ====================
inline bool is_supported(const std::string& lang) {
    return lang == "en" || lang == "fr" || lang == "de" || lang == "ru" || lang == "es" || lang == "zh";
}

// "fr" from ".../?lang=fr" or "...&lang=fr#x"; "" when absent or unsupported.
inline std::string lang_from_uri(const std::string& uri) {
    size_t q = uri.find('?');
    if (q == std::string::npos) return "";
    size_t p = uri.find("lang=", q);
    while (p != std::string::npos && uri[p - 1] != '?' && uri[p - 1] != '&') p = uri.find("lang=", p + 5);
    if (p == std::string::npos) return "";
    std::string v = uri.substr(p + 5, 2);
    return is_supported(v) ? v : "";
}

// The hand-written additions of one language (ui_i18n_more_<lang>.hpp): pieces of entry lines, ending in nullptr.
inline const char* const* more_parts(const std::string& lang) {
    if (lang == "de") return ui_i18n_data::kMore_de;
    if (lang == "es") return ui_i18n_data::kMore_es;
    if (lang == "fr") return ui_i18n_data::kMore_fr;
    if (lang == "ru") return ui_i18n_data::kMore_ru;
    if (lang == "zh") return ui_i18n_data::kMore_zh;
    return nullptr;
}

// The script that adds them to the dictionary of that language; "" for English and unknown codes.
inline std::string more_script(const std::string& lang) {
    const char* const* parts = more_parts(lang);
    if (!parts) return "";
    return "<script>(function(){var x={" + ui_i18n_data::join(parts) +
           "};var p=window.__HOREYEUS_I18N__;if(p&&p.lang==='" + lang + "')Object.assign(p.d,x);})();</script>";
}

// Wraps a built-in page. with_picker adds the language selector (settings page), which switches by
// navigating to perow://settings/?lang=<code> — handled by the scheme handler, not the bridge.
inline std::string localize(const std::string& html, const std::string& lang_in, bool with_picker) {
    const std::string lang = is_supported(lang_in) ? lang_in : "en";
    if (lang == "en" && !with_picker) return html;
    std::string inject = "<script>window.__HOREYEUS_FORCE_LANG__=\"" + lang + "\";";
    inject += with_picker ? "window.__HOREYEUS_LANG_URL__=\"perow://settings/?lang=\";"
                          : "window.__HOREYEUS_NO_LANG_PICKER__=1;";
    inject += "</script>";
    if (lang != "en") {
        const char* const* parts = ui_i18n_data::dict_parts(lang);
        if (parts) inject += "<script>" + ui_i18n_data::join(parts) + "</script>";
        if (lang == "fr") inject += ui_i18n_data::kFrenchExtra;
        inject += more_script(lang);
    }
    inject += "<script>" + ui_i18n_data::join(ui_i18n_data::kRuntimeJs) + "</script>";
    // The runtime must run while the document is still loading, so place it early in <head>.
    size_t at = html.find("<head>");
    if (at != std::string::npos) return html.substr(0, at + 6) + inject + html.substr(at + 6);
    at = html.find("<title>");
    if (at != std::string::npos) return html.substr(0, at) + inject + html.substr(at);
    return inject + html;
}

// ==================== INSTALLER LANGUAGE SEED ====================
// Installer hand-off (<data_root>/language.seed, e.g. "fr"), read once then deleted
inline bool consume_language_seed(UserConfig& cfg, const std::string& data_root) {
    const std::filesystem::path p = std::filesystem::path(data_root) / "language.seed";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return false;
    std::string text;
    if (std::filesystem::file_size(p, ec) <= 64 && !ec) {
        std::ifstream in(p, std::ios::binary);
        std::getline(in, text);
    }
    while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.pop_back();
    std::filesystem::remove(p, ec);
    if (text.size() >= 2) text = text.substr(0, 2);
    for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (!is_supported(text)) return false;
    cfg.ui_language = text;
    return true;
}

} // namespace horeyeus::ui_i18n
