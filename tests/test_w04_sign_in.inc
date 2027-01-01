// Saved passwords in web pages on a DevTools-protocol port (sign_in_port.hpp). Included by a test unit after CHECK.
#include "../src/sign_in_port.hpp"

static int run_w04_sign_in_tests() {
    namespace hy = horeyeus;
    namespace sp = horeyeus::sign_in_port;

    // The scripts: main frame only, the shared watcher, listener and scan, their own way out.
    const std::string watch = sp::watch_script();
    CHECK(watch.rfind("if(window.top===window){", 0) == 0 && watch.find(hy::sign_in::watch_script()) != std::string::npos,
          "sign-in port: the watcher is the shared one, in the main frame only");
    CHECK(watch.find("window.perowSignInOut(w)") != std::string::npos && watch.find("messageHandlers:{perowSignIn:") != std::string::npos,
          "sign-in port: the watcher talks through its binding");
    const std::string offer = sp::offer_script();
    CHECK(offer.rfind("if(window.top===window){", 0) == 0 && offer.find(hy::save_login::listen_script()) != std::string::npos &&
              offer.find(hy::save_login::scan_script()) != std::string::npos,
          "sign-in port: the offer uses the shared listener and scan");
    CHECK(offer.find("!e.defaultPrevented") != std::string::npos && offer.find("e.formData") != std::string::npos &&
              offer.find("window.perowVaultOut(j)") != std::string::npos,
          "sign-in port: only a form that really goes is scanned");

    sp::Binding b;
    CHECK(sp::parse_binding("{\"name\":\"perowSignInOut\",\"payload\":\"field\",\"executionContextId\":7}", b) &&
              b.name == "perowSignInOut" && b.payload == "field",
          "sign-in port: a binding call is read");
    CHECK(!sp::parse_binding("{\"name\":\"x\"}", b) && !sp::parse_binding("[1]", b) && !sp::parse_binding("{\"name\":1,\"payload\":\"a\"}", b),
          "sign-in port: anything else is no binding call");

    CHECK(sp::main_frame_id("{\"frameTree\":{\"frame\":{\"id\":\"AB12\",\"url\":\"https://a.example/\"},"
                            "\"childFrames\":[{\"frame\":{\"id\":\"CD\"}}]}}") == "AB12",
          "sign-in port: the main frame of a frame tree");
    CHECK(sp::main_frame_id("{}").empty() && sp::main_frame_id("nonsense").empty(), "sign-in port: no frame tree, no frame");
    CHECK(sp::context_id("{\"executionContextId\":12}") == 12 && sp::context_id("{\"executionContextId\":\"12\"}") == 0 &&
              sp::context_id("{}") == 0,
          "sign-in port: the id of the isolated world");
    CHECK(sp::evaluate_string("{\"result\":{\"type\":\"string\",\"value\":\"ok\"}}") == "ok" &&
              sp::evaluate_string("{\"result\":{\"type\":\"number\",\"value\":1}}").empty() &&
              sp::evaluate_string("{\"result\":{\"type\":\"string\",\"value\":\"ok\"},\"exceptionDetails\":{}}").empty(),
          "sign-in port: what a fill script returned");

    CHECK(sp::press_arms(false, true) && !sp::press_arms(true, true) && !sp::press_arms(false, false),
          "sign-in port: a held Enter chooses nothing");
    CHECK(sp::next_stop(0, 3, false) == 1 && sp::next_stop(2, 3, false) == 0 && sp::next_stop(0, 3, true) == 2 &&
              sp::next_stop(3, 3, false) == 0 && sp::next_stop(3, 3, true) == 2 && sp::next_stop(0, 0, false) == 0,
          "sign-in port: Up, Down and Tab go round the list");

    const auto width = [](const std::wstring& s) { return static_cast<int>(s.size()) * 10; };
    CHECK(sp::cut_middle(L"anna@shop.example", 500, width) == L"anna@shop.example", "sign-in port: a short name is whole");
    const std::wstring cut = sp::cut_middle(L"abcdefghijklmnop", 70, width);
    CHECK(cut == std::wstring(L"abc") + static_cast<wchar_t>(0x2026) + L"nop", "sign-in port: a long name is cut in the middle");
    CHECK(sp::cut_middle(L"abcdef", 5, width) == std::wstring(1, static_cast<wchar_t>(0x2026)), "sign-in port: no room, only the dots");

    // The question that waits: five minutes, then the login is gone.
    hy::save_login_ui::Waiting waiting;
    hy::save_login::Login login{"shop.example", "anna", "Apple-test-1"};
    hy::save_login::Offer save = hy::save_login::offer_for(login, {});
    CHECK(save.kind == hy::save_login::Offer::Save, "sign-in port: an unknown login is offered");
    waiting.hold(login, save, 1000);
    CHECK(waiting.live(1000 + hy::save_login_ui::kLifeMs - 1) && !waiting.live(1000 + hy::save_login_ui::kLifeMs) &&
              waiting.login.password.empty(),
          "sign-in port: a question ends after five minutes and is wiped");
    return 0;
}
