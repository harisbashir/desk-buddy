#pragma once
// Whether the PC companion is connected and streaming. Shared by the PC-facing pages.
#include <cstddef>
#include <cstdint>

enum class PcStatus { Waiting, Connecting, Live };

void pc_presence_init();  // call once; subscribes to PcStats and Link
PcStatus pc_presence_status(uint32_t now_ms);
// The PC app is connected and signed in. PC controls use this, not the stats
// freshness above: "Pause Updates" stops stats but commands still work.
bool pc_presence_connected();
// Two-line sentence for the Waiting state: "Waiting for your PC\nLast seen 3 min ago".
void pc_presence_waiting_text(uint32_t now_ms, char* out, size_t len);
