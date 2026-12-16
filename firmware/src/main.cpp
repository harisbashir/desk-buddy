#include <Arduino.h>
#include <lvgl.h>

#include "hal/display.h"
#include "pages/pages.h"
#include "services/settings.h"
#include "services/wifi_setup.h"
#include "ui/device_sheet.h"
#include "ui/shell.h"
#include "ui/theme.h"

#ifdef DB_DEMO
namespace {
// Fakes a print so the pill can be checked without a printer: printing → paused → error → idle.
void demo_tick(lv_timer_t*) {
  static int step = 0;
  step = (step + 1) % 60;
  if (step < 30) shell_set_print_pill(true, step * 3, theme::ok());
  else if (step < 40) shell_set_print_pill(true, 87, theme::warning());
  else if (step < 50) shell_set_print_pill(true, 87, theme::destructive());
  else shell_set_print_pill(false, 0, theme::ok());
}
}  // namespace
#endif

void setup() {
  Serial.begin(115200);
  settings_load();
  display_begin();
  theme::apply(lv_display_get_default());
  pages_register_all();
  shell_create();
  shell_set_rail_hold(device_sheet_show);
  wifi_setup_begin();
#ifdef DB_DEMO
  lv_timer_create(demo_tick, 500, nullptr);
#endif
  Serial.println("desk-buddy ready");
}

void loop() {
  wifi_setup_loop();
  display_loop();
  delay(5);
}
