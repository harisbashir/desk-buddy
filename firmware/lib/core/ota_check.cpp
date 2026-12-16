#include "ota_check.h"

#include <cstring>

namespace {
int nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
}  // namespace

bool OtaTracker::begin(uint32_t size, const char* hex, uint32_t max_size) {
  reset();
  if (size == 0 || (max_size && size > max_size) || !hex || strlen(hex) != 64) return false;
  for (int i = 0; i < 32; ++i) {
    int hi = nibble(hex[2 * i]), lo = nibble(hex[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    sha_[i] = uint8_t(hi << 4 | lo);
  }
  size_ = size;
  active_ = true;
  return true;
}

OtaChunk OtaTracker::accept(uint32_t offset, size_t len) {
  if (!active_ || len == 0) return OtaChunk::Reject;
  if (last_len_ && len == last_len_ && offset == written_ - last_len_) return OtaChunk::Repeat;
  if (offset != written_ || len > size_ - written_) return OtaChunk::Reject;
  written_ += uint32_t(len);
  last_len_ = uint32_t(len);
  return OtaChunk::Write;
}

int OtaTracker::percent() const {
  if (!size_) return 0;
  return int(uint64_t(written_) * 100 / size_);
}

bool OtaTracker::digest_matches(const uint8_t d[32]) const { return active_ && memcmp(d, sha_, 32) == 0; }

void OtaTracker::reset() {
  active_ = false;
  size_ = written_ = last_len_ = 0;
  memset(sha_, 0, sizeof sha_);
}
