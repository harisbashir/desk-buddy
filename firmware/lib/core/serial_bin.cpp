#include "serial_bin.h"

#include <cstdlib>
#include <cstring>

namespace {

int b64_value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

// Reads a decimal at `p` (advancing it). False on no digits or overflow.
bool read_u32(const char*& p, const char* end, uint32_t& out) {
  uint64_t v = 0;
  const char* start = p;
  while (p < end && *p >= '0' && *p <= '9') {
    v = v * 10 + uint64_t(*p - '0');
    if (v > UINT32_MAX) return false;
    ++p;
  }
  out = uint32_t(v);
  return p != start;
}

bool expect(const char*& p, const char* end, const char* lit) {
  size_t n = strlen(lit);
  if (size_t(end - p) < n || memcmp(p, lit, n) != 0) return false;
  p += n;
  return true;
}

}  // namespace

bool serial_bin_parse(const char* line, size_t len, BinChunk& out) {
  const char* p = line;
  const char* end = line + len;
  if (!expect(p, end, R"({"t":"bin","off":)") || !read_u32(p, end, out.off)) return false;
  if (!expect(p, end, R"(,"len":)") || !read_u32(p, end, out.total)) return false;
  if (!expect(p, end, R"(,"d":")")) return false;
  const char* q = static_cast<const char*>(memchr(p, '"', size_t(end - p)));
  if (!q || !expect(q, end, "\"}")) return false;
  out.b64 = p;
  out.b64_len = size_t(q - 2 - p);
  return true;
}

int base64_decode(const char* in, size_t len, uint8_t* out, size_t cap) {
  if (len % 4) return -1;
  size_t n = 0;
  for (size_t i = 0; i < len; i += 4) {
    int v[4];
    int pad = 0;
    for (int j = 0; j < 4; ++j) {
      char c = in[i + j];
      if (c == '=') {
        if (i + 4 != len || j < 2) return -1;  // padding only at the very end
        v[j] = 0;
        ++pad;
      } else {
        if (pad) return -1;
        v[j] = b64_value(c);
        if (v[j] < 0) return -1;
      }
    }
    uint32_t w = uint32_t(v[0]) << 18 | uint32_t(v[1]) << 12 | uint32_t(v[2]) << 6 | uint32_t(v[3]);
    size_t take = 3 - size_t(pad);
    if (n + take > cap) return -1;
    out[n++] = uint8_t(w >> 16);
    if (take > 1) out[n++] = uint8_t(w >> 8);
    if (take > 2) out[n++] = uint8_t(w);
  }
  return int(n);
}

BinAssembler::Result BinAssembler::feed(const BinChunk& c) {
  size_t chunk_max = c.b64_len / 4 * 3;
  // A repeat of the last chunk (its ack was lost): ack again, write nothing.
  // A repeated first chunk simply restarts the frame; delivering a frame twice
  // is harmless (art and icons are rewritten, the OTA writer skips repeats).
  if (c.off != 0 && c.off == last_off_ && c.total == total_ && c.off < have_ && c.off + chunk_max >= have_ &&
      c.off + chunk_max - have_ < 3)
    return Result::Ack;
  if (c.off == 0) {
    reset();
    if (c.total == 0 || c.total > max_) return Result::Bad;
    buf_ = static_cast<uint8_t*>(malloc(c.total));
    if (!buf_) return Result::Bad;
    total_ = c.total;
  } else if (!buf_ || c.off != have_ || c.total != total_) {
    reset();
    return Result::Bad;
  }
  int n = base64_decode(c.b64, c.b64_len, buf_ + have_, total_ - have_);
  if (n <= 0) {
    reset();
    return Result::Bad;
  }
  last_off_ = c.off;
  have_ += uint32_t(n);
  return have_ == total_ ? Result::Done : Result::Ack;
}

void BinAssembler::release() {
  free(buf_);
  buf_ = nullptr;
}

void BinAssembler::reset() {
  release();
  total_ = have_ = 0;
  last_off_ = UINT32_MAX;
}
