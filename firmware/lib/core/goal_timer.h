#pragma once
// Countdown kept on the board so it runs with the PC off. Times are millis();
// every comparison uses elapsed time, so the 49-day wrap is harmless.
#include <cstdint>

class GoalTimer {
 public:
  void start(uint32_t now_ms, uint32_t duration_ms);
  void cancel() { running_ = false; }
  bool running() const { return running_; }
  uint32_t duration_ms() const { return duration_; }
  // Whole seconds left, rounded up (a fresh 10 min timer reads 600). 0 when idle.
  uint32_t remaining_s(uint32_t now_ms) const;
  // 0..1000 of the duration elapsed.
  int progress_permille(uint32_t now_ms) const;
  // True exactly once, on the first poll at or after the deadline; the timer then stops.
  bool poll_done(uint32_t now_ms);

 private:
  uint32_t start_ = 0;
  uint32_t duration_ = 0;
  bool running_ = false;
};
