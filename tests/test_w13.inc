// Tests of Tor on Windows (tor_check.hpp): which ports are asked, what counts as Tor, the words shown, and the
// command line that leaves a WebView2 engine no way around the SOCKS port. Included by tests/test_unit_6.cpp;
// kRunOrder in tests/test_suite.cpp says when it runs.
#include "../src/tor_check.hpp"

static int run_w13_tests() {
    namespace tc = horeyeus::tor_check;
    CHECK((tc::candidates(9050) == std::vector<int>{9050, 9150}), "w13: Tor's two ports, Settings' first");
    CHECK((tc::candidates(9150) == std::vector<int>{9150, 9050}), "w13: Tor Browser's port from Settings");
    CHECK((tc::candidates(1080) == std::vector<int>{1080, 9050, 9150}), "w13: an own port, then the usual ones");
    CHECK(tc::candidates(0).front() == 9050 && tc::candidates(70000).front() == 9050, "w13: a nonsense port is 9050");

    CHECK(tc::greeting() == std::string("\x05\x01\x00", 3), "w13: SOCKS5 greeting, no authentication");
    CHECK(tc::greeting_ok(std::string("\x05\x00", 2)), "w13: accepted");
    CHECK(!tc::greeting_ok(std::string("\x05\xff", 2)) && !tc::greeting_ok("\x05") && !tc::greeting_ok("HTTP/1.1 200"),
          "w13: refused, cut short or not SOCKS");
    CHECK(tc::is_tor_reply("HTTP/1.0 501 Tor is not an HTTP Proxy\r\nContent-Type: text/html\r\n\r\n"), "w13: Tor says so");
    CHECK(!tc::is_tor_reply("") && !tc::is_tor_reply("HTTP/1.1 200 OK\r\n\r\nhello") &&
              !tc::is_tor_reply("x Tor is not an HTTP Proxy"),
          "w13: another server on that port is not Tor");

    const auto only = [](int open) { return [open](int port) { return port == open; }; };
    horeyeus::TorStatus st = tc::status(9050, only(9050));
    CHECK(st.running && st.port == 9050 && st.message == "TOR ACTIVE via socks5://127.0.0.1:9050", "w13: found where asked");
    st = tc::status(9050, only(9150));
    CHECK(st.running && st.proxy_uri == "socks5://127.0.0.1:9150" &&
              st.message == "TOR ACTIVE via existing local daemon socks5://127.0.0.1:9150",
          "w13: Tor Browser's port");
    st = tc::status(1080, only(0));
    CHECK(!st.running && st.port == 1080 && st.message.find("fail-closed") != std::string::npos,
          "w13: none: blocked, and the port of Settings is the one named");

    const std::string args = tc::browser_arguments(9150);
    const auto has = [&](const char* part) { return args.find(part) != std::string::npos; };
    CHECK(has("--proxy-server=socks5://127.0.0.1:9150 "), "w13: everything through the SOCKS port");
    CHECK(has("--proxy-bypass-list=<-loopback> "), "w13: not even local addresses go direct");
    CHECK(has("--host-resolver-rules=\"MAP * ~NOTFOUND , EXCLUDE 127.0.0.1\""), "w13: no name is looked up here");
    CHECK(has("--force-webrtc-ip-handling-policy=disable_non_proxied_udp"), "w13: WebRTC has no direct UDP");
    CHECK(has("--disable-quic") && has("--disable-background-networking") && has("msSmartScreenProtection"),
          "w13: no QUIC, no background requests, no SmartScreen");
    CHECK(!has("direct://") && args.find("--proxy-server", args.find("--proxy-server") + 1) == std::string::npos,
          "w13: one proxy, never a direct fallback");
    return 0;
}
