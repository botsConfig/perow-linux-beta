// The leftovers of the ports that have rules of their own. Included by tests/test_unit_6.cpp; kRunOrder in
// tests/test_suite.cpp says when it runs.
#include "../src/onion_rule.hpp"
#include "../src/ui_i18n.hpp"

static int run_m13_tests() {
    namespace on = horeyeus::onion;

    // macOS: the block rule for what a page loads by itself says the same as the navigation rule.
    auto ruled = [](const std::string& url) {
        for (const char* filter : on::kContentRuleFilters)
            if (std::regex_search(url, std::regex(filter, std::regex::icase))) return true;
        return false;
    };
    for (const char* url : {"http://abc.onion/", "https://abc.onion/a.png", "wss://x.y.abc.onion/socket", "http://abc.onion./x",
                            "https://abc.onion:8080/", "http://u:p@abc.onion/", "HTTP://ABC.ONION/", "http://abc.onion",
                            "https://abc.onion?q=1"})
        CHECK(ruled(url) && on::is_onion_url(url), std::string("m13: .onion is blocked: ") + url);
    for (const char* url : {"http://abc.onion.example.com/", "https://example.com/abc.onion/", "https://example.com/?u=http://a.onion/",
                            "https://abconion.com/", "http://onion/", "https://a.com:80@b.org/x.onion", "perow://home/"})
        CHECK(!ruled(url) && !on::is_onion_url(url), std::string("m13: not a .onion host: ") + url);
    const std::string json = on::content_rules_json();
    CHECK(json.front() == '[' && json.back() == ']' && json.find("\"type\":\"block\"") != std::string::npos &&
              json.find("\\\\.onion") != std::string::npos,
          "m13: the rule list is JSON with the backslashes escaped");

    // Texts of the QR page, of failed downloads and of the file chooser in all five languages.
    std::string untranslated;
    for (const char* lang : {"de", "es", "fr", "ru", "zh"})
        for (const char* text : {"There is no address to show.", "This address is too long for a QR code (up to 213 bytes).",
                                 "Disk full or no permission to write", "Network problem", "Cancelled", "Download failed",
                                 "Files PEROW can show", "All files"})
            if (horeyeus::ui_i18n::plain(lang, text) == text) untranslated += std::string(" ") + lang + ":" + text;
    CHECK(untranslated.empty(), "m13: translated:" + untranslated);
    for (const char* lang : {"de", "es", "fr", "ru", "zh"})
        for (const char* reason : {"Disk full or no permission to write", "Network problem", "Cancelled", "Download failed"})
            CHECK(horeyeus::ui_i18n::plain(lang, std::string("Failed: ") + reason).find(reason) == std::string::npos,
                  std::string("m13: the reason of a failed download is translated too: ") + lang + " " + reason);
    return 0;
}
