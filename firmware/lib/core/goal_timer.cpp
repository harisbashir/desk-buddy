#include "goal_timer.h"

void GoalTimer::start(uint32_t now_ms, uint32_t duration_ms) {
  start_ = now_ms;
  duration_ = duration_ms;
  running_ = true;
}

uint32_t GoalTimer::remaining_s(uint32_t now_ms) const {
  if (!running_) return 0;
  const uint32_t elapsed = now_ms - start_;
  if (elapsed >= duration_) return 0;
  return (duration_ - elapsed + 999) / 1000;
}

int GoalTimer::progress_permille(uint32_t now_ms) const {
  if (!running_ || duration_ == 0) return 0;
  const uint32_t elapsed = now_ms - start_;
  if (elapsed >= duration_) return 1000;
  return static_cast<int>((static_cast<uint64_t>(elapsed) * 1000) / duration_);
}

bool GoalTimer::poll_done(uint32_t now_ms) {
  if (!running_ || now_ms - start_ < duration_) return false;
  running_ = false;
  return true;
}
