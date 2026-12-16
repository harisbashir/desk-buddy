#pragma once
#include <lvgl.h>

struct PanelOptions {
  bool invert;
  bool bgr;
};

// Starts LovyanGFX, LVGL and the touch input device. Loads panel options and
// touch calibration from NVS.
void display_begin();

// Runs LVGL; call from loop().
void display_loop();

PanelOptions display_panel_options();
void display_set_panel_options(const PanelOptions& opts, bool save);

// Backlight level 0..255.
void display_set_backlight(uint8_t level);

#ifdef DB_DEBUG_TOOLS
// Redraws the whole screen and streams it over USB (see debug/debug_tools.h).
void display_snap(const char* name);
#endif
