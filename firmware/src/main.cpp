// Type specimen (Task 3): every text style, the numerals and the icon set.
#include <Arduino.h>
#include <lvgl.h>

#include "board_pins.h"
#include "hal/display.h"
#include "ui/theme.h"

namespace {
lv_obj_t* g_num44 = nullptr;
lv_obj_t* g_num32 = nullptr;

lv_obj_t* text(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* s) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, s);
  return l;
}

void build_specimen() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(scr, 8, 0);
  lv_obj_set_style_pad_row(scr, 2, 0);

  text(scr, &db_font_title, theme::label(), "Sovol SV06 Printing");
  text(scr, &db_font_headline, theme::label(), "Headline: Keep Printing");
  text(scr, &db_font_body, theme::label(), "Body: Nozzle 215° · Bed 60° — café");
  text(scr, &db_font_caption, theme::secondary(), "CAPTION · ELAPSED 1:24 · LAYER 42/180");

  lv_obj_t* row = lv_obj_create(scr);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(row, 12, 0);
  g_num44 = text(row, &db_font_num44, theme::label(), "42%");
  g_num32 = text(row, &db_font_num32, theme::accent(), "1:24");

  lv_obj_t* icons = text(scr, &db_icons_28, theme::label(),
                         ICON_CPU ICON_GPU ICON_RAM ICON_MUSIC ICON_PRINTER ICON_PLAY ICON_PAUSE
                             ICON_PREV ICON_NEXT ICON_HOME);
  lv_obj_set_style_text_letter_space(icons, 4, 0);
  lv_obj_set_width(icons, LV_PCT(100));
  lv_label_set_long_mode(icons, LV_LABEL_LONG_WRAP);
  lv_obj_t* icons2 = text(scr, &db_icons_20, theme::secondary(),
                          ICON_FAN ICON_THERMO ICON_FLAME ICON_STOP ICON_FILE ICON_BACK ICON_MORE
                              ICON_VOLUME ICON_WIFI_OFF ICON_ALERT ICON_LOCK ICON_SPOOL);
  lv_obj_set_style_text_letter_space(icons2, 6, 0);

  lv_obj_t* status = lv_obj_create(scr);
  lv_obj_remove_style_all(status);
  lv_obj_set_size(status, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(status, 10, 0);
  text(status, &db_font_caption, theme::ok(), "OK");
  text(status, &db_font_caption, theme::warning(), "WARNING");
  text(status, &db_font_caption, theme::destructive(), "DESTRUCTIVE");
}

void tick_numbers(lv_timer_t*) {
  static uint32_t n = 0;
  n++;
  lv_label_set_text_fmt(g_num44, "%lu%%", (unsigned long)(n % 101));
  lv_label_set_text_fmt(g_num32, "%lu:%02lu", (unsigned long)(n / 60 % 10), (unsigned long)(n % 60));
}
}  // namespace

void setup() {
  Serial.begin(115200);
  display_begin();
  theme::apply(lv_display_get_default());
  build_specimen();
  lv_timer_create(tick_numbers, 250, nullptr);
  Serial.println("desk-buddy type specimen ready");
}

void loop() {
  display_loop();
  delay(5);
}
