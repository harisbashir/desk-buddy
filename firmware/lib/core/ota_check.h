#pragma once
#include <cstddef>
#include <cstdint>

// Write: new bytes at the expected offset. Repeat: the companion resent the
// last chunk because our reply was lost; acknowledge it, write nothing.
enum class OtaChunk { Reject, Write, Repeat };

// Bookkeeping for one OTA session: the announced size and SHA-256, chunks in
// strict order, progress. The flash writes and hashing live in the service.
class OtaTracker {
 public:
  // max_size 0 means no limit (the caller passes the OTA slot size).
  bool begin(uint32_t size, const char* sha256_hex, uint32_t max_size = 0);
  OtaChunk accept(uint32_t offset, size_t len);
  bool complete() const { return active_ && written_ == size_; }
  bool active() const { return active_; }
  int percent() const;
  bool digest_matches(const uint8_t digest[32]) const;
  void reset();
  uint32_t written() const { return written_; }

 private:
  bool active_ = false;
  uint32_t size_ = 0;
  uint32_t written_ = 0;
  uint32_t last_len_ = 0;
  uint8_t sha_[32] = {};
};
