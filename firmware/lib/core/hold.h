#pragma once
// Press-and-hold timing for the e-stop. Host-testable: times are ms ticks
// passed in (wrap-safe); fires once per press after hold_ms.
#include <cstdint>

class HoldTimer {
 public:
  void press(uint32_t now) {
    start_ = now;
    active_ = true;
    fired_ = false;
  }
  void release() { active_ = false; }
  bool active() const { return active_; }
  // True exactly once per press, on the first tick at or after hold_ms.
  bool tick(uint32_t now, uint32_t hold_ms) {
    if (!active_ || fired_ || now - start_ < hold_ms) return false;
    fired_ = true;
    return true;
  }
  float progress(uint32_t now, uint32_t hold_ms) const {
    if (!active_) return 0.0f;
    const uint32_t held = now - start_;
    return held >= hold_ms ? 1.0f : float(held) / float(hold_ms);
  }

 private:
  uint32_t start_ = 0;
  bool active_ = false;
  bool fired_ = false;
};
