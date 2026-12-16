#pragma once
// Binary frames over USB serial (see docs/protocol.md, "Binary frames over
// USB"): each frame is sent as base64 chunks in JSON lines,
//   {"t":"bin","off":<byte offset>,"len":<frame length>,"d":"<base64>"}
// in exactly that field order, and the board acks each chunk with
//   {"t":"bin_ok","off":<bytes received so far>}
// so only one chunk is ever in flight.
#include <cstddef>
#include <cstdint>

struct BinChunk {
  uint32_t off = 0;
  uint32_t total = 0;
  const char* b64 = nullptr;  // points into the parsed line
  size_t b64_len = 0;
};

// True when `line` is a well-formed bin chunk.
bool serial_bin_parse(const char* line, size_t len, BinChunk& out);

// Standard base64 with padding. Returns the decoded length, or -1 when the
// input is malformed or does not fit in `cap`.
int base64_decode(const char* in, size_t len, uint8_t* out, size_t cap);

class BinAssembler {
 public:
  enum class Result { Ack, Done, Bad };

  explicit BinAssembler(size_t max_len) : max_(max_len) {}
  ~BinAssembler() { reset(); }
  BinAssembler(const BinAssembler&) = delete;
  BinAssembler& operator=(const BinAssembler&) = delete;

  // Ack: stored (or a repeat of the last chunk, acked again without writing).
  // Done: the frame is complete in data()/size() until release().
  // Bad: out of order, too big or malformed; the partial frame is dropped.
  Result feed(const BinChunk& c);
  // Bytes received of the current frame: the value to ack.
  uint32_t next() const { return have_; }
  const uint8_t* data() const { return buf_; }
  size_t size() const { return buf_ ? have_ : 0; }
  // Frees a completed frame, remembering its last chunk so a repeat is re-acked.
  void release();
  // Forgets everything (session end).
  void reset();

 private:
  size_t max_;
  uint8_t* buf_ = nullptr;
  uint32_t total_ = 0;
  uint32_t have_ = 0;
  uint32_t last_off_ = UINT32_MAX;
};
