#pragma once
#include "util.hpp"

namespace bc {
// Read-only telemetry (no system changes).
void Telemetry_Init();        // call once at startup (PDH counters, DXGI adapter, static system info)
Json Telemetry_Snapshot();    // CPU / GPU / RAM / VRAM / adapters / OS info; unavailable values are -1 or null
Json Ping_Run(int preset);    // ICMP latency/jitter/loss probe; preset 0..2 (fixed resolver list)
} // namespace bc
