#pragma once
#include <lvgl.h>

// Circular progress ring (lv_arc without a knob). Percent is clamped to 0..100.
lv_obj_t* ring_gauge_create(lv_obj_t* parent, int diameter);
void ring_gauge_set(lv_obj_t* gauge, int percent, lv_color_t color);
