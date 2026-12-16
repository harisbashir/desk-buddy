#include "services/env.h"

#include <Arduino.h>
#include <sys/time.h>

#include <ctime>

#include "bus.h"
#include "services/settings.h"
#include "services/wifi_setup.h"

namespace {
EnvState g_env{};
bool g_pc_time = false;  // the PC set the clock this boot
bool g_sntp = false;     // SNTP started
constexpr time_t kValidEpoch = 1700000000;  // anything earlier means "never set"
}  // namespace

void env_begin() { g_env.h24 = settings().h24; }

void env_loop() {
  if (g_pc_time || g_sntp || !wifi_state().connected) return;
  configTime(0, 0, "pool.ntp.org");  // UTC; the offset is applied by env_local_time
  g_sntp = true;
}

void env_set(const EnvMsg& msg) {
  if (msg.now > kValidEpoch) {
    timeval tv{static_cast<time_t>(msg.now), 0};
    settimeofday(&tv, nullptr);
    g_pc_time = true;
  }
  Settings& s = settings();
  if (s.utc_offset_s != msg.utc_offset_s || s.h24 != msg.h24) {
    s.utc_offset_s = msg.utc_offset_s;
    s.h24 = msg.h24;
    settings_save();
  }
  g_env.h24 = msg.h24;
  g_env.wx_known = true;
  g_env.has_wx = msg.has_wx;
  if (msg.has_wx) {
    g_env.temp = msg.temp;
    g_env.hi = msg.hi;
    g_env.lo = msg.lo;
    g_env.kind = msg.kind;
    g_env.day = msg.day;
    // Back-date by the PC's fetch age: the PC resends its last forecast even when fetches fail.
    const uint32_t age_s = msg.wx_age_s < kWeatherStaleMs / 1000 ? msg.wx_age_s : kWeatherStaleMs / 1000;
    g_env.wx_ms = millis() - age_s * 1000;
  }
  bus_publish(Topic::Env, &g_env);
}

const EnvState& env_state() { return g_env; }

bool env_local_time(CivilTime& out) {
  const time_t now = time(nullptr);
  if (now < kValidEpoch) return false;
  civil_from_unix(static_cast<int64_t>(now) + settings().utc_offset_s, out);
  return true;
}
