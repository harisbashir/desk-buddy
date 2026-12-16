#include "ui/widgets/banner.h"

#include "ui/theme.h"

namespace {
lv_obj_t* g_banner = nullptr;
lv_timer_t* g_timer = nullptr;

void on_timer(lv_timer_t*) { banner_hide(); }
void on_tap(lv_event_t*) { banner_hide(); }
}  // namespace

void banner_hide() {
  if (g_timer) lv_timer_delete(g_timer);
  g_timer = nullptr;
  if (g_banner) lv_obj_delete_async(g_banner);
  g_banner = nullptr;
}

void banner_show(const char* text, lv_color_t color, uint32_t ms) {
  banner_hide();
  g_banner = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_banner);
  lv_obj_set_size(g_banner, theme::kContentWidth - 2 * theme::kGap, LV_SIZE_CONTENT);
  lv_obj_set_style_min_height(g_banner, theme::kTouchMin, 0);
  lv_obj_align(g_banner, LV_ALIGN_TOP_LEFT, theme::kRailWidth + theme::kGap, theme::kGap);
  lv_obj_set_style_bg_color(g_banner, color, 0);
  lv_obj_set_style_bg_opa(g_banner, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(g_banner, 10, 0);
  lv_obj_set_style_pad_hor(g_banner, 12, 0);
  lv_obj_set_style_pad_ver(g_banner, 8, 0);
  lv_obj_set_style_pad_column(g_banner, 8, 0);
  lv_obj_set_flex_flow(g_banner, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(g_banner, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_add_flag(g_banner, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(g_banner, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(g_banner, on_tap, LV_EVENT_CLICKED, nullptr);

  lv_obj_t* icon = lv_label_create(g_banner);
  lv_obj_set_style_text_font(icon, &db_icons_20, 0);
  lv_label_set_text(icon, ICON_ALERT);

  lv_obj_t* l = lv_label_create(g_banner);
  lv_obj_set_flex_grow(l, 1);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(l, &db_font_headline, 0);  // semibold: white on red ≥ 3:1
  lv_label_set_text(l, text ? text : "");

  lv_obj_t* x = lv_label_create(g_banner);
  lv_obj_set_style_text_font(x, &db_icons_20, 0);
  lv_label_set_text(x, ICON_CLOSE);

  if (ms > 0) g_timer = lv_timer_create(on_timer, ms, nullptr);
}
