#include "ui/widgets/ring_gauge.h"

#include "ui/theme.h"

lv_obj_t* ring_gauge_create(lv_obj_t* parent, int diameter) {
  lv_obj_t* arc = lv_arc_create(parent);
  lv_obj_set_size(arc, diameter, diameter);
  lv_arc_set_rotation(arc, 270);
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_range(arc, 0, 100);
  lv_arc_set_value(arc, 0);
  lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(arc, LV_OBJ_FLAG_EVENT_BUBBLE);
  const int w = diameter >= 80 ? 8 : (diameter >= 48 ? 5 : 4);
  lv_obj_set_style_arc_width(arc, w, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, w, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, theme::control(), LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, theme::accent(), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  lv_obj_set_style_pad_all(arc, 0, LV_PART_MAIN);
  return arc;
}

void ring_gauge_set(lv_obj_t* gauge, int percent, lv_color_t color) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  lv_arc_set_value(gauge, percent);
  lv_obj_set_style_arc_color(gauge, color, LV_PART_INDICATOR);
}
