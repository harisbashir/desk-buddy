#pragma once
// Whether the PC companion is streaming. Shared by the PC and Music pages.
#include <cstddef>
#include <cstdint>

enum class PcStatus { Waiting, Connecting, Live };

void pc_presence_init();  // call once; subscribes to PcStats and Link
PcStatus pc_presence_status(uint32_t now_ms);
// Two-line sentence for the Waiting state: "Waiting for your PC\nLast seen 3 min ago".
void pc_presence_waiting_text(uint32_t now_ms, char* out, size_t len);
