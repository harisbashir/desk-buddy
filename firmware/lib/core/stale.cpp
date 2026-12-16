#include "stale.h"

bool StaleTracker::stale(uint32_t now_ms) const {
  if (!seen_) return true;
  return static_cast<uint32_t>(now_ms - last_ms_) > timeout_ms_;
}
