#pragma once
// The page a Tor tab shows while Tor does not answer, and when a failed load is not Tor's doing. Pure text.
// by roman a. s. arco

#include "perow_access.hpp"

#include <string>

namespace horeyeus::tor_page {

// How "Retry Tor" behaves. Plain only sends the message. Waits says "Connecting…" until the browser replaces the page,
// so it is for a browser that does that. Failed is Waits after a try that found no Tor.
enum class Retry { Plain, Waits, Failed };

// Was an address asked for? A new tab holds its start page here, which nobody asked for.
inline bool has_address(const std::string& held) {
    return !held.empty() && !perow_access::is_internal(held) && held.rfind("about:", 0) != 0;
}

// A load that failed over TLS or a certificate reached the server: Tor is there, so the usual certificate page is shown.
inline bool reached_the_site(const std::string& error_domain) { return error_domain == "g-tls-error-quark"; }

}  // namespace horeyeus::tor_page
