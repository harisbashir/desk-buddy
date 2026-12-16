#pragma once
// The two Home goal timers (10 and 30 min). They run on the board, so they keep
// going with the PC off; when one finishes the screen flashes (timer_alert).
#include <cstdint>

#include "goal_timer.h"

constexpr int kGoalTimers = 2;

GoalTimer& goal_timer(int i);
uint32_t goal_timer_minutes(int i);  // the label: 10 or 30
void goal_timer_start(int i, uint32_t duration_ms);
void goal_timers_loop();  // call from loop(): fires the alert
