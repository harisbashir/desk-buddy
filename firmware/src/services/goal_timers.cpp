#include "services/goal_timers.h"

#include <Arduino.h>

#include "ui/timer_alert.h"

namespace {
GoalTimer g_timers[kGoalTimers];
constexpr uint32_t kMinutes[kGoalTimers] = {10, 30};
}  // namespace

GoalTimer& goal_timer(int i) { return g_timers[i]; }
uint32_t goal_timer_minutes(int i) { return kMinutes[i]; }

void goal_timer_start(int i, uint32_t duration_ms) { g_timers[i].start(millis(), duration_ms); }

void goal_timers_loop() {
  const uint32_t now = millis();
  for (int i = 0; i < kGoalTimers; ++i) {
    if (!g_timers[i].poll_done(now)) continue;
    char text[24];
    const uint32_t s = g_timers[i].duration_ms() / 1000;
    if (s % 60 == 0) snprintf(text, sizeof text, "%lu min done", static_cast<unsigned long>(s / 60));
    else snprintf(text, sizeof text, "%lu s done", static_cast<unsigned long>(s));
    timer_alert_show(text);
  }
}
