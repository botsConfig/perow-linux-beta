#pragma once
// The network state on Linux, asked from GNetworkMonitor (GIO, already linked through GTK).

#include "net_state.hpp"

extern "C" {
typedef struct _GNetworkMonitor GNetworkMonitor;
GNetworkMonitor* g_network_monitor_get_default(void);
int g_network_monitor_get_network_available(GNetworkMonitor* monitor);
int g_network_monitor_get_connectivity(GNetworkMonitor* monitor);
}

namespace horeyeus {

inline NetState current_net_state() {
    GNetworkMonitor* monitor = g_network_monitor_get_default();
    if (!monitor) return NetState::Unknown;
    return net_state_from(g_network_monitor_get_network_available(monitor) != 0, g_network_monitor_get_connectivity(monitor));
}

}  // namespace horeyeus
