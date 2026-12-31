#pragma once
// What the system says about the network, for the load error page. Pure: the reading is done in gtk_net_state.hpp.

namespace horeyeus {

enum class NetState { Unknown, Online, NoInternet, Portal, Offline };

// GNetworkMonitor's two answers. connectivity is GNetworkConnectivity: 1 local, 2 limited, 3 sign-in portal, 4 full.
inline NetState net_state_from(bool available, int connectivity) {
    if (!available) return NetState::Offline;
    switch (connectivity) {
        case 1:
        case 2: return NetState::NoInternet;
        case 3: return NetState::Portal;
        case 4: return NetState::Online;
        default: return NetState::Unknown;
    }
}

}  // namespace horeyeus
