#pragma once
// Raw RGB565 (little-endian) images from LittleFS, as sent by the companion.
#include <lvgl.h>

// Caller-owned pixel buffer of dst_w*dst_h*2 bytes; no heap use.
struct Rgb565Image {
  lv_image_dsc_t dsc;
  uint8_t* pixels;
  uint16_t w, h;
  bool loaded;
};

void rgb565_init(Rgb565Image& img, uint8_t* pixels, uint16_t w, uint16_t h);
// Reads a src_w×src_h file and scales it (bilinear) into img. False if missing or short.
bool rgb565_load(Rgb565Image& img, const char* path, uint16_t src_w, uint16_t src_h);
