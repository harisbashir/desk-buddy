#include "hal/backlight.h"

#include <Arduino.h>

#include "hal/display.h"
#include "idle_dim.h"
#include "services/settings.h"

namespace {
IdleDimmer g_dim;
uint8_t g_level = 200;
constexpr uint8_t kDimLevel = 38;  // 15 % of full scale

void apply() {
  const uint8_t dim = g_level < kDimLevel ? g_level : kDimLevel;
  display_set_backlight(g_dim.dimmed() ? dim : g_level);
}
}  // namespace

void backlight_begin() {
  g_level = settings().brightness ? settings().brightness : 200;
  g_dim.activity(millis());
  apply();
}

void backlight_loop() {
  g_dim.tick(millis(), settings().idle_dim_s);
  if (g_dim.take_changed()) apply();
}

void backlight_activity() {
  if (g_dim.dimmed()) {
    g_dim.touch(millis());
    g_dim.release();  // not a press: nothing to swallow
  } else {
    g_dim.activity(millis());
  }
}

bool backlight_touch(bool pressed) {
  if (!pressed) {
    g_dim.release();
    return false;
  }
  return g_dim.touch(millis());
}

void backlight_set_level(uint8_t level) {
  g_level = level;
  apply();
}
