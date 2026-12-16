#pragma once
// Wall clock and weather. The PC app sends both ("env"); with no PC the clock
// falls back to SNTP over Wi-Fi using the last UTC offset the PC sent.
// Every call runs on the UI task.
#include <cstdint>

#include "clock_fmt.h"
#include "protocol.h"

struct EnvState {
  bool h24;
  bool wx_known;  // an env message arrived this boot (has_wx may still be false)
  bool has_wx;    // false: no city set in the PC app
  float temp, hi, lo;
  WeatherKind kind;
  bool day;
  uint32_t wx_ms;  // millis() when the PC fetched the weather
};

void env_begin();
void env_loop();
// Stores an "env" message, sets the system clock and publishes Topic::Env.
void env_set(const EnvMsg& msg);
const EnvState& env_state();
// Local time now; false until the clock is known (PC or SNTP).
bool env_local_time(CivilTime& out);
// Weather older than this is shown as unknown.
constexpr uint32_t kWeatherStaleMs = 2UL * 60 * 60 * 1000;
