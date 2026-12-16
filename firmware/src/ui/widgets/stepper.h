#pragma once
#include <lvgl.h>

// [–] value [+] with 40 px buttons. Taps change the value by `step`, clamp to
// min..max and call on_change. stepper_set() shows a value reported by the
// device; it is ignored for 2 s after a tap so the echo doesn't fight the user.
lv_obj_t* stepper_create(lv_obj_t* parent, const char* unit, float step, float min, float max,
                         void (*on_change)(float, void*), void* ctx);
void stepper_set(lv_obj_t* stepper, float value);
float stepper_value(lv_obj_t* stepper);
