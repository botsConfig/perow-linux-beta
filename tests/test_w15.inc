// Faults of the first Windows test round, part B: what lives in shared headers. Included by tests/test_unit_6.cpp;
// kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/ai_service.hpp"
#include "../src/builtin_pages.hpp"
#include "test_crypto.hpp"

static int run_w15_tests() {
    namespace ai = horeyeus::ai;
    // The AI page asks for its status every second, on the window's thread: a slow answer of Ollama must not be
    // waited for there.
    {
        const auto base = test_tmp_path("w15-" + horeyeus::UserConfig::new_bridge_token().substr(0, 8));
        test_crypto::PlatformCryptoBackend crypto;
        ai::SecretStore secrets{crypto, nullptr, base / "sec"};
        std::atomic<int> asked{0};
        horeyeus::UserConfig cfg;
        std::chrono::milliseconds first{0}, second{0};
        std::string later;
        {
            ai::AiService svc{secrets, base, [&](const ai::HttpRequest&) {
                                  ++asked;
                                  std::this_thread::sleep_for(std::chrono::milliseconds(1500));
                                  ai::HttpResult r;
                                  r.status = 200;
                                  r.body = R"({"models":[]})";
                                  return r;
                              }};
            const auto timed = [&] {
                const auto at = std::chrono::steady_clock::now();
                svc.status_json(cfg, true);
                return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - at);
            };
            first = timed();
            second = timed();
            std::this_thread::sleep_for(std::chrono::milliseconds(1700));
            later = svc.status_json(cfg, true);
        }
        CHECK(first < std::chrono::milliseconds(700) && second < std::chrono::milliseconds(400),
              "w15: the status of the AI page does not wait for Ollama");
        CHECK(later.find("\"ollama\":true") != std::string::npos, "w15: the answer of Ollama arrives with a later status");
    }
    // The start page of an isolated or Tor tab shows nothing of the history.
    {
        horeyeus::UserConfig cfg;
        cfg.home_sites = "visited";
        horeyeus::BookmarkManager bm;
        horeyeus::PrivacyManager pm;
        for (int i = 0; i < 4; ++i) pm.record_history("https://often.example/page");
        horeyeus::home_day::Day day;
        const auto page = [&](bool is_private) {
            day.is_private = is_private;
            horeyeus::home_day::source() = [day] { return day; };
            const std::string html = horeyeus::build_home_page_html(bm, cfg, &pm);
            horeyeus::home_day::source() = nullptr;
            return html;
        };
        CHECK(page(false).find("often.example") != std::string::npos, "w15: a normal start page shows the site visited often");
        CHECK(page(true).find("often.example") == std::string::npos, "w15: a private start page carries no history at all");
    }
    // The menu's "Language" of Windows opens the settings at the language choice.
    {
        horeyeus::ExtensionsManager extensions;
        horeyeus::PrivacyManager pm;
        const std::string html = horeyeus::build_settings_page_html(horeyeus::UserConfig(), extensions, "general", &pm);
        CHECK(html.find("id=\"language\" data-lang-picker") != std::string::npos && html.find("h==='language'") != std::string::npos,
              "w15: the language choice has its own anchor");
    }
    return 0;
}
