#pragma once
// Moonraker client for the Sovol (WebSocket JSON-RPC). The socket runs on its
// own task; state is merged and published on Topic::Sovol from
// moonraker_loop(), which runs on the UI task like everything that publishes.
#include <cstddef>
#include <cstdint>

#include "moonraker_model.h"

// Payload of Topic::Sovol.
struct SovolState {
  PrinterState printer;
  bool configured;       // a Moonraker URL is set
  uint32_t banner_seq;   // bumps when a new error banner should show
  char banner[96];       // Klipper's / Moonraker's error text
};

struct FileEntry {
  char path[96];
  uint32_t modified;
  uint32_t est_time_s;  // 0 unknown
};

constexpr size_t kMaxFiles = 40;
constexpr size_t kMaxMacros = 32;

void moonraker_begin();
void moonraker_loop();
// Call after the Moonraker URL or key in settings changed.
void moonraker_reconfigure();
const SovolState& moonraker_state();

// Queue a JSON-RPC call; false if not connected or the queue is full. Errors
// and timeouts (5 s; gcode scripts 120 s) appear as a banner.
bool moonraker_call(const char* method, const char* params_json);
bool moonraker_gcode(const char* script);
// Newest first, at most kMaxFiles. The callback runs on the UI task.
void moonraker_list_files(void (*cb)(const FileEntry*, size_t));
// gcode_macro names without the prefix; hidden ones (leading "_") left out.
void moonraker_list_macros(void (*cb)(const char* const*, size_t));
