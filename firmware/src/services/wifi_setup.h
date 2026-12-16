#pragma once
#include <cstdint>

struct WifiState {
  bool connected;
  bool portal;      // setup AP running
  int8_t rssi;
  uint32_t ip;      // network byte order, as IPAddress
};

// Joins the stored network, or after 30 s (or with none stored) opens the DeskBuddy-Setup
// captive portal and a full-screen "join on your phone" view. Call wifi_setup_loop() from loop().
void wifi_setup_begin();
void wifi_setup_loop();
const WifiState& wifi_state();
void wifi_forget();  // erases stored credentials; caller restarts
