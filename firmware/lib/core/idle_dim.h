#pragma once
#include <cstdint>

// Idle backlight dimming. touch() is called for every pressed touch sample;
// it returns true while the press that woke the screen is being swallowed,
// so a tap on a dark screen never presses a button.
class IdleDimmer {
 public:
  void activity(uint32_t now) { last_ = now; }

  // Returns true when the dim state changed.
  bool tick(uint32_t now, uint16_t idle_s) {
    if (dimmed_ || idle_s == 0) return false;
    if (now - last_ < uint32_t(idle_s) * 1000u) return false;
    dimmed_ = true;
    changed_ = true;
    return true;
  }

  bool touch(uint32_t now) {
    last_ = now;
    if (dimmed_) {
      dimmed_ = false;
      swallowing_ = true;
      changed_ = true;
    }
    return swallowing_;
  }

  void release() { swallowing_ = false; }
  bool dimmed() const { return dimmed_; }

  bool take_changed() {
    bool c = changed_;
    changed_ = false;
    return c;
  }

 private:
  uint32_t last_ = 0;
  bool dimmed_ = false;
  bool swallowing_ = false;
  bool changed_ = false;
};
