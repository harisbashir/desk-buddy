#include "ui/theme.h"

namespace theme {
namespace {
lv_style_t g_card;
lv_style_t g_button;
lv_style_t g_button_pressed;
bool g_ready = false;
}  // namespace

lv_color_t bg() { return lv_color_hex(0x000000); }
lv_color_t card() { return lv_color_hex(0x1C1C1E); }
lv_color_t control() { return lv_color_hex(0x2C2C2E); }
lv_color_t label() { return lv_color_hex(0xFFFFFF); }
lv_color_t secondary() { return lv_color_hex(0xA1A1A6); }
lv_color_t accent() { return lv_color_hex(0x0A84FF); }
lv_color_t ok() { return lv_color_hex(0x30D158); }
lv_color_t warning() { return lv_color_hex(0xFF9F0A); }
lv_color_t destructive() { return lv_color_hex(0xFF453A); }

void apply(lv_display_t* disp) {
  lv_theme_t* th = lv_theme_default_init(disp, accent(), destructive(), true, &db_font_body);
  lv_display_set_theme(disp, th);

  if (!g_ready) {
    lv_style_init(&g_card);
    lv_style_set_bg_color(&g_card, card());
    lv_style_set_bg_opa(&g_card, LV_OPA_COVER);
    lv_style_set_radius(&g_card, kRadius);
    lv_style_set_border_width(&g_card, 0);
    lv_style_set_pad_all(&g_card, 10);
    lv_style_set_text_color(&g_card, label());

    lv_style_init(&g_button);
    lv_style_set_bg_color(&g_button, control());
    lv_style_set_bg_opa(&g_button, LV_OPA_COVER);
    lv_style_set_radius(&g_button, 10);
    lv_style_set_border_width(&g_button, 0);
    lv_style_set_shadow_width(&g_button, 0);
    lv_style_set_min_width(&g_button, kTouchMin);
    lv_style_set_min_height(&g_button, kTouchMin);
    lv_style_set_text_color(&g_button, label());
    lv_style_set_text_font(&g_button, &db_font_body);

    lv_style_init(&g_button_pressed);
    lv_style_set_bg_color(&g_button_pressed, lv_color_lighten(control(), 40));
    g_ready = true;
  }

  lv_obj_t* scr = lv_display_get_screen_active(disp);
  lv_obj_set_style_bg_color(scr, bg(), 0);
  lv_obj_set_style_text_color(scr, label(), 0);
  // Sheets live on the top layer, which inherits nothing from the screen.
  lv_obj_set_style_text_color(lv_display_get_layer_top(disp), label(), 0);
}

lv_style_t* card_style() { return &g_card; }
lv_style_t* button_style() { return &g_button; }
lv_style_t* button_pressed_style() { return &g_button_pressed; }

}  // namespace theme
