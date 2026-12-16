#pragma once
#include <lvgl.h>

// Destructive button that fires only after being held for hold_ms. A light
// fill sweeps across while held; releasing early cancels and, if `hint` is
// set, shows it as a banner ("Hold to stop the printer").
lv_obj_t* hold_button_create(lv_obj_t* parent, const char* label, uint32_t hold_ms, void (*on_fire)(void*), void* ctx,
                             const char* icon = nullptr, const char* hint = nullptr);
