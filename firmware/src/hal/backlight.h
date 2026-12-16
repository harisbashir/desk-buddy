#pragma once
#include <cstdint>

// Backlight level from Settings, dimmed to 15 % after settings().idle_dim_s
// without a touch (0 = never). A touch on a dimmed screen wakes it and is
// swallowed so it does not press anything.
void backlight_begin();
void backlight_loop();
void backlight_activity();             // something worth waking for
bool backlight_touch(bool pressed);    // from the touch read; true = swallow
void backlight_set_level(uint8_t level);  // full brightness, 0..255
