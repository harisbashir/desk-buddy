#pragma once
#include <cstdint>

// Everything configurable lives here; nothing personal is compiled in.
struct Settings {
  char moonraker_url[96];
  char moonraker_key[64];
  char bambu_token[1024];
  char bambu_uid[24];
  char bambu_serial[24];
  char bambu_region[8];
  uint8_t pair_key[32];
  bool paired;
  uint8_t brightness;
  uint16_t idle_dim_s;
};

Settings& settings();
void settings_load();   // NVS namespace "db"; missing keys get defaults
void settings_save();
