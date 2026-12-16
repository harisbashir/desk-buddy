#include "ui/device_sheet.h"

#include <Arduino.h>
#include <WiFi.h>
#include <lvgl.h>

#include <cstring>

#include "hal/touch_cal.h"
#include "services/companion_link.h"
#include "services/settings.h"
#include "services/wifi_setup.h"
#include "ui/theme.h"
#include "ui/widgets/confirm_sheet.h"

#ifndef DB_VERSION
#define DB_VERSION "dev"
#endif

namespace {
lv_obj_t* g_sheet = nullptr;
lv_obj_t* g_info = nullptr;
lv_timer_t* g_timer = nullptr;

void close_sheet() {
  if (g_timer) lv_timer_delete(g_timer);
  g_timer = nullptr;
  if (g_sheet) lv_obj_delete_async(g_sheet);
  g_sheet = nullptr;
}

void refresh(lv_timer_t*) {
  const WifiState& w = wifi_state();
  const uint32_t up = millis() / 1000;
  char ip[16] = "—";
  if (w.connected) strlcpy(ip, WiFi.localIP().toString().c_str(), sizeof(ip));
  lv_label_set_text_fmt(g_info,
                        "Version  %s\nIP address  %s\nWi-Fi  %s\nUptime  %lud %luh %lum\nFree memory  %lu KB\nPC  %s",
                        DB_VERSION, ip, w.connected ? (String(w.rssi) + " dBm").c_str() : "Not connected",
                        (unsigned long)(up / 86400), (unsigned long)(up / 3600 % 24), (unsigned long)(up / 60 % 60),
                        (unsigned long)(ESP.getFreeHeap() / 1024), settings().paired ? "Paired" : "Not paired");
}

void do_calibrate(void*) {
  touch_cal_clear();
  ESP.restart();
}
void do_forget(void*) {
  wifi_forget();
  ESP.restart();
}
void do_unpair(void*) {
  settings().paired = false;
  memset(settings().pair_key, 0, sizeof(settings().pair_key));
  settings_save();
  companion_link_drop_session();
  refresh(nullptr);
}

void on_calibrate(lv_event_t*) {
  confirm_sheet_show("Calibrate Touch?", "Desk Buddy restarts and asks you to tap four targets.", "Calibrate", false,
                     do_calibrate, nullptr);
}
void on_forget(lv_event_t*) {
  confirm_sheet_show("Forget Wi-Fi?", "Desk Buddy restarts into setup mode. Join DeskBuddy-Setup to choose a network.",
                     "Forget", true, do_forget, nullptr);
}
void on_unpair(lv_event_t*) {
  confirm_sheet_show("Unpair PC?", "The PC companion stops controlling Desk Buddy until you pair again.", "Unpair",
                     true, do_unpair, nullptr);
}
void on_done(lv_event_t*) { close_sheet(); }

lv_obj_t* action(lv_obj_t* parent, const char* text, lv_color_t color, lv_event_cb_t cb) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_add_style(b, theme::button_style(), 0);
  lv_obj_add_style(b, theme::button_pressed_style(), LV_STATE_PRESSED);
  lv_obj_set_size(b, 124, 40);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* l = lv_label_create(b);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, text);
  lv_obj_center(l);
  return b;
}
}  // namespace

void device_sheet_show() {
  if (g_sheet) return;
  g_sheet = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_sheet);
  lv_obj_set_size(g_sheet, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(g_sheet, theme::bg(), 0);
  lv_obj_set_style_bg_opa(g_sheet, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_all(g_sheet, 12, 0);
  lv_obj_add_flag(g_sheet, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(g_sheet, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* title = lv_label_create(g_sheet);
  lv_obj_set_style_text_font(title, &db_font_title, 0);
  lv_label_set_text(title, "Desk Buddy");

  lv_obj_t* done = action(g_sheet, "Done", theme::accent(), on_done);
  lv_obj_set_size(done, 80, 40);
  lv_obj_align(done, LV_ALIGN_TOP_RIGHT, 0, -6);

  g_info = lv_label_create(g_sheet);
  lv_obj_set_style_text_color(g_info, theme::secondary(), 0);
  lv_obj_set_style_text_line_space(g_info, 2, 0);
  lv_obj_set_width(g_info, 164);
  lv_label_set_long_mode(g_info, LV_LABEL_LONG_WRAP);
  lv_obj_align(g_info, LV_ALIGN_TOP_LEFT, 0, 36);

  lv_obj_t* col = lv_obj_create(g_sheet);
  lv_obj_remove_style_all(col);
  lv_obj_set_size(col, 124, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(col, theme::kGap, 0);
  lv_obj_align(col, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  action(col, "Calibrate Touch", theme::label(), on_calibrate);
  action(col, "Forget Wi-Fi", theme::destructive(), on_forget);
  action(col, "Unpair PC", theme::destructive(), on_unpair);

  refresh(nullptr);
  g_timer = lv_timer_create(refresh, 1000, nullptr);
}
