#pragma once
#include <lvgl.h>

// Left icon rail (40 px) + content area (280×240). Pages come from the registry.
void shell_create();
void shell_show_page(const char* id);
// Pushed views fill the content area above the current page; the rail stays visible.
// shell_pop() deletes the top view.
void shell_push(lv_obj_t* view);
void shell_pop();
lv_obj_t* shell_content();  // parent for views passed to shell_push
// Print pill at the bottom of the rail: ring + percent. Tap opens the Printers page.
void shell_set_print_pill(bool visible, int percent, lv_color_t color);
// Called once when the top of the rail is held for 3 s (opens the device sheet).
void shell_set_rail_hold(void (*fn)());
