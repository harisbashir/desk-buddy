#pragma once
// Design tokens from the spec (Apple HIG dark palette, Inter type scale, Lucide icons).
#include <lvgl.h>

#include "ui/icons.h"

extern "C" {
extern const lv_font_t db_font_caption;   // 12 medium
extern const lv_font_t db_font_body;      // 16 regular
extern const lv_font_t db_font_headline;  // 18 semibold
extern const lv_font_t db_font_title;     // 24 semibold
extern const lv_font_t db_font_num32;     // 32 semibold, tabular
extern const lv_font_t db_font_num44;     // 44 semibold, tabular
extern const lv_font_t db_icons_20;
extern const lv_font_t db_icons_28;
}

namespace theme {

constexpr int kRailWidth = 48;
constexpr int kContentWidth = 272;
constexpr int kTouchMin = 40;
constexpr int kGap = 8;
constexpr int kRadius = 12;
constexpr int kAnimMs = 200;

lv_color_t bg();
lv_color_t card();
lv_color_t control();
lv_color_t label();
lv_color_t secondary();
lv_color_t accent();
lv_color_t ok();
lv_color_t warning();
lv_color_t destructive();

// Installs the default dark theme with our fonts/colours on `disp` and builds the shared styles.
void apply(lv_display_t* disp);

lv_style_t* card_style();
lv_style_t* button_style();
lv_style_t* button_pressed_style();

}  // namespace theme
