// Faults of the first Windows test round, part B: what lives in shared headers. Included by tests/test_unit_6.cpp;
// kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/ai_service.hpp"

static int run_w15_tests() {
    namespace ai = horeyeus::ai;
    // The AI page asks for its status every second, on the window's thread: a slow answer of Ollama must not be
    // waited for there.
    {
        const auto base = test_tmp_path("w15-" + horeyeus::UserConfig::new_bridge_token().substr(0, 8));
        horeyeus::passkeys::OpenSslCryptoBackend crypto;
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
    return 0;
}
