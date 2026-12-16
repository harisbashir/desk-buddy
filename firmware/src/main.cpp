// Bring-up firmware (Task 2): colour bars + touch crosshair + panel option cycling.
#include <Arduino.h>
#include <lvgl.h>

#include "board_pins.h"
#include "hal/display.h"

namespace {
struct Swatch { uint32_t hex; const char* name; };
constexpr Swatch kSwatches[] = {
    {0x000000, "bg"},      {0x1C1C1E, "card"},    {0x2C2C2E, "control"},
    {0xFFFFFF, "label"},   {0xA1A1A6, "second"},  {0x0A84FF, "accent"},
    {0x30D158, "ok"},      {0xFF9F0A, "warn"},    {0xFF453A, "destr"},
};
constexpr int kBootPin = 0;

lv_obj_t* g_cross_h = nullptr;
lv_obj_t* g_cross_v = nullptr;
lv_obj_t* g_info = nullptr;
uint32_t g_taps = 0;

void update_info(int x, int y) {
  const PanelOptions o = display_panel_options();
  lv_label_set_text_fmt(g_info, "invert=%d bgr=%d  taps=%lu  x=%d y=%d  (BOOT cycles)",
                        o.invert, o.bgr, (unsigned long)g_taps, x, y);
}

void on_press(lv_event_t* e) {
  lv_point_t p;
  lv_indev_get_point(lv_indev_active(), &p);
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) g_taps++;
  lv_obj_set_pos(g_cross_h, p.x - 10, p.y);
  lv_obj_set_pos(g_cross_v, p.x, p.y - 10);
  update_info(p.x, p.y);
}

void build_screen() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  const int n = sizeof(kSwatches) / sizeof(kSwatches[0]);
  const int bar_h = 200 / n;
  for (int i = 0; i < n; ++i) {
    lv_obj_t* bar = lv_obj_create(scr);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, DB_SCREEN_W, bar_h);
    lv_obj_set_pos(bar, 0, i * bar_h);
    lv_obj_set_style_bg_color(bar, lv_color_hex(kSwatches[i].hex), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t* lbl = lv_label_create(bar);
    const bool light = kSwatches[i].hex == 0xFFFFFF || kSwatches[i].hex == 0xA1A1A6 ||
                       kSwatches[i].hex == 0x30D158 || kSwatches[i].hex == 0xFF9F0A;
    lv_obj_set_style_text_color(lbl, lv_color_hex(light ? 0x000000 : 0xFFFFFF), 0);
    lv_label_set_text_fmt(lbl, "#%06lX  %s", (unsigned long)kSwatches[i].hex, kSwatches[i].name);
    lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 8, 0);
  }

  g_info = lv_label_create(scr);
  lv_obj_set_style_text_color(g_info, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_width(g_info, DB_SCREEN_W - 8);
  lv_label_set_long_mode(g_info, LV_LABEL_LONG_WRAP);
  lv_obj_set_pos(g_info, 4, 202);

  g_cross_h = lv_obj_create(scr);
  lv_obj_remove_style_all(g_cross_h);
  lv_obj_set_size(g_cross_h, 21, 1);
  g_cross_v = lv_obj_create(scr);
  lv_obj_remove_style_all(g_cross_v);
  lv_obj_set_size(g_cross_v, 1, 21);
  for (lv_obj_t* o : {g_cross_h, g_cross_v}) {
    lv_obj_set_style_bg_color(o, lv_color_hex(0xFF00FF), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o, -50, -50);
  }

  lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(scr, on_press, LV_EVENT_PRESSING, nullptr);
  lv_obj_add_event_cb(scr, on_press, LV_EVENT_CLICKED, nullptr);
  update_info(0, 0);
}

void poll_boot_button() {
  static bool last = true;
  static uint32_t last_ms = 0;
  const bool now = digitalRead(kBootPin);
  if (last && !now && millis() - last_ms > 250) {
    last_ms = millis();
    PanelOptions o = display_panel_options();
    const int combo = ((o.invert ? 1 : 0) | (o.bgr ? 2 : 0)) + 1;
    o.invert = combo & 1;
    o.bgr = (combo >> 1) & 1;
    display_set_panel_options(o, true);
    update_info(0, 0);
    Serial.printf("panel options: invert=%d bgr=%d\n", o.invert, o.bgr);
  }
  last = now;
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(kBootPin, INPUT_PULLUP);
  display_begin();
  build_screen();
  Serial.println("desk-buddy bring-up ready");
}

void loop() {
  poll_boot_button();
  display_loop();
  delay(5);
}
