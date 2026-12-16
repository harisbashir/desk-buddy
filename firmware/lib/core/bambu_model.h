#pragma once
// Bambu A1 mini status from cloud MQTT reports. Host-testable: no Arduino.
#include <cstddef>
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
  // Delta reports only say which tray is loaded; the colours come from a full report.
  uint8_t tray_now;          // 0-15 AMS slot, 254 external spool, 255 none
  uint32_t tray_rgb[4];      // 0xFFRRGGBB per AMS lite slot, 0 empty
  uint32_t external_rgb;
};

// The cloud link needs the 16 KB report buffer, the MQTT task and a TLS session (~70 KB of
// 8-bit heap in all). Below that it starves Wi-Fi, mDNS and the companion link, so it stays off.
constexpr size_t kBambuMinHeap = 72 * 1024;
inline bool bambu_heap_ok(size_t free_8bit) { return free_8bit >= kBambuMinHeap; }

void bambu_reset(BambuState& st);  // NotSetUp, everything cleared
// Merges a device/<serial>/report message. Only fields present change;
// anything outside "print" and malformed input are ignored.
void bambu_merge(BambuState& st, const char* json, size_t len);

// Allows a pushall request on the first call, then at most every 300 s.
class PushallLimiter {
 public:
  bool allow(uint32_t now_ms) {
    if (sent_ && now_ms - last_ < kIntervalMs) return false;
    sent_ = true;
    last_ = now_ms;
    return true;
  }
  void reset() { sent_ = false; }

 private:
  static constexpr uint32_t kIntervalMs = 300000;
  uint32_t last_ = 0;
  bool sent_ = false;
};
