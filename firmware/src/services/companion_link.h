#pragma once
#include <cstdint>

// Published on Topic::Link whenever it changes.
struct LinkState {
  bool connected;      // a client is connected (Wi-Fi or USB)
  bool authed;         // ...and has authenticated or just paired
  bool usb;            // the session runs over USB serial
  uint32_t pair_code;  // 0 when not pairing
  uint32_t pair_deadline_ms;
};

// Payload of Topic::MediaArt and Topic::AppIcon: the id of the image just
// stored in LittleFS (/art/current.bin, /icons/<id>.bin).
struct ImageReady {
  uint32_t id;
};

// WebSocket server on :81/ws (one session at a time) plus newline-delimited
// JSON on UART0. Call companion_link_loop() from loop(): parsing, NVS and
// LittleFS writes and bus publishing all happen there.
void companion_link_begin();
void companion_link_loop();

// Sends {"t":"cmd",...}; false if no authenticated client.
bool companion_send_cmd(const char* cmd, int32_t arg);

const LinkState& companion_link_state();
void companion_link_cancel_pairing();
void companion_link_drop_session();  // after Unpair PC
