#include "hal/touch_cal.h"

#include <Preferences.h>

#include "hal/lgfx_device.h"

namespace {
constexpr const char* kNs = "touch";
constexpr const char* kKey = "cal";
}  // namespace

bool touch_cal_load() {
  uint16_t cal[8];
  Preferences p;
  p.begin(kNs, true);
  const size_t n = p.getBytes(kKey, cal, sizeof(cal));
  p.end();
  if (n != sizeof(cal)) return false;
  display_device().setTouchCalibrate(cal);
  return true;
}

void touch_cal_run() {
  auto& tft = display_device();
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(textdatum_t::middle_center);
  tft.setFont(&fonts::FreeSans9pt7b);
  tft.drawString("Tap each arrow tip", tft.width() / 2, tft.height() / 2 - 10);
  tft.drawString("to calibrate the screen", tft.width() / 2, tft.height() / 2 + 14);
  uint16_t cal[8];
  tft.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 20);
  Preferences p;
  p.begin(kNs, false);
  p.putBytes(kKey, cal, sizeof(cal));
  p.end();
  tft.fillScreen(TFT_BLACK);
}

void touch_cal_clear() {
  Preferences p;
  p.begin(kNs, false);
  p.remove(kKey);
  p.end();
}
