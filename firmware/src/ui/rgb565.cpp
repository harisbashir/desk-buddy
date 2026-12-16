#include "ui/rgb565.h"

#include <LittleFS.h>

#include <cstring>

namespace {
// One source row pair at a time keeps the stack small (2 × 96 px × 2 B).
constexpr uint16_t kMaxSrcW = 96;

inline uint16_t mix(uint16_t a, uint16_t b, uint32_t t /*0..256*/) {
  const uint32_t r = (((a >> 11) & 0x1F) * (256 - t) + ((b >> 11) & 0x1F) * t) >> 8;
  const uint32_t g = (((a >> 5) & 0x3F) * (256 - t) + ((b >> 5) & 0x3F) * t) >> 8;
  const uint32_t bl = ((a & 0x1F) * (256 - t) + (b & 0x1F) * t) >> 8;
  return static_cast<uint16_t>((r << 11) | (g << 5) | bl);
}

bool read_row(File& f, uint16_t src_w, uint16_t y, uint16_t* row) {
  if (!f.seek(static_cast<uint32_t>(y) * src_w * 2)) return false;
  return f.read(reinterpret_cast<uint8_t*>(row), src_w * 2) == static_cast<size_t>(src_w * 2);
}
}  // namespace

void rgb565_init(Rgb565Image& img, uint8_t* pixels, uint16_t w, uint16_t h) {
  memset(&img, 0, sizeof img);
  img.pixels = pixels;
  img.w = w;
  img.h = h;
  img.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  img.dsc.header.cf = LV_COLOR_FORMAT_RGB565;
  img.dsc.header.w = w;
  img.dsc.header.h = h;
  img.dsc.header.stride = w * 2;
  img.dsc.data = pixels;
  img.dsc.data_size = static_cast<uint32_t>(w) * h * 2;
}

bool rgb565_load(Rgb565Image& img, const char* path, uint16_t src_w, uint16_t src_h) {
  if (!img.pixels) return false;
  if (src_w > kMaxSrcW || src_w == 0 || src_h == 0) return false;
  if (!LittleFS.exists(path)) return false;  // avoid the VFS error log
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  if (f.size() < static_cast<size_t>(src_w) * src_h * 2) return false;
  uint16_t* out = reinterpret_cast<uint16_t*>(img.pixels);
  if (src_w == img.w && src_h == img.h) {
    const bool ok = f.read(img.pixels, img.dsc.data_size) == img.dsc.data_size;
    img.loaded = ok;
    return ok;
  }
  uint16_t r0[kMaxSrcW], r1[kMaxSrcW];
  int cached0 = -1, cached1 = -1;
  for (uint16_t y = 0; y < img.h; ++y) {
    // Source coordinate of this pixel's centre, minus half a pixel, in 8.8 fixed point.
    int32_t sy = static_cast<int32_t>(((2u * y + 1) * src_h * 128u) / img.h) - 128;
    if (sy < 0) sy = 0;
    const int y0 = sy >> 8;
    const uint32_t ty = sy & 0xFF;
    const int y1 = y0 + 1 < src_h ? y0 + 1 : y0;
    if (cached0 != y0) {
      if (cached1 == y0) { memcpy(r0, r1, src_w * 2); }
      else if (!read_row(f, src_w, y0, r0)) return false;
      cached0 = y0;
    }
    if (cached1 != y1) {
      if (!read_row(f, src_w, y1, r1)) return false;
      cached1 = y1;
    }
    for (uint16_t x = 0; x < img.w; ++x) {
      int32_t sx = static_cast<int32_t>(((2u * x + 1) * src_w * 128u) / img.w) - 128;
      if (sx < 0) sx = 0;
      const int x0 = sx >> 8;
      const uint32_t tx = sx & 0xFF;
      const int x1 = x0 + 1 < src_w ? x0 + 1 : x0;
      out[y * img.w + x] = mix(mix(r0[x0], r0[x1], tx), mix(r1[x0], r1[x1], tx), ty);
    }
  }
  img.loaded = true;
  return true;
}
