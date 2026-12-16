#include "assembler.h"

#include <cstdlib>
#include <cstring>

void FrameAssembler::drop() {
  free(buf_);
  buf_ = nullptr;
  want_ = have_ = 0;
}

void FrameAssembler::reset(uint32_t client) {
  if (buf_ && client_ == client) drop();
}

bool FrameAssembler::feed(uint32_t client, bool final, uint32_t num, uint64_t index, uint64_t frame_len,
                          const uint8_t* data, size_t len, Assembled& out) {
  if (index == 0) {
    drop();  // a new message replaces any partial one
    if (!final || num != 0 || frame_len > max_) return false;
    buf_ = static_cast<uint8_t*>(malloc(size_t(frame_len) + 1));
    if (!buf_) return false;
    client_ = client;
    want_ = size_t(frame_len);
  } else if (!buf_ || client != client_ || index != have_) {
    drop();
    return false;
  }
  if (len > want_ - have_) {
    drop();
    return false;
  }
  memcpy(buf_ + have_, data, len);
  have_ += len;
  if (have_ < want_) return false;
  buf_[want_] = 0;
  out.client = client_;
  out.data = buf_;
  out.len = want_;
  buf_ = nullptr;
  want_ = have_ = 0;
  return true;
}
