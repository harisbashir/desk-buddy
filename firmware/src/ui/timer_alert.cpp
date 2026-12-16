#include "ui/timer_alert.h"

#include <Arduino.h>
#include <lvgl.h>

#include "board_pins.h"
#include "hal/backlight.h"
#include "ui/theme.h"

namespace {
constexpr uint32_t kDurationMs = 30000;
constexpr uint32_t kBlinkMs = 500;  // a 1 Hz pulse: half bright, half dim

lv_obj_t* g_root = nullptr;
lv_obj_t* g_flash = nullptr;
lv_obj_t* g_text = nullptr;
lv_timer_t* g_timer = nullptr;
uint32_t g_ticks = 0;

void led(bool on) {
  // Active low; blue only, to match the accent.
  digitalWrite(DB_LED_R, HIGH);
  digitalWrite(DB_LED_G, HIGH);
  digitalWrite(DB_LED_B, on ? LOW : HIGH);
}

void set_flash_opa(void* obj, int32_t v) { lv_obj_set_style_bg_opa(static_cast<lv_obj_t*>(obj), v, 0); }

void tick(lv_timer_t*) {
  ++g_ticks;
  led(g_ticks % 2 == 0);
  backlight_activity();
  if (g_ticks * kBlinkMs >= kDurationMs) timer_alert_hide();
}

void on_tap(lv_event_t*) { timer_alert_hide(); }

void build() {
  lv_obj_t* top = lv_layer_top();
  g_root = lv_obj_create(top);
  lv_obj_remove_style_all(g_root);
  lv_obj_set_size(g_root, DB_SCREEN_W, DB_SCREEN_H);
  lv_obj_set_style_bg_color(g_root, theme::bg(), 0);
  lv_obj_set_style_bg_opa(g_root, LV_OPA_COVER, 0);
  lv_obj_add_flag(g_root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(g_root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(g_root, on_tap, LV_EVENT_CLICKED, nullptr);

  g_flash = lv_obj_create(g_root);
  lv_obj_remove_style_all(g_flash);
  lv_obj_set_size(g_flash, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(g_flash, theme::accent(), 0);
  lv_obj_remove_flag(g_flash, LV_OBJ_FLAG_CLICKABLE);

  lv_obj_t* icon = lv_label_create(g_root);
  lv_label_set_text(icon, ICON_TIMER);
  lv_obj_set_style_text_font(icon, &db_icons_28, 0);
  lv_obj_set_style_text_color(icon, theme::label(), 0);
  lv_obj_align(icon, LV_ALIGN_CENTER, 0, -44);

  g_text = lv_label_create(g_root);
  lv_obj_set_style_text_font(g_text, &db_font_title, 0);
  lv_obj_set_style_text_color(g_text, theme::label(), 0);
  lv_obj_align(g_text, LV_ALIGN_CENTER, 0, -6);

  lv_obj_t* hint = lv_label_create(g_root);
  lv_label_set_text(hint, "Tap to dismiss");
  lv_obj_set_style_text_font(hint, &db_font_body, 0);
  lv_obj_set_style_text_color(hint, theme::label(), 0);
  lv_obj_align(hint, LV_ALIGN_CENTER, 0, 30);
}
}  // namespace

void timer_alert_init() {
  for (int pin : {DB_LED_R, DB_LED_G, DB_LED_B}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
}

void timer_alert_show(const char* text) {
  if (!g_root) build();
  lv_label_set_text(g_text, text);
  lv_obj_align(g_text, LV_ALIGN_CENTER, 0, -6);
  lv_obj_remove_flag(g_root, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(g_root);

  lv_anim_delete(g_flash, set_flash_opa);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, g_flash);
  lv_anim_set_exec_cb(&a, set_flash_opa);
  lv_anim_set_values(&a, LV_OPA_30, LV_OPA_COVER);
  lv_anim_set_duration(&a, kBlinkMs);
  lv_anim_set_playback_duration(&a, kBlinkMs);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_start(&a);

  g_ticks = 0;
  if (!g_timer) g_timer = lv_timer_create(tick, kBlinkMs, nullptr);
  lv_timer_resume(g_timer);
  led(true);
  backlight_activity();
}

void timer_alert_hide() {
  if (!g_root) return;
  lv_anim_delete(g_flash, set_flash_opa);
  lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
  if (g_timer) lv_timer_pause(g_timer);
  led(false);
}

bool timer_alert_visible() { return g_root && !lv_obj_has_flag(g_root, LV_OBJ_FLAG_HIDDEN); }
