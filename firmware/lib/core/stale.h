#pragma once
#include <cstdint>

// Tracks when a source last reported. Wrap-safe for millis() rollover.
class StaleTracker {
 public:
  explicit StaleTracker(uint32_t timeout_ms) : timeout_ms_(timeout_ms) {}
  void touch(uint32_t now_ms) {
    last_ms_ = now_ms;
    seen_ = true;
  }
  bool stale(uint32_t now_ms) const;
  bool ever_seen() const { return seen_; }

 private:
  uint32_t timeout_ms_;
  uint32_t last_ms_ = 0;
  bool seen_ = false;
};
