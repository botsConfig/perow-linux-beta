#pragma once
// Is the program on a local SOCKS port Tor, and how is a WebView2 engine told to use nothing but that port
// (by roman a. s. arco). Pure: no sockets here, so the tests run everywhere. The Windows side is win_tor.hpp.

#include "tor_proxy.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace horeyeus::tor_check {

// The ports asked, in order: the one from Settings, Tor's service (9050), Tor Browser (9150).
inline std::vector<int> candidates(int preferred) {
    std::vector<int> ports{preferred > 0 && preferred <= 65535 ? preferred : 9050};
    for (int port : {9050, 9150})
        if (port != ports.front()) ports.push_back(port);
    return ports;
}

// SOCKS5 greeting, "no authentication" only, and the one answer that accepts it.
inline std::string greeting() { return std::string("\x05\x01\x00", 3); }
inline bool greeting_ok(std::string_view reply) { return reply.size() >= 2 && reply[0] == '\x05' && reply[1] == '\x00'; }

// Tor's SOCKS port answers a plain HTTP request with a page that says what it is; another SOCKS server does not.
inline std::string http_probe() { return "GET / HTTP/1.0\r\n\r\n"; }
inline bool is_tor_reply(std::string_view reply) {
    return reply.substr(0, 7) == "HTTP/1." && reply.find("Tor is not an HTTP Proxy") != std::string_view::npos;
}

// The state of Tor for the user, in the words of TorManager::ensure_tor_ready. `is_tor` asks one port.
inline TorStatus status(int preferred, const std::function<bool(int)>& is_tor) {
    TorStatus st;
    const std::vector<int> ports = candidates(preferred);
    st.port = ports.front();
    for (int port : ports) {
        if (!is_tor(port)) continue;
        st.running = true;
        st.port = port;
        break;
    }
    st.proxy_uri = "socks5://127.0.0.1:" + std::to_string(st.port);
    if (!st.running)
        st.message = "No local Tor SOCKS5 proxy reachable on 127.0.0.1:" + std::to_string(st.port) +
                     " \xE2\x80\x94 Tor blocked (fail-closed); start Tor or change its port in Settings, then retry.";
    else if (st.port == ports.front())
        st.message = "TOR ACTIVE via " + st.proxy_uri;
    else
        st.message = "TOR ACTIVE via existing local daemon " + st.proxy_uri;
    return st;
}

// The command line of the Tor engine. Everything goes to the SOCKS port: names are resolved by Tor (no local
// look-up), loopback is not excepted, WebRTC has no direct UDP, and what asks on its own is switched off.
inline std::string browser_arguments(int port) {
    return "--proxy-server=socks5://127.0.0.1:" + std::to_string(port) +
           " --proxy-bypass-list=<-loopback>"
           " --host-resolver-rules=\"MAP * ~NOTFOUND , EXCLUDE 127.0.0.1\""
           " --force-webrtc-ip-handling-policy=disable_non_proxied_udp"
           " --webrtc-ip-handling-policy=disable_non_proxied_udp"
           " --disable-quic --dns-prefetch-disable --no-pings"
           " --disable-background-networking --disable-component-update --disable-sync"
           " --disable-domain-reliability --disable-client-side-phishing-detection --disable-breakpad"
           " --auth-schemes=basic,digest"  // no Windows sign-on: it looks names up outside the proxy
           " --disable-features=msSmartScreenProtection,NetworkTimeServiceQuerying,OptimizationHints,"
           "MediaRouter,DialMediaRouteProvider,Translate,AutofillServerCommunication,AsyncDns";
}

} // namespace horeyeus::tor_check
