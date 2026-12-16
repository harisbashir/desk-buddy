#pragma once
#include <lvgl.h>

// One-line notice across the top of the content area, on the top layer.
// Tap dismisses it; ms = 0 keeps it until tapped. A new banner replaces the old.
void banner_show(const char* text, lv_color_t color, uint32_t ms);
void banner_hide();
