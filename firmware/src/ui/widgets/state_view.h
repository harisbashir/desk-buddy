#pragma once
#include <lvgl.h>

enum class ViewState { Connecting, Live, Unavailable };

// Overlay that covers `parent`. Connecting: opaque with message. Live: hidden.
// Unavailable: content behind shows at ~40% and the message sits on top; taps are blocked.
lv_obj_t* state_view_create(lv_obj_t* parent);
void state_view_set(lv_obj_t* view, ViewState state, const char* message);
