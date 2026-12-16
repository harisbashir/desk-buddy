#pragma once
// Reassembles a WebSocket message that the server delivers in TCP-sized
// chunks. Only single-frame messages are accepted (see docs/protocol.md);
// one message is assembled at a time.
#include <cstddef>
#include <cstdint>

struct Assembled {
  uint32_t client = 0;
  uint8_t* data = nullptr;  // malloc'd, NUL-terminated; the caller frees it
  size_t len = 0;
};

class FrameAssembler {
 public:
  explicit FrameAssembler(size_t max_len) : max_(max_len) {}
  ~FrameAssembler() { drop(); }

  // Feeds one chunk. Returns true and fills `out` when a message completes.
  bool feed(uint32_t client, bool final, uint32_t num, uint64_t index, uint64_t frame_len, const uint8_t* data,
            size_t len, Assembled& out);
  // Drops a partial message from `client` (on disconnect).
  void reset(uint32_t client);

 private:
  void drop();
  size_t max_;
  uint32_t client_ = 0;
  uint8_t* buf_ = nullptr;
  size_t want_ = 0;
  size_t have_ = 0;
};
