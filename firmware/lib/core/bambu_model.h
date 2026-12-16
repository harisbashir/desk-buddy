#pragma once
// Bambu A1 mini status as the PC app reports it. The PC app holds the cloud
// session; the board only shows what arrives in "bambu" messages.
#include <cstdint>

enum class BambuPhase : uint8_t { NotSetUp, Offline, Idle, Preparing, Printing, Paused, Finished, Failed };

struct BambuState {
  BambuPhase phase;
  char filename[64];
  int percent;
  int remaining_min;
  int layer, layer_total;
  float nozzle, nozzle_target, bed, bed_target;
  uint32_t ams_color;  // 0xFFRRGGBB of the loaded spool; 0 none (alpha set so black isn't "none")
  char error[64];      // "HMS 0700_8000_0002_0001" or ""
  bool token_expired;
};

void bambu_reset(BambuState& st);  // NotSetUp, everything cleared
